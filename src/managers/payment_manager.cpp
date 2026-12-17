// payment_manager.cpp - see payment_manager.h.
// Provider details (field names, hashing, inquiry calls) follow the public merchant documentation of Easypaisa (Easypay)
// and JazzCash (Hosted Checkout). They have NOT been run against live provider sandboxes in this project: every endpoint
// is overridable by environment variable so the merchant can adjust them to the documents their provider issued.
#include "payment_manager.h"
#include "order_manager.h"
#include "storage.h"
#include "../infra/crypto.h"
#include "../infra/http_client.h"
#include "../infra/security.h"
#include "../infra/utils.h"
#include <algorithm>
#include <cstdlib>
#include <set>

static std::string env(const char* n) { const char* v = std::getenv(n); return v ? std::string(v) : std::string(); }
static std::string envOr(const char* n, const std::string& d) { std::string v = env(n); return v.empty() ? d : v; }
static Status serverError() { return makeError("SERVER_ERROR", "Something went wrong. Please try again."); }

bool isOnlineProvider(const std::string& m) { return m == "easypaisa" || m == "jazzcash"; }
bool orderNeedsPayment(const Order& o) { return isOnlineProvider(o.paymentMethod) && o.paymentStatus != "paid"; }
bool canPayAgain(const Order& o) {
    return isOnlineProvider(o.paymentMethod) && o.status == "new" &&
           (o.paymentStatus == "awaiting_payment" || o.paymentStatus == "failed" || o.paymentStatus == "cancelled");
}

// ---------------- configuration (environment variables only) ----------------
static std::string baseUrl() {
    std::string b = env("VELORA_PUBLIC_BASE_URL");
    while (!b.empty() && b[b.size() - 1] == '/') b.erase(b.size() - 1);
    return b;
}

std::string providerMode(const std::string& provider) {
    std::string m = toLower(env(provider == "jazzcash" ? "VELORA_JAZZCASH_MODE" : "VELORA_EASYPAISA_MODE"));
    return m == "live" ? "live" : "sandbox";
}

bool providerConfigured(const std::string& provider, std::string& missing) {
    missing.clear();
    std::vector<const char*> names;
    if (provider == "jazzcash") { const char* n[] = {"VELORA_JAZZCASH_MERCHANT_ID", "VELORA_JAZZCASH_PASSWORD", "VELORA_JAZZCASH_INTEGRITY_SALT"}; names.assign(n, n + 3); }
    else { const char* n[] = {"VELORA_EASYPAISA_STORE_ID", "VELORA_EASYPAISA_HASH_KEY", "VELORA_EASYPAISA_ACCOUNT_NUM", "VELORA_EASYPAISA_USERNAME", "VELORA_EASYPAISA_PASSWORD"}; names.assign(n, n + 5); }
    for (size_t i = 0; i < names.size(); i++) if (env(names[i]).empty()) missing += std::string(missing.empty() ? "" : ", ") + names[i];
    if (baseUrl().empty()) missing += std::string(missing.empty() ? "" : ", ") + "VELORA_PUBLIC_BASE_URL";
    if (provider == "easypaisa" && env("VELORA_EASYPAISA_HASH_KEY").size() != 16 && !env("VELORA_EASYPAISA_HASH_KEY").empty())
        missing += std::string(missing.empty() ? "" : ", ") + "VELORA_EASYPAISA_HASH_KEY (must be exactly 16 characters)";
    return missing.empty();
}

static std::string providerLabel(const std::string& p) { return p == "jazzcash" ? "JazzCash" : "Easypaisa"; }

