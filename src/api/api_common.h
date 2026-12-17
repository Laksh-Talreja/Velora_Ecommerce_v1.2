// api_common.h - helpers shared by all API handlers: identity, body reading and answers.
#ifndef VELORA_API_COMMON_H
#define VELORA_API_COMMON_H

#include "../app_context.h"
#include "../infra/http_server.h"
#include "../infra/json.h"
#include "../managers/product_manager.h"

std::string bearerToken(const HttpRequest& rq);
// Cart-like routes: a valid customer token, else a guest X-Session-Id. Fails with UNAUTHORIZED or VALIDATION_ERROR.
bool resolveOwner(AppContext& app, const HttpRequest& rq, HttpResponse& rs, OwnerInfo& owner);
// Customer-only routes: guests get LOGIN_REQUIRED, a bad token UNAUTHORIZED.
bool requireCustomer(AppContext& app, const HttpRequest& rq, HttpResponse& rs, OwnerInfo& owner);
// Admin routes: a valid, unexpired admin token or UNAUTHORIZED. 'token' returns the raw token.
bool requireAdmin(AppContext& app, const HttpRequest& rq, HttpResponse& rs, AdminAccount*& admin, std::string& token);
// Parses the JSON body (empty body = empty object). Answers BAD_JSON / PAYLOAD_TOO_LARGE itself.
bool readJsonBody(const HttpRequest& rq, HttpResponse& rs, JsonValue& body);

void sendStatusError(HttpResponse& rs, const Status& s);           // error envelope + Retry-After for 429
bool failed(const Status& s, HttpResponse& rs);                      // true (and answers) when s is an error
void sendData(HttpResponse& rs, const JsonWriter& w, int status = 200);
void sendCartOf(AppContext& app, const std::string& ownerKey, HttpResponse& rs);
void sendEmptyOk(HttpResponse& rs, const std::string& json, int status = 200);

// Waits for the global lock to be free around slow work (password hashing).
std::string hashPasswordSlow(const HttpRequest& rq, const std::string& password, unsigned int iterations);
bool verifyPasswordSlow(const HttpRequest& rq, const std::string& stored, const std::string& password);
void queueMail(HttpResponse& rs, const MailJob& job);

void registerRoutes(Router& router);        // api_routes.cpp
void mailFailedHook(AppContext& app, const MailJob& job, HttpResponse& rs);
bool uploadGate(AppContext&, const HttpRequest&, HttpResponse&);
void tickHook(AppContext& app);              // periodic: sweeps, backups

#endif
