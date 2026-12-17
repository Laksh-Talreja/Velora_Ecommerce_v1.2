// auth_manager.cpp - see auth_manager.h.
#include "auth_manager.h"
#include "storage.h"
#include "../infra/crypto.h"
#include "../infra/file_store.h"
#include "../infra/security.h"
#include "../infra/utils.h"
#include <algorithm>

// ---------------- sessions ----------------
std::string createSession(AppContext& app, const std::string& ownerId, bool isAdmin, long long& expiresAt) {
    std::string token = makeToken();
    if (token.empty()) return "";
    long long now = nowEpoch();
    Session s; s.ownerId = ownerId; s.isAdmin = isAdmin; s.createdAt = now; s.lastSeen = now;
    s.expiresAt = now + (isAdmin ? ADMIN_SESSION_SECONDS : CUSTOMER_SESSION_SECONDS);
    expiresAt = s.expiresAt;
    app.sessions[tokenKey(token)] = s;
    return token;
}

const Session* findSession(AppContext& app, const std::string& token, bool isAdmin, long long now) {
    if (token.size() != 64) return 0;
    std::map<std::string, Session>::iterator it = app.sessions.find(tokenKey(token));
    if (it == app.sessions.end() || it->second.isAdmin != isAdmin) return 0;     // a token of the other family is simply invalid
    Session& s = it->second;
    if (now >= s.expiresAt || (isAdmin && now - s.lastSeen > ADMIN_IDLE_SECONDS)) { app.sessions.erase(it); return 0; }
    s.lastSeen = now;
    return &s;
}

void endSession(AppContext& app, const std::string& token) { if (!token.empty()) app.sessions.erase(tokenKey(token)); }

void endSessionsOf(AppContext& app, const std::string& ownerId, bool isAdmin, const std::string& exceptToken) {
    std::string keep = exceptToken.empty() ? "" : tokenKey(exceptToken);
    for (std::map<std::string, Session>::iterator it = app.sessions.begin(); it != app.sessions.end();) {
        if (it->second.ownerId == ownerId && it->second.isAdmin == isAdmin && it->first != keep) app.sessions.erase(it++); else ++it;
    }
}

void sweepExpired(AppContext& app, long long now) {
    for (std::map<std::string, Session>::iterator it = app.sessions.begin(); it != app.sessions.end();) {
        if (now >= it->second.expiresAt || (it->second.isAdmin && now - it->second.lastSeen > ADMIN_IDLE_SECONDS)) app.sessions.erase(it++); else ++it;
    }
    for (std::map<std::string, Challenge>::iterator it = app.challenges.begin(); it != app.challenges.end();) {
        if (now >= it->second.expiresAt + 60) app.challenges.erase(it++); else ++it;
    }
    for (std::map<std::string, long long>::iterator it = app.viewSeen.begin(); it != app.viewSeen.end();) {
        if (now - it->second > 60) app.viewSeen.erase(it++); else ++it;
    }
    app.limiter.sweep(now);
}

// ---------------- lookups ----------------
Customer* findCustomerByEmail(AppContext& app, const std::string& email) {
    std::string e = toLower(email);
    for (size_t i = 0; i < app.customers.size(); i++) if (app.customers[i].email == e) return &app.customers[i];
    return 0;
}
Customer* findCustomerById(AppContext& app, const std::string& id) {
    for (size_t i = 0; i < app.customers.size(); i++) if (app.customers[i].id == id) return &app.customers[i];
    return 0;
}
AdminAccount* findAdminByName(AppContext& app, const std::string& username) {
    std::string u = toLower(username);
    for (size_t i = 0; i < app.admins.size(); i++) if (toLower(app.admins[i].username) == u) return &app.admins[i];
    return 0;
}
AdminAccount* findAdminById(AppContext& app, const std::string& id) {
    for (size_t i = 0; i < app.admins.size(); i++) if (app.admins[i].id == id) return &app.admins[i];
    return 0;
}
void writeAccount(const Customer& c, JsonWriter& w) {
    w.beginObject(); w.kv("id", c.id); w.kv("name", c.name); w.kv("email", c.email); w.kv("phone", c.phone); w.endObject();
}

// ---------------- OTP ----------------
static MailJob makeOtpMail(const Challenge& c, const std::string& code) {
    MailJob m; m.to = c.email; m.challengeId = c.id;
    std::string what = c.purpose == "register" ? "create your Velora account" : (c.purpose == "login" || c.purpose == "admin_login") ? "log in to Velora" :
                       (c.purpose == "reset" || c.purpose == "admin_reset") ? "reset your password" : "confirm a change to your account";
    m.subject = "Your Velora verification code";
    m.body = "Your code to " + what + " is " + code + ".\nIt is valid for 5 minutes and can be used once.\nIf you did not ask for it, you can ignore this email.";
    return m;
}