static std::string providerUrl(const std::string& provider) {
    bool live = providerMode(provider) == "live";
    if (provider == "jazzcash")
        return envOr("VELORA_JAZZCASH_URL", live ? "https://payments.jazzcash.com.pk/CustomerPortal/transactionmanagement/merchantform/"
                                                 : "https://sandbox.jazzcash.com.pk/CustomerPortal/transactionmanagement/merchantform/");
    return envOr("VELORA_EASYPAISA_URL", live ? "https://easypay.easypaisa.com.pk/easypay/Index.jsf" : "https://easypaystg.easypaisa.com.pk/easypay/Index.jsf");
}
static std::string inquiryUrl(const std::string& provider) {
    bool live = providerMode(provider) == "live";
    if (provider == "jazzcash")
        return envOr("VELORA_JAZZCASH_INQUIRY_URL", live ? "https://payments.jazzcash.com.pk/ApplicationAPI/API/PaymentInquiry/Inquire"
                                                         : "https://sandbox.jazzcash.com.pk/ApplicationAPI/API/PaymentInquiry/Inquire");
    return envOr("VELORA_EASYPAISA_INQUIRY_URL", live ? "https://easypay.easypaisa.com.pk/easypay-service/rest/v4/inquire-transaction"
                                                      : "https://easypaystg.easypaisa.com.pk/easypay-service/rest/v4/inquire-transaction");
}

void writePaymentMethods(const AppContext& app, JsonWriter& w, bool admin) {
    const Settings& s = app.cfg;
    bool demoOk = s.appMode != "production";
    w.beginArray();
    w.beginObject(); w.kv("key", "cod"); w.kv("label", "Cash on Delivery"); w.kvBool("enabled", s.payCod); w.kvBool("demo", false); w.kvBool("configured", true);
    w.kv("mode", ""); w.kv("note", "Pay in cash when the order arrives."); w.endObject();
    for (int k = 0; k < 2; k++) {
        std::string key = k == 0 ? "easypaisa" : "jazzcash", missing;
        bool on = k == 0 ? s.payEasypaisa : s.payJazzcash, cfg = providerConfigured(key, missing);
        w.beginObject(); w.kv("key", key); w.kv("label", providerLabel(key)); w.kvBool("enabled", on && cfg); w.kvBool("demo", false);
        w.kvBool("configured", cfg); w.kv("mode", cfg ? providerMode(key) : "");
        if (admin) w.kvBool("switchOn", on);
        std::string note = cfg ? (providerMode(key) == "sandbox" ? "SANDBOX: test payments only, no real money moves." : "Live payments.")
                               : "Pending configuration: the store owner has not added the " + providerLabel(key) + " merchant credentials yet.";
        if (admin && !cfg) note += " Missing: " + missing;
        w.kv("note", note); w.endObject();
    }
    if (demoOk && (s.payCard || admin)) { w.beginObject(); w.kv("key", "card_demo"); w.kv("label", "Card (demo)"); w.kvBool("enabled", s.payCard); w.kvBool("demo", true); w.kvBool("configured", true); w.kv("mode", "demo"); w.kv("note", "Demo only - no real payment."); w.endObject(); }
    if (demoOk && (s.payWallet || admin)) { w.beginObject(); w.kv("key", "wallet_demo"); w.kv("label", "Mobile wallet (demo)"); w.kvBool("enabled", s.payWallet); w.kvBool("demo", true); w.kvBool("configured", true); w.kv("mode", "demo"); w.kv("note", "Demo only - no real payment."); w.endObject(); }
    w.endArray();
}

// ---------------- helpers ----------------
Payment* findPaymentByRef(AppContext& app, const std::string& ref) {
    for (size_t i = 0; i < app.payments.size(); i++) if (app.payments[i].txnRef == ref) return &app.payments[i];
    return 0;
}
const Payment* latestPayment(const AppContext& app, const std::string& orderId) {
    const Payment* best = 0;
    for (size_t i = 0; i < app.payments.size(); i++) if (app.payments[i].orderId == orderId && (!best || app.payments[i].attempt >= best->attempt)) best = &app.payments[i];
    return best;
}

