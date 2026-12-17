// api_auth.cpp - customer and admin authentication, OTP, password reset, account changes.
#include "api_common.h"
#include "api_handlers.h"
#include "../infra/utils.h"
#include "../managers/auth_manager.h"
#include "../managers/cart_manager.h"
#include "../managers/storage.h"
#include "../managers/tracker.h"

static std::string trimLower(const std::string& s) { return toLower(trim(s)); }

// Sends 429 TOO_MANY_ATTEMPTS with a retry hint.
static void tooMany(HttpResponse& rs, int retry) {
    Status s = makeError("TOO_MANY_ATTEMPTS", "Too many wrong attempts. Please wait and try again.");
    s.httpStatus = 429; s.detailsJson = "{\"retryAfterSeconds\":" + std::to_string(retry) + "}";
    sendStatusError(rs, s);
}

// True when a login key (email/username or ip) is locked; answers 429.
static bool lockedOut(AppContext& app, const std::string& k1, const std::string& k2, HttpResponse& rs) {
    int retry = 0; long long now = nowEpoch();
    if (app.limiter.isLocked(k1, now, retry) || app.limiter.isLocked(k2, now, retry)) { tooMany(rs, retry); return true; }
    return false;
}

// Records one failed login: 5 per account per 15 min or 20 per IP start a growing lock.
static void loginFailed(AppContext& app, const std::string& k1, const std::string& k2) {
    long long now = nowEpoch();
    app.limiter.add("fail:" + k1, now); app.limiter.add("fail:" + k2, now);
    if (app.limiter.count("fail:" + k1, 900, now) >= 5) { app.limiter.startLock(k1, now); app.limiter.reset("fail:" + k1); }
    if (app.limiter.count("fail:" + k2, 900, now) >= 20) { app.limiter.startLock(k2, now); app.limiter.reset("fail:" + k2); }
}

static void loginOk(AppContext& app, const std::string& k1) { app.limiter.reset("fail:" + k1); app.limiter.clearLock(k1); }

// Sends the queued mails of a challenge and answers its JSON.
static void answerChallenge(HttpResponse& rs, const std::vector<MailJob>& mail, const std::string& json) {
    for (size_t i = 0; i < mail.size(); i++) queueMail(rs, mail[i]);
    sendEmptyOk(rs, json);
}

static std::string challengeIdOf(const std::string& json) { JsonValue v; return parseJson(json, v) ? getString(v, "challengeId") : ""; }