MailJob makeNoticeMail(const std::string& to, const std::string& subject, const std::string& text) {
    MailJob m; m.to = to; m.subject = subject; m.body = text;
    return m;
}

static std::string challengeJson(const AppContext& app, const Challenge& c, const std::string& code) {
    JsonWriter w;
    w.beginObject(); w.kvBool("otpRequired", true); w.kv("challengeId", c.id); w.kv("channel", "email"); w.kv("sentTo", maskEmail(c.email));
    w.kvNum("resendAfterSeconds", OTP_RESEND_SECONDS);
    (void)app; (void)code;
    w.endObject();
    return w.text();
}

// Counts this send against the per-email (10/hour) and per-IP (30/hour) limits.
static Status checkSendLimits(AppContext& app, const std::string& email, const std::string& ip) {
    int retry = 0;
    long long now = nowEpoch();
    if (!app.limiter.consume("otp-email:" + toLower(email), 10, 3600, now, retry) || !app.limiter.consume("otp-ip:" + ip, 30, 3600, now, retry)) {
        Status s = makeError("RATE_LIMITED", "Too many requests. Please slow down.");
        s.detailsJson = "{\"retryAfterSeconds\":" + std::to_string(retry) + "}";
        return s;
    }
    return okStatus();
}

static void fillCode(Challenge& c, const std::string& code) {
    c.codeSalt = makeSalt();
    c.codeHash = sha256Hex(c.codeSalt + code);
    c.lastSentAt = nowEpoch();
    c.expiresAt = c.lastSentAt + OTP_VALID_SECONDS;
    c.attempts = 0;
    c.sends++;
}

Status newChallenge(AppContext& app, const std::string& ip, Challenge proto, std::vector<MailJob>& mail, std::string& json) {
    Status lim = checkSendLimits(app, proto.email, ip);
    if (!lim.ok) return lim;
    std::string code = makeOtpCode(), id = randomHex(32);
    if (code.empty() || id.empty()) return makeError("SERVER_ERROR", "Something went wrong. Please try again.");
    proto.id = id; proto.ip = ip; proto.sends = 0;
    fillCode(proto, code);
    app.challenges[id] = proto;
    mail.push_back(makeOtpMail(proto, code));
    json = challengeJson(app, proto, code);
    return okStatus();
}

Status resendChallenge(AppContext& app, const std::string& id, bool isAdmin, const std::string& ip, std::vector<MailJob>& mail, std::string& json) {
    std::map<std::string, Challenge>::iterator it = app.challenges.find(id);
    long long now = nowEpoch();
    if (it == app.challenges.end() || it->second.isAdmin != isAdmin || now >= it->second.expiresAt) {
        if (it != app.challenges.end()) app.challenges.erase(it);
        return makeError("OTP_EXPIRED", "This code has expired. Please request a new one.");
    }
    Challenge& c = it->second;
    if (now - c.lastSentAt < OTP_RESEND_SECONDS) {
        Status s = makeError("OTP_WAIT", "Please wait before requesting another code.");
        s.detailsJson = "{\"retryAfterSeconds\":" + std::to_string(OTP_RESEND_SECONDS - (now - c.lastSentAt)) + "}";
        return s;
    }
    if (c.sends >= 5) { app.challenges.erase(it); Status s = makeError("TOO_MANY_ATTEMPTS", "Too many attempts. Please try again later."); s.detailsJson = "{\"retryAfterSeconds\":60}"; return s; }
    Status lim = checkSendLimits(app, c.email, ip);
    if (!lim.ok) return lim;
    std::string code = makeOtpCode();
    if (code.empty()) return makeError("SERVER_ERROR", "Something went wrong. Please try again.");
    fillCode(c, code);
    mail.push_back(makeOtpMail(c, code));
    json = challengeJson(app, c, code);
    return okStatus();
}