static std::string htmlEsc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        switch (s[i]) { case '&': o += "&amp;"; break; case '<': o += "&lt;"; break; case '>': o += "&gt;"; break; case '"': o += "&quot;"; break; case '\'': o += "&#39;"; break; default: o += s[i]; }
    }
    return o;
}

// yyyyMMddHHmmss (+ optional separator) in the store's local time.
static std::string stamp(long long epoch, int offsetMinutes, bool spaced) {
    std::string iso = epochToIso(epoch + (long long)offsetMinutes * 60), out;      // 2026-12-10T09:30:00...
    for (size_t i = 0; i < 19 && i < iso.size(); i++) if (isdigit((unsigned char)iso[i])) out += iso[i];
    return spaced ? out.substr(0, 8) + " " + out.substr(8) : out;
}

static std::string upperHex(const unsigned char* d, size_t n) { std::string h = bytesToHex(d, n); for (size_t i = 0; i < h.size(); i++) h[i] = (char)toupper((unsigned char)h[i]); return h; }

static std::string orderNumber(const std::string& id) { std::string d; for (size_t i = 0; i < id.size(); i++) if (isdigit((unsigned char)id[i])) d += id[i]; return d; }

// JazzCash SecureHash: HMAC-SHA256(salt, salt + "&" + non-empty values sorted by field name).
static std::string jazzHash(const std::map<std::string, std::string>& f, const std::string& salt) {
    std::string msg = salt;
    for (std::map<std::string, std::string>::const_iterator it = f.begin(); it != f.end(); ++it)
        if (it->first != "pp_SecureHash" && !it->second.empty() && it->first.compare(0, 3, "pp_") == 0) msg += "&" + it->second;
        else if (it->first != "pp_SecureHash" && !it->second.empty() && it->first.compare(0, 5, "ppmpf") == 0) msg += "&" + it->second;
    unsigned char out[32];
    hmacSha256((const unsigned char*)salt.data(), salt.size(), (const unsigned char*)msg.data(), msg.size(), out);
    return upperHex(out, 32);
}

static std::string urlEnc(const std::string& s) {
    std::string v; static const char* hex = "0123456789ABCDEF";
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') v += (char)c; else { v += '%'; v += hex[c >> 4]; v += hex[c & 15]; }
    }
    return v;
}

static std::string formEncode(const std::map<std::string, std::string>& f) {
    std::string out;
    for (std::map<std::string, std::string>::const_iterator it = f.begin(); it != f.end(); ++it) {
        if (!out.empty()) out += "&";
        out += it->first + "=" + urlEnc(it->second);
    }
    return out;
}

static std::string originOf(const std::string& url) {
    size_t s = url.find("://"); if (s == std::string::npos) return "";
    size_t e = url.find('/', s + 3);
    return e == std::string::npos ? url : url.substr(0, e);
}

static std::string returnUrl(const std::string& provider) { return baseUrl() + "/api/payments/" + provider + "/return"; }

