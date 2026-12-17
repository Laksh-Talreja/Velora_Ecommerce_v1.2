// api_common.cpp - see api_common.h.
#include "api_common.h"
#include "../infra/security.h"
#include "../infra/utils.h"
#include "../managers/auth_manager.h"
#include "../managers/cart_manager.h"
#include "../managers/tracker.h"

std::string bearerToken(const HttpRequest& rq) {
    std::map<std::string, std::string>::const_iterator it = rq.headers.find("authorization");
    if (it == rq.headers.end()) return "";
    const std::string& v = it->second;
    if (v.size() < 8 || toLower(v.substr(0, 7)) != "bearer ") return "";
    return trim(v.substr(7));
}

static void unauthorized(HttpResponse& rs) { sendJsonError(rs, 401, "UNAUTHORIZED", "Your session has expired. Please log in again."); }

bool resolveOwner(AppContext& app, const HttpRequest& rq, HttpResponse& rs, OwnerInfo& owner) {
    std::string token = bearerToken(rq);
    owner.isLoggedIn = false;
    if (!token.empty()) {
        const Session* s = findSession(app, token, false, nowEpoch());
        if (!s) { unauthorized(rs); return false; }
        owner.isLoggedIn = true; owner.customerId = s->ownerId; owner.ownerKey = s->ownerId;
        return true;
    }
    std::map<std::string, std::string>::const_iterator it = rq.headers.find("x-session-id");
    if (it == rq.headers.end() || !isGuestSessionId(it->second)) {
        sendJsonError(rs, 400, "VALIDATION_ERROR", "A valid X-Session-Id header is required.", "X-Session-Id");
        return false;
    }
    owner.ownerKey = it->second;
    return true;
}

bool requireCustomer(AppContext& app, const HttpRequest& rq, HttpResponse& rs, OwnerInfo& owner) {
    if (bearerToken(rq).empty()) { sendJsonError(rs, 401, "LOGIN_REQUIRED", "Please log in to continue."); return false; }
    return resolveOwner(app, rq, rs, owner);
}

bool requireAdmin(AppContext& app, const HttpRequest& rq, HttpResponse& rs, AdminAccount*& admin, std::string& token) {
    token = bearerToken(rq);
    const Session* s = token.empty() ? 0 : findSession(app, token, true, nowEpoch());
    admin = s ? findAdminById(app, s->ownerId) : 0;
    if (!s || !admin) { unauthorized(rs); return false; }
    return true;
}

bool readJsonBody(const HttpRequest& rq, HttpResponse& rs, JsonValue& body) {
    body = JsonValue();
    if (rq.body.empty()) { body.type = JSON_OBJECT; return true; }
    std::map<std::string, std::string>::const_iterator ct = rq.headers.find("content-type");
    if (ct == rq.headers.end() || toLower(ct->second).compare(0, 16, "application/json") != 0) {
        sendJsonError(rs, 400, "BAD_JSON", "Content-Type must be application/json.");
        return false;
    }
    if (!parseJson(rq.body, body) || body.type != JSON_OBJECT) { sendJsonError(rs, 400, "BAD_JSON", "The request body is not valid JSON."); return false; }
    return true;
}

void sendStatusError(HttpResponse& rs, const Status& s) {
    int http = statusForCode(s.code);
    if (http == 429) {
        int retry = 60;
        JsonValue d;
        if (!s.detailsJson.empty() && parseJson(s.detailsJson, d)) retry = (int)getIntOr(d, "retryAfterSeconds", 60);
        rs.headers.push_back(std::make_pair("Retry-After", std::to_string(retry)));
    }
    sendJsonError(rs, http, s.code, s.message, s.field, s.detailsJson);
}

bool failed(const Status& s, HttpResponse& rs) {
    if (s.ok) return false;
    sendStatusError(rs, s);
    return true;
}

void sendData(HttpResponse& rs, const JsonWriter& w, int status) { sendJsonOk(rs, w.text(), status); }
void sendEmptyOk(HttpResponse& rs, const std::string& json, int status) { sendJsonOk(rs, json, status); }

void sendCartOf(AppContext& app, const std::string& ownerKey, HttpResponse& rs) {
    JsonWriter w;
    writeCart(buildCartView(app, getOwner(app, ownerKey)), w);
    sendData(rs, w);
}

std::string hashPasswordSlow(const HttpRequest& rq, const std::string& password, unsigned int iterations) {
    if (rq.lock) rq.lock->unlock();
    std::string h = hashPassword(password, iterations);
    if (rq.lock) rq.lock->lock();
    return h;
}

bool verifyPasswordSlow(const HttpRequest& rq, const std::string& stored, const std::string& password) {
    if (rq.lock) rq.lock->unlock();
    bool ok = verifyPassword(stored, password);
    if (rq.lock) rq.lock->lock();
    return ok;
}

void queueMail(HttpResponse& rs, const MailJob& job) { rs.mail.push_back(job); }