Status checkCode(AppContext& app, const std::string& id, const std::string& code, bool isAdmin, const std::string& p1, const std::string& p2, Challenge& out) {
    std::map<std::string, Challenge>::iterator it = app.challenges.find(id);
    long long now = nowEpoch();
    Status gone = makeError("OTP_EXPIRED", "This code has expired. Please request a new one.");
    if (it == app.challenges.end() || it->second.isAdmin != isAdmin || (it->second.purpose != p1 && it->second.purpose != p2)) return gone;
    if (now >= it->second.expiresAt) { app.challenges.erase(it); return gone; }
    if (code.size() != 6 || !isAllDigits(code)) return makeError("VALIDATION_ERROR", "Enter the 6-digit code.", "code");
    Challenge& c = it->second;
    if (!secureEquals(c.codeHash, sha256Hex(c.codeSalt + code))) {
        c.attempts++;
        if (c.attempts >= 5) {
            app.challenges.erase(it);
            Status s = makeError("TOO_MANY_ATTEMPTS", "Too many attempts. Please try again later.");
            s.detailsJson = "{\"retryAfterSeconds\":60}";
            return s;
        }
        Status s = makeError("OTP_INVALID", "That code is incorrect.", "code");
        s.detailsJson = "{\"attemptsLeft\":" + std::to_string(5 - c.attempts) + "}";
        return s;
    }
    out = c;
    app.challenges.erase(it);                                      // single use
    return okStatus();
}

void discardChallenge(AppContext& app, const std::string& id) { app.challenges.erase(id); }

std::string forgotJson(const std::string& challengeId) {
    JsonWriter w;
    w.beginObject(); w.kvBool("sent", true); w.kv("challengeId", challengeId); w.kvNum("resendAfterSeconds", OTP_RESEND_SECONDS); w.endObject();
    return w.text();
}
std::string fakeChallengeJson(AppContext& app) { (void)app; return forgotJson(randomHex(32)); }

// ---------------- passwords ----------------
Status checkPasswordRules(const std::string& password, const std::string& field) {
    if (!isStrongPassword(password)) return makeError("VALIDATION_ERROR", "Use 8 to 64 characters with a letter and a number.", field);
    return okStatus();
}

// ---------------- admin accounts (used by the console commands) ----------------
Status createAdminAccount(AppContext& app, const std::string& username, const std::string& displayName, const std::string& email, const std::string& password) {
    bool nameOk = username.size() >= 4 && username.size() <= 20;
    for (size_t i = 0; i < username.size(); i++) if (!isalnum((unsigned char)username[i]) && username[i] != '.' && username[i] != '_' && username[i] != '-') nameOk = false;
    if (!nameOk) return makeError("VALIDATION_ERROR", "Username: 4 to 20 letters, numbers, dots, dashes or underscores.", "username");
    if (!email.empty() && !isValidEmail(email)) return makeError("VALIDATION_ERROR", "Enter a valid email address.", "email");
    Status p = checkPasswordRules(password, "password");
    if (!p.ok) return p;
    if (toLower(password) == toLower(username)) return makeError("VALIDATION_ERROR", "The password must differ from the username.", "password");
    std::string hash = hashPassword(password, (unsigned int)app.cfg.pbkdf2Iterations);
    if (hash.empty()) return makeError("SERVER_ERROR", "Could not create a password hash.");
    AdminAccount a;
    a.id = "a001"; a.username = username; a.displayName = displayName.empty() ? "Store Owner" : displayName; a.email = toLower(email); a.role = "owner";
    a.passwordHash = hash; a.createdAt = nowIso(); a.passwordChangedAt = a.createdAt; a.emailVerified = !email.empty();
    app.admins.clear();                                            // one owner account
    app.admins.push_back(a);
    return saveAdmins(app) ? okStatus() : makeError("SERVER_ERROR", "Could not save the account.");
}

bool setAdminPassword(AppContext& app, const std::string& username, const std::string& password) {
    AdminAccount* a = findAdminByName(app, username);
    if (!a || !checkPasswordRules(password, "password").ok) return false;
    std::string hash = hashPassword(password, (unsigned int)app.cfg.pbkdf2Iterations);
    if (hash.empty()) return false;
    a->passwordHash = hash; a->passwordChangedAt = nowIso();
    endSessionsOf(app, a->id, true, "");
    return saveAdmins(app);
}

// ---------------- audit log ----------------
void auditLog(AppContext& app, const std::string& actor, const std::string& type, const std::string& target, const std::string& summary, const std::string& ip, bool ok) {
    std::vector<CsvRow> rows;
    long long n = 0;
    readCsv(app.dataDir + "/audit_log.csv", rows);
    if (!rows.empty()) parseIntSafe(rows.back()[0].size() > 1 ? rows.back()[0].substr(1) : "0", n);
    CsvRow r;
    r.push_back("L" + std::to_string(n + 1)); r.push_back(nowIso()); r.push_back(csvSafeText(actor)); r.push_back(type); r.push_back(csvSafeText(target));
    r.push_back(csvSafeText(summary)); r.push_back(ip); r.push_back(ok ? "ok" : "fail");
    appendCsvLine(app.dataDir + "/audit_log.csv", auditHeader(), r);
}