// ---------------- start ----------------
Status startPayment(AppContext& app, Order& order, std::string& redirectUrl) {
    std::string missing;
    if (!isOnlineProvider(order.paymentMethod)) return makeError("PAYMENT_UNAVAILABLE", "This order is not paid online.");
    if (!providerConfigured(order.paymentMethod, missing)) return makeError("PAYMENT_UNAVAILABLE", providerLabel(order.paymentMethod) + " payments are not available yet. Please choose another payment method or contact the store.");
    if (order.paymentStatus == "paid") return makeError("PAYMENT_UNAVAILABLE", "This order is already paid.");
    if (order.status != "new") return makeError("PAYMENT_UNAVAILABLE", "This order can no longer be paid.");
    int attempt = 1;
    for (size_t i = 0; i < app.payments.size(); i++) if (app.payments[i].orderId == order.id) attempt = std::max(attempt, app.payments[i].attempt + 1);
    if (attempt > 10) return makeError("PAYMENT_UNAVAILABLE", "Too many payment attempts for this order. Please contact the store.");
    Payment p; p.orderId = order.id; p.provider = order.paymentMethod; p.status = "created"; p.mode = providerMode(p.provider);
    std::string ref = "V" + orderNumber(order.id) + "A" + std::to_string(attempt) + randomHex(6);
    for (size_t i = 0; i < ref.size(); i++) ref[i] = (char)toupper((unsigned char)ref[i]);
    p.txnRef = ref.substr(0, 20); p.amount = order.total; p.attempt = attempt;
    p.redirectToken = randomHex(32); p.redirectUsed = false; p.tokenExpires = nowEpoch() + 600;
    p.createdAt = p.updatedAt = nowIso(); p.tokenExpires = nowEpoch() + 600;
    app.payments.push_back(p);
    order.paymentStatus = "awaiting_payment";
    if (!savePayments(app) || !saveOrders(app)) return serverError();
    redirectUrl = "/api/payments/" + p.txnRef + "/go?t=" + p.redirectToken;
    return okStatus();
}

// ---------------- redirect page ----------------
static void errorPage(HttpResponse& rs, int status, const std::string& text) {
    rs.status = status; rs.contentType = "text/html; charset=utf-8";
    rs.headers.push_back(std::make_pair("Cache-Control", "no-store"));
    rs.body = "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Payment</title></head>"
              "<body style=\"font-family:sans-serif;background:#0b0b0b;color:#eee;text-align:center;padding:3rem 1rem\"><h1 style=\"color:#c9a24d\">Velora</h1><p>" + htmlEsc(text) +
              "</p><p><a style=\"color:#c9a24d\" href=\"/orders.html\">Back to my orders</a></p></body></html>";
}