// ---------------- customer registration and login ----------------
void hRegister(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    std::string name = trim(getString(b, "name")), email = trimLower(getString(b, "email")), phone, pw = getString(b, "password");
    if (name.size() < 2 || name.size() > 60) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Please enter your full name.", "name"); return; }
    if (!isValidEmail(email)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter a valid email address.", "email"); return; }
    if (!normalisePkPhone(getString(b, "phone"), phone)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter a valid mobile number, like 0300 1234567.", "phone"); return; }
    if (failed(checkPasswordRules(pw, "password"), rs)) return;
    if (findCustomerByEmail(app, email)) { sendJsonError(rs, 409, "EMAIL_TAKEN", "An account with this email already exists.", "email"); return; }
    Challenge c; c.purpose = "register"; c.email = email; c.name = stripControl(name, false); c.phone = phone; c.isAdmin = false;
    c.passwordHash = hashPasswordSlow(rq, pw, (unsigned int)app.cfg.pbkdf2Iterations);
    c.expiresAt = 0; c.lastSentAt = 0; c.attempts = 0; c.sends = 0;
    std::vector<MailJob> mail; std::string json;
    if (failed(newChallenge(app, rq.clientIp, c, mail, json), rs)) return;
    answerChallenge(rs, mail, json);
}

void hLogin(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    std::string email = trimLower(getString(b, "email")), pw = getString(b, "password");
    if (!isValidEmail(email) || pw.empty() || pw.size() > 200) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter your email and password.", isValidEmail(email) ? "password" : "email"); return; }
    std::string k1 = "login-email:" + email, k2 = "login-ip:" + rq.clientIp;
    if (lockedOut(app, k1, k2, rs)) return;
    Customer* c = findCustomerByEmail(app, email);
    std::string stored = c ? c->passwordHash : app.dummyHash, cid = c ? c->id : "";
    bool good = verifyPasswordSlow(rq, stored, pw) && !cid.empty();      // dummy verify keeps timing equal
    c = good ? findCustomerById(app, cid) : 0;
    if (!c) { loginFailed(app, k1, k2); sendJsonError(rs, 401, "INVALID_CREDENTIALS", "Email or password is incorrect."); return; }
    loginOk(app, k1);
    Challenge ch; ch.purpose = "login"; ch.email = c->email; ch.ownerId = c->id; ch.isAdmin = false; ch.expiresAt = 0; ch.lastSentAt = 0; ch.attempts = 0; ch.sends = 0;
    std::vector<MailJob> mail; std::string json;
    if (failed(newChallenge(app, rq.clientIp, ch, mail, json), rs)) return;
    answerChallenge(rs, mail, json);
}

// Creates the session, merges the guest cart and answers AuthResult.
static void startCustomerSession(AppContext& app, const HttpRequest& rq, const Customer& c, HttpResponse& rs) {
    std::map<std::string, std::string>::const_iterator sid = rq.headers.find("x-session-id");
    if (sid != rq.headers.end() && isGuestSessionId(sid->second)) mergeGuestIntoCustomer(app, sid->second, c.id);
    long long exp = 0;
    std::string token = createSession(app, c.id, false, exp);
    JsonWriter w;
    w.beginObject(); w.kv("token", token); w.kv("expiresAt", epochToIso(exp));
    w.key("customer"); writeAccount(c, w);
    w.key("cart"); writeCart(buildCartView(app, getOwner(app, c.id)), w);
    w.endObject();
    sendData(rs, w);
}

void hOtpVerify(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b; Challenge ch;
    if (!readJsonBody(rq, rs, b)) return;
    if (failed(checkCode(app, getString(b, "challengeId"), trim(getString(b, "code")), false, "register", "login", ch), rs)) return;
    Customer* c = 0;
    if (ch.purpose == "register") {
        if (findCustomerByEmail(app, ch.email)) { sendJsonError(rs, 409, "EMAIL_TAKEN", "An account with this email already exists.", "email"); return; }
        std::vector<std::string> ids; for (size_t i = 0; i < app.customers.size(); i++) ids.push_back(app.customers[i].id);
        Customer n; n.id = makeNextId("c", ids, 3); n.name = ch.name; n.email = ch.email; n.phone = ch.phone; n.passwordHash = ch.passwordHash;
        n.createdAt = nowIso(); n.passwordChangedAt = n.createdAt; n.emailVerified = true;
        app.customers.push_back(n);
        if (!saveCustomers(app)) { app.customers.pop_back(); sendJsonError(rs, 500, "SERVER_ERROR", "Could not save your account."); return; }
        c = &app.customers.back();
    } else c = findCustomerById(app, ch.ownerId);
    if (!c) { sendJsonError(rs, 400, "OTP_EXPIRED", "This code has expired. Please request a new one."); return; }
    startCustomerSession(app, rq, *c, rs);
}

void hOtpResend(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    if (getString(b, "channel", "email") != "email") { sendJsonError(rs, 400, "VALIDATION_ERROR", "Only email codes are available.", "channel"); return; }
    std::vector<MailJob> mail; std::string json;
    if (failed(resendChallenge(app, getString(b, "challengeId"), false, rq.clientIp, mail, json), rs)) return;
    answerChallenge(rs, mail, json);
}

// ---------------- forgot / reset (customer and admin) ----------------
static void forgotAnswer(AppContext& app, bool isAdmin, const std::string& email, const std::string& ownerId, const HttpRequest& rq, HttpResponse& rs) {
    int retry = 0;
    if (!app.limiter.consume("forgot-ip:" + rq.clientIp, 10, 3600, nowEpoch(), retry)) { Status s = makeError("RATE_LIMITED", "Too many requests. Please slow down."); s.httpStatus = 429; s.detailsJson = "{\"retryAfterSeconds\":" + std::to_string(retry) + "}"; sendStatusError(rs, s); return; }
    if (ownerId.empty() || email.empty()) { sendEmptyOk(rs, fakeChallengeJson(app)); return; }
    Challenge c; c.purpose = isAdmin ? "admin_reset" : "reset"; c.email = email; c.ownerId = ownerId; c.isAdmin = isAdmin;
    c.expiresAt = 0; c.lastSentAt = 0; c.attempts = 0; c.sends = 0;
    std::vector<MailJob> mail; std::string json;
    if (!newChallenge(app, rq.clientIp, c, mail, json).ok) { sendEmptyOk(rs, fakeChallengeJson(app)); return; }
    std::string answer = forgotJson(challengeIdOf(json));
    answerChallenge(rs, mail, answer);
}

void hForgot(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    std::string email = trimLower(getString(b, "email"));
    if (!isValidEmail(email)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter a valid email address.", "email"); return; }
    Customer* c = findCustomerByEmail(app, email);
    forgotAnswer(app, false, email, c ? c->id : "", rq, rs);
}

// Shared reset: purpose-checked code, new password, sessions end, notice mail.
static void doReset(AppContext& app, const HttpRequest& rq, HttpResponse& rs, bool isAdmin) {
    JsonValue b; Challenge ch;
    if (!readJsonBody(rq, rs, b)) return;
    std::string pw = getString(b, "newPassword");
    if (failed(checkPasswordRules(pw, "newPassword"), rs)) return;
    const char* purpose = isAdmin ? "admin_reset" : "reset";
    if (failed(checkCode(app, getString(b, "challengeId"), trim(getString(b, "code")), isAdmin, purpose, purpose, ch), rs)) return;
    std::string hash = hashPasswordSlow(rq, pw, (unsigned int)app.cfg.pbkdf2Iterations);
    std::string to, now = nowIso();
    if (isAdmin) {
        AdminAccount* a = findAdminById(app, ch.ownerId);
        if (!a || toLower(pw) == toLower(a->username)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "The password must differ from the username.", "newPassword"); return; }
        a->passwordHash = hash; a->passwordChangedAt = now; to = a->email; saveAdmins(app);
        auditLog(app, a->username, "admin.password_reset", a->id, "Password reset by email code", rq.clientIp, true);
    } else {
        Customer* c = findCustomerById(app, ch.ownerId);
        if (!c) { sendJsonError(rs, 400, "OTP_EXPIRED", "This code has expired. Please request a new one."); return; }
        c->passwordHash = hash; c->passwordChangedAt = now; to = c->email; saveCustomers(app);
    }
    endSessionsOf(app, ch.ownerId, isAdmin, "");
    if (!to.empty()) queueMail(rs, makeNoticeMail(to, "Your Velora password was changed", "Your password was just reset. If this wasn't you, contact us immediately."));
    sendEmptyOk(rs, "{\"reset\":true}");
}

void hReset(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) { doReset(app, rq, rs, false); }
void hAdminReset(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) { doReset(app, rq, rs, true); }

void hLogout(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    endSession(app, bearerToken(rq));
    sendEmptyOk(rs, "{\"loggedOut\":true}");
}

void hMe(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    Customer* c = findCustomerById(app, o.customerId);
    if (!c) { sendJsonError(rs, 401, "UNAUTHORIZED", "Please log in again."); return; }
    JsonWriter w; w.beginObject(); w.key("customer"); writeAccount(*c, w); w.endObject(); sendData(rs, w);
}

// ---------------- customer account ----------------
void hAccountProfile(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b; std::string phone;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    std::string name = trim(getString(b, "name"));
    if (name.size() < 2 || name.size() > 60) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Please enter your full name.", "name"); return; }
    if (!normalisePkPhone(getString(b, "phone"), phone)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter a valid mobile number, like 0300 1234567.", "phone"); return; }
    Customer* c = findCustomerById(app, o.customerId);
    if (!c) { sendJsonError(rs, 401, "UNAUTHORIZED", "Please log in again."); return; }
    c->name = stripControl(name, false); c->phone = phone;
    saveCustomers(app);
    JsonWriter w; w.beginObject(); w.key("customer"); writeAccount(*c, w); w.endObject(); sendData(rs, w);
}

void hVerifyIdentity(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    std::string purpose = getString(b, "purpose"), pw = getString(b, "currentPassword"), newEmail = trimLower(getString(b, "newEmail"));
    if (purpose != "password_change" && purpose != "email_change") { sendJsonError(rs, 400, "VALIDATION_ERROR", "Unknown purpose.", "purpose"); return; }
    if (purpose == "email_change") {
        if (!isValidEmail(newEmail)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter a valid email address.", "newEmail"); return; }
        if (findCustomerByEmail(app, newEmail)) { sendJsonError(rs, 409, "EMAIL_TAKEN", "An account with this email already exists.", "newEmail"); return; }
    }
    std::string k = "identity:" + o.customerId; int retry = 0;
    if (app.limiter.isLocked(k, nowEpoch(), retry)) { tooMany(rs, retry); return; }
    Customer* c = findCustomerById(app, o.customerId);
    std::string stored = c ? c->passwordHash : app.dummyHash;
    bool good = verifyPasswordSlow(rq, stored, pw);
    c = findCustomerById(app, o.customerId);
    if (!good || !c) {
        long long now = nowEpoch(); app.limiter.add("fail:" + k, now);
        if (app.limiter.count("fail:" + k, 900, now) >= 5) { app.limiter.startLock(k, now); app.limiter.reset("fail:" + k); }
        sendJsonError(rs, 400, "VALIDATION_ERROR", "Current password is incorrect.", "currentPassword"); return;
    }
    app.limiter.reset("fail:" + k);
    Challenge ch; ch.purpose = purpose; ch.ownerId = c->id; ch.isAdmin = false;
    ch.email = purpose == "email_change" ? newEmail : c->email; ch.newEmail = newEmail;     // code goes to the address being proven
    ch.expiresAt = 0; ch.lastSentAt = 0; ch.attempts = 0; ch.sends = 0;
    std::vector<MailJob> mail; std::string json;
    if (failed(newChallenge(app, rq.clientIp, ch, mail, json), rs)) return;
    answerChallenge(rs, mail, json);
}

void hAccountPassword(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b; Challenge ch;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    std::string pw = getString(b, "newPassword");
    if (failed(checkPasswordRules(pw, "newPassword"), rs)) return;
    if (failed(checkCode(app, getString(b, "challengeId"), trim(getString(b, "code")), false, "password_change", "password_change", ch), rs)) return;
    std::string hash = hashPasswordSlow(rq, pw, (unsigned int)app.cfg.pbkdf2Iterations);
    Customer* c = findCustomerById(app, o.customerId);
    if (!c || ch.ownerId != c->id) { sendJsonError(rs, 400, "OTP_EXPIRED", "This code has expired. Please request a new one."); return; }
    c->passwordHash = hash; c->passwordChangedAt = nowIso(); saveCustomers(app);
    endSessionsOf(app, c->id, false, bearerToken(rq));
    queueMail(rs, makeNoticeMail(c->email, "Your Velora password was changed", "Your password was just changed. If this wasn't you, reset it now and contact us."));
    sendEmptyOk(rs, "{\"changed\":true}");
}

void hAccountEmail(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b; Challenge ch;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    if (failed(checkCode(app, getString(b, "challengeId"), trim(getString(b, "code")), false, "email_change", "email_change", ch), rs)) return;
    Customer* c = findCustomerById(app, o.customerId);
    if (!c || ch.ownerId != c->id) { sendJsonError(rs, 400, "OTP_EXPIRED", "This code has expired. Please request a new one."); return; }
    if (findCustomerByEmail(app, ch.newEmail)) { sendJsonError(rs, 409, "EMAIL_TAKEN", "An account with this email already exists.", "newEmail"); return; }
    std::string oldEmail = c->email;
    c->email = ch.newEmail; c->emailVerified = true; saveCustomers(app);
    endSessionsOf(app, c->id, false, bearerToken(rq));
    queueMail(rs, makeNoticeMail(oldEmail, "Your Velora email was changed", "The email on your account was changed. If this wasn't you, contact us immediately."));
    JsonWriter w; w.beginObject(); w.kvBool("changed", true); w.key("customer"); writeAccount(*c, w); w.endObject(); sendData(rs, w);
}

// ---------------- admin ----------------
static void writeAdminView(const AdminAccount& a, JsonWriter& w) {
    w.beginObject(); w.kv("username", a.username); w.kv("displayName", a.displayName); w.kvBool("usingDefaultPassword", false);
    w.kv("email", a.email.empty() ? "" : maskEmail(a.email)); w.kv("role", a.role); w.endObject();
}

static void finishAdminLogin(AppContext& app, const HttpRequest& rq, AdminAccount& a, HttpResponse& rs) {
    long long exp = 0;
    std::string token = createSession(app, a.id, true, exp);
    auditLog(app, a.username, "admin.login", a.id, "Admin logged in", rq.clientIp, true);
    JsonWriter w; w.beginObject(); w.kv("token", token); w.key("admin");
    w.beginObject(); w.kv("username", a.username); w.kv("displayName", a.displayName); w.kvBool("usingDefaultPassword", false); w.endObject();
    w.endObject(); sendData(rs, w);
}

void hAdminLogin(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    if (app.admins.empty()) { sendJsonError(rs, 503, "ADMIN_NOT_CONFIGURED", "No admin account exists yet. Run velora_server --setup-admin on the server."); return; }
    std::string user = trim(getString(b, "username")), pw = getString(b, "password");
    if (user.empty() || pw.empty() || pw.size() > 200) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter your username and password.", user.empty() ? "username" : "password"); return; }
    std::string k1 = "admin-user:" + toLower(user), k2 = "admin-ip:" + rq.clientIp;
    if (lockedOut(app, k1, k2, rs)) return;
    AdminAccount* a = findAdminByName(app, user);
    std::string stored = a ? a->passwordHash : app.dummyHash, aid = a ? a->id : "";
    bool good = verifyPasswordSlow(rq, stored, pw) && !aid.empty();
    a = good ? findAdminById(app, aid) : 0;
    if (!a) {
        loginFailed(app, k1, k2);
        auditLog(app, user, "admin.login", "", "Failed admin login", rq.clientIp, false);
        sendJsonError(rs, 401, "INVALID_CREDENTIALS", "Incorrect username or password."); return;
    }
    loginOk(app, k1);
    if (app.cfg.adminLoginOtp) {
        if (a->email.empty()) { sendJsonError(rs, 503, "ADMIN_EMAIL_REQUIRED", "This admin account has no email address, so the login code cannot be sent. Run velora_server --setup-admin on the server to add one."); return; }
        Challenge c; c.purpose = "admin_login"; c.email = a->email; c.ownerId = a->id; c.isAdmin = true;
        c.expiresAt = 0; c.lastSentAt = 0; c.attempts = 0; c.sends = 0;
        std::vector<MailJob> mail; std::string json;
        if (failed(newChallenge(app, rq.clientIp, c, mail, json), rs)) return;
        auditLog(app, a->username, "admin.login_code", a->id, "Login code sent", rq.clientIp, true);
        answerChallenge(rs, mail, json);
        return;
    }
    finishAdminLogin(app, rq, *a, rs);
}

void hAdminOtpVerify(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b; Challenge ch;
    if (!readJsonBody(rq, rs, b)) return;
    std::string ipKey = "admin-otp-ip:" + rq.clientIp; int retry = 0;
    if (app.limiter.isLocked(ipKey, nowEpoch(), retry)) { tooMany(rs, retry); return; }
    Status s = checkCode(app, getString(b, "challengeId"), trim(getString(b, "code")), true, "admin_login", "admin_login", ch);
    if (!s.ok) {
        if (s.code == "OTP_INVALID" || s.code == "TOO_MANY_ATTEMPTS") {
            long long now = nowEpoch(); app.limiter.add("fail:" + ipKey, now);
            if (app.limiter.count("fail:" + ipKey, 900, now) >= 20) { app.limiter.startLock(ipKey, now); app.limiter.reset("fail:" + ipKey); }
            auditLog(app, "", "admin.login_code", "", "Wrong login code", rq.clientIp, false);
        }
        failed(s, rs); return;
    }
    AdminAccount* a = findAdminById(app, ch.ownerId);
    if (!a) { sendJsonError(rs, 400, "OTP_EXPIRED", "This code has expired. Please request a new one."); return; }
    finishAdminLogin(app, rq, *a, rs);
}

void hAdminMe(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a = 0; std::string token;
    if (!requireAdmin(app, rq, rs, a, token)) return;
    JsonWriter w; w.beginObject(); w.key("admin"); writeAdminView(*a, w); w.endObject(); sendData(rs, w);
}

void hAdminLogout(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a = 0; std::string token;
    if (!requireAdmin(app, rq, rs, a, token)) return;
    endSession(app, token);
    auditLog(app, a->username, "admin.logout", a->id, "Admin logged out", rq.clientIp, true);
    sendEmptyOk(rs, "{}");
}

void hAdminOtpResend(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a = 0; std::string token; JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    std::map<std::string, Challenge>::iterator ci = app.challenges.find(getString(b, "challengeId"));
    bool open = ci != app.challenges.end() && ci->second.isAdmin && (ci->second.purpose == "admin_login" || ci->second.purpose == "admin_reset");
    if (!open && !requireAdmin(app, rq, rs, a, token)) return;
    std::vector<MailJob> mail; std::string json;
    if (failed(resendChallenge(app, getString(b, "challengeId"), true, rq.clientIp, mail, json), rs)) return;
    answerChallenge(rs, mail, json);
}

void hAdminForgot(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    std::string user = trim(getString(b, "username"));
    if (user.empty() || user.size() > 40) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter your username.", "username"); return; }
    AdminAccount* a = findAdminByName(app, user);
    forgotAnswer(app, true, a ? a->email : "", a ? a->id : "", rq, rs);
}

static bool validAdminName(const std::string& u) {
    if (u.size() < 4 || u.size() > 20) return false;
    for (size_t i = 0; i < u.size(); i++) if (!isalnum((unsigned char)u[i]) && u[i] != '.' && u[i] != '_' && u[i] != '-') return false;
    return true;
}

// Applies a confirmed admin credential change and ends every admin session.
static void applyAdminChange(AppContext& app, AdminAccount& a, const std::string& user, const std::string& hash, const std::string& email, const HttpRequest& rq, HttpResponse& rs) {
    if (!user.empty()) a.username = user;
    if (!hash.empty()) { a.passwordHash = hash; a.passwordChangedAt = nowIso(); }
    if (!email.empty()) { a.email = email; a.emailVerified = true; }
    saveAdmins(app);
    endSessionsOf(app, a.id, true, "");
    auditLog(app, a.username, "admin.account_change", a.id, "Admin credentials changed", rq.clientIp, true);
    sendEmptyOk(rs, "{\"changed\":true}");
}

void hAdminAccount(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a = 0; std::string token; JsonValue b;
    if (!requireAdmin(app, rq, rs, a, token) || !readJsonBody(rq, rs, b)) return;
    std::string aid = a->id;
    if (has(b, "challengeId")) {                                    // final step with the e-mailed code
        Challenge ch;
        if (failed(checkCode(app, getString(b, "challengeId"), trim(getString(b, "code")), true, "admin_account", "admin_account", ch), rs)) return;
        a = findAdminById(app, aid);
        if (!a || ch.ownerId != a->id) { sendJsonError(rs, 400, "OTP_EXPIRED", "This code has expired. Please request a new one."); return; }
        applyAdminChange(app, *a, ch.name, ch.passwordHash, ch.newEmail, rq, rs); return;
    }
    std::string user = trim(getString(b, "username")), pw = getString(b, "newPassword"), email = trimLower(getString(b, "email"));
    if (user == a->username) user.clear();
    if (!user.empty() && !validAdminName(user)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Use 4 to 20 letters, numbers, dots, dashes or underscores.", "username"); return; }
    if (!email.empty() && !isValidEmail(email)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Enter a valid email address.", "email"); return; }
    if (user.empty() && pw.empty() && email.empty()) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Nothing to change.", "newPassword"); return; }
    if (!pw.empty() && failed(checkPasswordRules(pw, "newPassword"), rs)) return;
    std::string cur = getString(b, "currentPassword");
    bool good = verifyPasswordSlow(rq, a->passwordHash, cur);
    a = findAdminById(app, aid);
    if (!a) { sendJsonError(rs, 401, "UNAUTHORIZED", "Please log in again."); return; }
    if (!good) { auditLog(app, a->username, "admin.account_change", a->id, "Wrong current password", rq.clientIp, false); sendJsonError(rs, 400, "VALIDATION_ERROR", "Current password is incorrect.", "currentPassword"); return; }
    std::string finalName = user.empty() ? a->username : user;
    if (!pw.empty() && (pw == cur || toLower(pw) == toLower(finalName))) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Choose a different password.", "newPassword"); return; }
    std::string hash = pw.empty() ? "" : hashPasswordSlow(rq, pw, (unsigned int)app.cfg.pbkdf2Iterations);
    a = findAdminById(app, aid);
    if (!a) { sendJsonError(rs, 401, "UNAUTHORIZED", "Please log in again."); return; }
    if (!app.cfg.adminAccountOtp) { applyAdminChange(app, *a, user, hash, email, rq, rs); return; }
    if (a->email.empty()) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Add an email address to this admin account first.", "email"); return; }
    Challenge ch; ch.purpose = "admin_account"; ch.email = a->email; ch.ownerId = a->id; ch.isAdmin = true;
    ch.name = user; ch.passwordHash = hash; ch.newEmail = email; ch.expiresAt = 0; ch.lastSentAt = 0; ch.attempts = 0; ch.sends = 0;
    std::vector<MailJob> mail; std::string json;
    if (failed(newChallenge(app, rq.clientIp, ch, mail, json), rs)) return;
    answerChallenge(rs, mail, json);
}