void renderPaymentRedirect(AppContext& app, const std::string& ref, const std::string& token, HttpResponse& rs) {
    Payment* p = findPaymentByRef(app, ref);
    if (!p || token.empty() || !secureEquals(p->redirectToken, token)) { errorPage(rs, 404, "This payment link is not valid."); return; }
    if (p->redirectUsed || nowEpoch() > p->tokenExpires) { errorPage(rs, 410, "This payment link has expired. Open your order and choose \"Try payment again\"."); return; }
    Order* o = findOrder(app, p->orderId);
    std::string missing;
    if (!o || o->paymentStatus == "paid" || o->status != "new" || !providerConfigured(p->provider, missing)) { errorPage(rs, 409, "This order can no longer be paid online."); return; }
    p->redirectUsed = true; p->status = "pending"; p->updatedAt = nowIso(); savePayments(app);
    std::string action = providerUrl(p->provider);
    std::map<std::string, std::string> f;
    long long now = nowEpoch(); int off = app.cfg.timezoneOffsetMinutes;
    if (p->provider == "jazzcash") {
        f["pp_Version"] = "1.1"; f["pp_TxnType"] = "MWALLET"; f["pp_Language"] = "EN"; f["pp_MerchantID"] = env("VELORA_JAZZCASH_MERCHANT_ID");
        f["pp_Password"] = env("VELORA_JAZZCASH_PASSWORD"); f["pp_TxnRefNo"] = p->txnRef; f["pp_Amount"] = std::to_string((long long)p->amount * 100);
        f["pp_TxnCurrency"] = "PKR"; f["pp_TxnDateTime"] = stamp(now, off, false); f["pp_TxnExpiryDateTime"] = stamp(now + 3600, off, false);
        f["pp_BillReference"] = "billRef"; f["pp_Description"] = "Velora order " + o->id; f["pp_ReturnURL"] = returnUrl("jazzcash");
        f["ppmpf_1"] = "1"; f["ppmpf_2"] = "2"; f["ppmpf_3"] = "3"; f["ppmpf_4"] = "4"; f["ppmpf_5"] = "5";
        f["pp_SecureHash"] = jazzHash(f, env("VELORA_JAZZCASH_INTEGRITY_SALT"));
    } else {
        f["amount"] = std::to_string(p->amount) + ".0"; f["autoRedirect"] = "1"; f["expiryDate"] = stamp(now + 3600, off, true);
        f["orderRefNum"] = p->txnRef; f["postBackURL"] = returnUrl("easypaisa"); f["storeId"] = env("VELORA_EASYPAISA_STORE_ID");
        std::string pm = env("VELORA_EASYPAISA_PAYMENT_METHOD"); if (!pm.empty()) f["paymentMethod"] = pm;
        std::string plain;                                       // alphabetically sorted key=value pairs (std::map order)
        for (std::map<std::string, std::string>::const_iterator it = f.begin(); it != f.end(); ++it) plain += (plain.empty() ? "" : "&") + it->first + "=" + it->second;
        std::string enc;
        if (!aes128EcbEncrypt(env("VELORA_EASYPAISA_HASH_KEY"), plain, enc)) { errorPage(rs, 500, "Payment could not be started."); return; }
        f["merchantHashedReq"] = base64Encode(enc);
    }
    std::string html = "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><meta name=\"referrer\" content=\"no-referrer\"><title>Redirecting to " +
                       providerLabel(p->provider) + "</title></head><body style=\"font-family:sans-serif;background:#0b0b0b;color:#eee;text-align:center;padding:3rem 1rem\"><h1 style=\"color:#c9a24d\">Velora</h1>";
    if (p->mode == "sandbox") html += "<p style=\"border:1px solid #c9a24d;display:inline-block;padding:.4rem .8rem\">SANDBOX TEST MODE - no real money is charged.</p>";
    html += "<p>Taking you to " + providerLabel(p->provider) + " to complete your payment...</p><form id=\"payForm\" method=\"post\" action=\"" + htmlEsc(action) + "\">";
    for (std::map<std::string, std::string>::const_iterator it = f.begin(); it != f.end(); ++it)
        html += "<input type=\"hidden\" name=\"" + htmlEsc(it->first) + "\" value=\"" + htmlEsc(it->second) + "\">";
    html += "<noscript><button type=\"submit\">Continue to " + providerLabel(p->provider) + "</button></noscript></form><script src=\"/js/pages/payGo.js\"></script></body></html>";
    rs.status = 200; rs.contentType = "text/html; charset=utf-8"; rs.body = html;
    rs.headers.push_back(std::make_pair("Cache-Control", "no-store"));
    rs.headers.push_back(std::make_pair("Content-Security-Policy", "default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action " + originOf(action)));
}

// ---------------- state changes ----------------
void applyPaid(AppContext& app, Payment& p, const std::string& note) {
    if (p.status == "paid") return;                                          // idempotent: a paid attempt never changes again
    p.status = "paid"; p.updatedAt = nowIso(); if (!note.empty()) p.note = note;
    Order* o = findOrder(app, p.orderId);
    if (o && o->paymentStatus != "paid") {
        o->paymentStatus = "paid";
        StatusEntry e; e.at = nowIso(); e.status = o->status;
        if (o->status == "new") {
            e.note = "Payment verified (" + providerLabel(p.provider) + ", ref " + p.txnRef + ")";
            if (!app.orderQueue.contains(o->id)) app.orderQueue.enqueue(o->id);
        } else {
            e.note = "Payment received (" + providerLabel(p.provider) + ", ref " + p.txnRef + ") after the order was " + o->status + " - refund required";
        }
        o->history.push_back(e);
    }
    savePayments(app); saveOrders(app);
}

static void applyNotPaid(AppContext& app, Payment& p, const std::string& status, const std::string& code, const std::string& note) {
    if (p.status == "paid") return;
    p.status = status; p.responseCode = code; p.updatedAt = nowIso(); if (!note.empty()) p.note = note;
    Order* o = findOrder(app, p.orderId);
    if (o && o->paymentStatus != "paid" && (status == "failed" || status == "cancelled")) {
        // only the newest attempt decides the order's displayed state
        const Payment* last = latestPayment(app, p.orderId);
        if (last && last->txnRef == p.txnRef) o->paymentStatus = status;
    }
    savePayments(app); saveOrders(app);
}

void closePaymentsForOrder(AppContext& app, const std::string& orderId) {
    bool changed = false;
    for (size_t i = 0; i < app.payments.size(); i++)
        if (app.payments[i].orderId == orderId && (app.payments[i].status == "created" || app.payments[i].status == "pending")) { app.payments[i].status = "expired"; app.payments[i].redirectUsed = true; changed = true; }
    if (changed) savePayments(app);
}

// ---------------- verification (server to server) ----------------
// result: 1 = paid, 0 = still pending/unknown, -1 = failed.
// Works on a COPY of the payment and releases the global lock during the network call, so a slow provider cannot freeze the shop.
// The caller must look the payment up again afterwards (other requests may have changed or reallocated the list).
static HttpClientResult callProvider(AppContext& app, const std::string& url, const std::vector<std::string>& headers, const std::string& body) {
    if (app.apiLock) app.apiLock->unlock();
    HttpClientResult r = httpRequest("POST", url, headers, body, 10);
    if (app.apiLock) app.apiLock->lock();
    return r;
}

static int inquire(AppContext& app, const Payment& p, std::string& code, std::string& why) {
    code.clear(); why.clear();
    if (p.provider == "jazzcash") {
        std::map<std::string, std::string> f;
        f["pp_TxnRefNo"] = p.txnRef; f["pp_MerchantID"] = env("VELORA_JAZZCASH_MERCHANT_ID"); f["pp_Password"] = env("VELORA_JAZZCASH_PASSWORD");
        f["pp_SecureHash"] = jazzHash(f, env("VELORA_JAZZCASH_INTEGRITY_SALT"));
        std::vector<std::string> h; h.push_back("Content-Type: application/x-www-form-urlencoded");
        HttpClientResult r = callProvider(app, inquiryUrl("jazzcash"), h, formEncode(f));
        if (!r.ok) { why = "JazzCash could not be reached"; return 0; }
        JsonValue j;
        if (!parseJson(r.body, j) || j.type != JSON_OBJECT) { why = "JazzCash answered in an unexpected format"; return 0; }
        std::string rc = getString(j, "pp_ResponseCode"), pay = getString(j, "pp_PaymentResponseCode"), st = toLower(getString(j, "pp_Status"));
        std::string amt = getString(j, "pp_Amount"); code = pay.empty() ? rc : pay;
        if (rc != "000") return 0;                                            // the inquiry itself did not succeed or the transaction is unknown
        if (pay == "000" || st == "completed") {
            long long a = 0;
            if (!amt.empty() && (!parseIntSafe(amt, a) || a != (long long)p.amount * 100)) { why = "amount does not match the order"; return 0; }
            return 1;
        }
        if (st == "failed" || st == "cancelled" || st == "declined") return -1;
        return 0;
    }
    JsonWriter w; w.beginObject(); w.kv("orderId", p.txnRef); w.kv("storeId", env("VELORA_EASYPAISA_STORE_ID")); w.kv("accountNum", env("VELORA_EASYPAISA_ACCOUNT_NUM")); w.endObject();
    std::vector<std::string> h; h.push_back("Content-Type: application/json");
    h.push_back("Credentials: " + base64Encode(env("VELORA_EASYPAISA_USERNAME") + ":" + env("VELORA_EASYPAISA_PASSWORD")));
    HttpClientResult r = callProvider(app, inquiryUrl("easypaisa"), h, w.text());
    if (!r.ok) { why = "Easypaisa could not be reached"; return 0; }
    JsonValue j;
    if (!parseJson(r.body, j) || j.type != JSON_OBJECT) { why = "Easypaisa answered in an unexpected format"; return 0; }
    std::string st = toLower(getString(j, "transactionStatus")); code = getString(j, "responseCode");
    std::string amt = getString(j, "transactionAmount");
    if (st == "paid") {
        if (!amt.empty()) {
            double a = std::atof(amt.c_str());
            if (a < (double)p.amount - 0.005 || a > (double)p.amount + 0.005) { why = "amount does not match the order"; return 0; }
        }
        return 1;
    }
    if (st == "failed" || st == "declined" || st == "cancelled") return -1;
    return 0;
}

// Verifies one attempt with the provider and applies the answer. Returns "paid" | "failed" | "pending".
static std::string verifyAttempt(AppContext& app, const std::string& ref) {
    Payment* start = findPaymentByRef(app, ref);
    if (!start) return "pending";
    Payment snapshot = *start;
    std::string code, why;
    int r = inquire(app, snapshot, code, why);
    Payment* p = findPaymentByRef(app, ref);                                  // look up again: the list may have changed while unlocked
    if (!p) return "pending";
    if (r == 1) { applyPaid(app, *p, "Verified with " + providerLabel(p->provider) + " (" + code + ")"); return "paid"; }
    if (r == -1) { applyNotPaid(app, *p, "failed", code, "Provider reported the payment as failed"); return "failed"; }
    if (p->status != "paid") { p->responseCode = code; p->updatedAt = nowIso(); if (!why.empty()) p->note = why; savePayments(app); }
    return "pending";
}

Status refreshPayment(AppContext& app, const std::string& orderId, std::string& message) {
    Order* order = findOrder(app, orderId);
    if (!order) return makeError("NOT_FOUND", "Order not found.");
    if (!isOnlineProvider(order->paymentMethod)) return makeError("PAYMENT_UNAVAILABLE", "This order is not paid online.");
    if (order->paymentStatus == "paid") { message = "Payment already verified."; return okStatus(); }
    std::string missing, provider = order->paymentMethod;
    if (!providerConfigured(provider, missing)) return makeError("PAYMENT_UNAVAILABLE", providerLabel(provider) + " is not configured on this server, so the payment cannot be checked.");
    std::vector<std::string> refs;                                            // newest first; any attempt that was really paid counts
    for (int i = (int)app.payments.size() - 1; i >= 0; i--)
        if (app.payments[i].orderId == orderId && app.payments[i].status != "created") refs.push_back(app.payments[i].txnRef);   // "created" = never reached the provider
    std::string result = "pending";
    for (size_t i = 0; i < refs.size(); i++) {
        std::string r = verifyAttempt(app, refs[i]);
        if (r == "paid") { result = "paid"; break; }
        if (r == "failed") result = "failed";
    }
    if (refs.empty()) { message = "No payment has been started for this order yet."; return okStatus(); }
    message = result == "paid" ? "Payment verified." : result == "failed" ? "The provider reports that the payment failed." : "The payment is still pending with the provider.";
    return okStatus();
}

// ---------------- provider returns ----------------
static void redirectToConfirmation(HttpResponse& rs, const std::string& orderId, const std::string& pay) {
    rs.status = 303; rs.contentType = "text/plain; charset=utf-8"; rs.body = "";
    std::string loc = "/confirmation.html?order=" + orderId + "&pay=" + pay;
    rs.headers.push_back(std::make_pair("Location", loc)); rs.headers.push_back(std::make_pair("Cache-Control", "no-store"));
}
static void redirectError(HttpResponse& rs) {
    rs.status = 303; rs.contentType = "text/plain; charset=utf-8"; rs.body = "";
    rs.headers.push_back(std::make_pair("Location", "/orders.html?pay=error")); rs.headers.push_back(std::make_pair("Cache-Control", "no-store"));
}

static std::string field(const std::map<std::string, std::string>& m, const char* k) { std::map<std::string, std::string>::const_iterator it = m.find(k); return it == m.end() ? "" : it->second; }

void handleJazzCashReturn(AppContext& app, const std::map<std::string, std::string>& fields, HttpResponse& rs) {
    std::string salt = env("VELORA_JAZZCASH_INTEGRITY_SALT");
    Payment* p = findPaymentByRef(app, field(fields, "pp_TxnRefNo"));
    if (!p || p->provider != "jazzcash" || salt.empty()) { redirectError(rs); return; }
    std::string got = toLower(field(fields, "pp_SecureHash")), want = toLower(jazzHash(fields, salt));
    if (got.empty() || !secureEquals(got, want)) { redirectError(rs); return; }          // forged or damaged return: change nothing
    std::string code = field(fields, "pp_ResponseCode"), orderId = p->orderId, ref0 = p->txnRef;
    if (p->status == "paid") { redirectToConfirmation(rs, orderId, "paid"); return; }
    std::string amt = field(fields, "pp_Amount"); long long a = 0;
    if (code == "000") {
        bool amountOk = parseIntSafe(amt, a) && a == (long long)p->amount * 100;
        if (!amountOk) { applyNotPaid(app, *p, "pending", code, "Returned amount did not match the order; waiting for manual verification"); redirectToConfirmation(rs, orderId, "pending"); return; }
        if (toLower(env("VELORA_JAZZCASH_VERIFY_MODE")) == "signed_return") { applyPaid(app, *p, "Signed JazzCash return (000)"); redirectToConfirmation(rs, orderId, "paid"); return; }
        redirectToConfirmation(rs, orderId, verifyAttempt(app, ref0)); return;       // default: confirm with the inquiry API too
    }
    if (code == "124" || code == "157" || code == "210") { applyNotPaid(app, *p, "pending", code, "JazzCash reports the payment as pending"); redirectToConfirmation(rs, orderId, "pending"); return; }
    std::string verdict = verifyAttempt(app, ref0);                                 // a failure code: still ask the provider before trusting it
    Payment* again = findPaymentByRef(app, ref0);
    if (verdict == "pending" && again) applyNotPaid(app, *again, "failed", code, "JazzCash response " + code + ": " + field(fields, "pp_ResponseMessage").substr(0, 100));
    redirectToConfirmation(rs, orderId, verdict == "pending" ? "failed" : verdict);
}

void handleEasypaisaReturn(AppContext& app, const std::map<std::string, std::string>& params, HttpResponse& rs) {
    std::string ref = field(params, "orderRefNumber"); if (ref.empty()) ref = field(params, "orderRefNum");
    Payment* p = findPaymentByRef(app, ref);
    if (!p || p->provider != "easypaisa") { redirectError(rs); return; }
    std::string auth = field(params, "auth_token");
    if (!auth.empty() && field(params, "status").empty()) {                           // step 1 of Easypay: send the customer on to Confirm.jsf
        std::string idx = providerUrl("easypaisa"), confirm = idx;
        size_t k = confirm.rfind("Index.jsf");
        if (k != std::string::npos) confirm.replace(k, 9, "Confirm.jsf");
        rs.status = 303; rs.contentType = "text/plain; charset=utf-8"; rs.body = "";
        rs.headers.push_back(std::make_pair("Location", confirm + "?auth_token=" + urlEnc(auth) + "&postBackURL=" + urlEnc(returnUrl("easypaisa"))));   // opaque token, echoed to the same provider only
        return;
    }
    std::string orderId = p->orderId;
    if (p->status == "paid") { redirectToConfirmation(rs, orderId, "paid"); return; }
    std::string missing;
    if (!providerConfigured("easypaisa", missing)) { redirectToConfirmation(rs, orderId, "pending"); return; }
    redirectToConfirmation(rs, orderId, verifyAttempt(app, p->txnRef));                // the redirect itself proves nothing: always ask Easypaisa
}
