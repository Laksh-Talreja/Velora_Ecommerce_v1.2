// api_customer.cpp - storefront routes: catalog, cart, wishlist, compare, orders, contact.
#include "api_common.h"
#include "api_handlers.h"
#include "../infra/utils.h"
#include "../managers/cart_manager.h"
#include "../managers/content_manager.h"
#include "../managers/order_manager.h"
#include "../managers/payment_manager.h"
#include "../managers/recommendation_manager.h"
#include "../managers/storage.h"
#include "../managers/tracker.h"

static std::string pget(const PathParams& pp, const char* k) { PathParams::const_iterator it = pp.find(k); return it == pp.end() ? "" : it->second; }

// 0 = owner found, 1 = nobody identified (fine), 2 = error answered (bad token)
static int optionalOwner(AppContext& app, const HttpRequest& rq, HttpResponse& rs, OwnerInfo& owner) {
    std::map<std::string, std::string>::const_iterator sid = rq.headers.find("x-session-id");
    if (bearerToken(rq).empty() && (sid == rq.headers.end() || !isGuestSessionId(sid->second))) return 1;
    return resolveOwner(app, rq, rs, owner) ? 0 : 2;
}

// Reads productId / variantId / quantity from a cart body.
static bool readCartBody(const JsonValue& b, HttpResponse& rs, std::string& pid, std::string& vid, long long& qty, bool& qtyGiven) {
    pid = getString(b, "productId"); vid = getString(b, "variantId"); qty = 1; qtyGiven = has(b, "quantity");
    if (pid.empty() || !isValidIdFormat(pid)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "productId is required.", "productId"); return false; }
    if (qtyGiven && !getInt(b, "quantity", qty)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Quantity must be a whole number.", "quantity"); return false; }
    return true;
}

// ---------------- configuration and content ----------------
void hConfig(AppContext& app, const HttpRequest&, const PathParams&, HttpResponse& rs) { JsonWriter w; writeConfig(app, w); sendData(rs, w); }
void hHomeContent(AppContext& app, const HttpRequest&, const PathParams&, HttpResponse& rs) { JsonWriter w; writeHomeContent(app, w); sendData(rs, w); }
void hPage(AppContext& app, const HttpRequest&, const PathParams& pp, HttpResponse& rs) {
    JsonWriter w;
    if (failed(writePage(app, pget(pp, "slug"), w), rs)) return;
    sendData(rs, w);
}
void hCategories(AppContext& app, const HttpRequest&, const PathParams&, HttpResponse& rs) { JsonWriter w; writeCategoryList(app, true, w); sendData(rs, w); }

void hSummary(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    OwnerState& st = getOwner(app, o.ownerKey);
    CartView v = buildCartView(app, st);
    JsonWriter w;
    w.beginObject(); w.kvNum("cartCount", v.itemCount);
    w.key("wishlistIds"); if (o.isLoggedIn) writeWishlistIds(app, o.customerId, w); else { w.beginArray(); w.endArray(); }
    w.key("compareIds"); w.beginArray(); for (size_t i = 0; i < st.compare.size(); i++) w.str(st.compare[i]); w.endArray();
    w.key("customer");
    const Customer* c = 0;
    if (o.isLoggedIn) for (size_t i = 0; i < app.customers.size(); i++) if (app.customers[i].id == o.customerId) c = &app.customers[i];
    if (!c) w.nullValue(); else { w.beginObject(); w.kv("id", c->id); w.kv("name", c->name); w.endObject(); }
    w.endObject();
    sendData(rs, w);
}

// ---------------- catalog ----------------
void hProducts(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) { JsonWriter w; listProductsPublic(app, rq.query, w); sendData(rs, w); }
void hSuggest(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    std::map<std::string, std::string>::const_iterator q = rq.query.find("q");
    JsonWriter w; suggestProducts(app, q == rq.query.end() ? "" : q->second.substr(0, 60), w); sendData(rs, w);
}

void hProductGet(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    OwnerInfo o;
    int who = optionalOwner(app, rq, rs, o);
    if (who == 2) return;
    Product* p = findProduct(app, pget(pp, "id"));
    if (!p || !isVisible(app, *p)) { sendJsonError(rs, 404, "NOT_FOUND", "This product isn't available."); return; }
    std::map<std::string, std::string>::const_iterator t = rq.query.find("track");
    if (who == 0 && !(t != rq.query.end() && t->second == "0")) recordView(app, o.ownerKey, *p);
    JsonWriter w; w.beginObject(); w.key("product"); writeProduct(app, *p, w); w.endObject();
    sendData(rs, w);
}

void hReviewsList(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    JsonWriter w;
    if (failed(listReviewsPublic(app, pget(pp, "id"), rq.query, w), rs)) return;
    sendData(rs, w);
}

void hReviewCreate(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    JsonWriter w;
    if (failed(createReview(app, o.customerId, pget(pp, "id"), b, rq.clientIp, w), rs)) return;
    sendData(rs, w, 201);
}

void hRecommendations(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    int who = optionalOwner(app, rq, rs, o);
    if (who == 2) return;
    JsonWriter w;
    if (failed(writeRecommendations(app, who == 0 ? o.ownerKey : std::string("anonymous"), rq.query, w), rs)) return;
    sendData(rs, w);
}

void hRecentClear(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    getOwner(app, o.ownerKey).recent.clear();
    sendEmptyOk(rs, "{\"cleared\":true}");
}

void hEvents(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    JsonValue b;
    if (!readJsonBody(rq, rs, b)) return;
    if (getString(b, "type") != "category_view") { sendJsonError(rs, 400, "VALIDATION_ERROR", "Unknown event type.", "type"); return; }
    std::string cat = getString(b, "category");
    if (!findCategory(app, cat)) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Unknown category.", "category"); return; }
    recordCategoryView(app, o.ownerKey, cat);
    sendEmptyOk(rs, "{\"recorded\":true}");
}

// ---------------- cart ----------------
void hCartGet(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    sendCartOf(app, o.ownerKey, rs);
}

void hCartAdd(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b; std::string pid, vid; long long q; bool given;
    if (!resolveOwner(app, rq, rs, o) || !readJsonBody(rq, rs, b) || !readCartBody(b, rs, pid, vid, q, given)) return;
    if (failed(cartAdd(app, o.ownerKey, pid, vid, q, given), rs)) return;
    sendCartOf(app, o.ownerKey, rs);
}

void hCartUpdate(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b; std::string pid, vid; long long q; bool given;
    if (!resolveOwner(app, rq, rs, o) || !readJsonBody(rq, rs, b) || !readCartBody(b, rs, pid, vid, q, given)) return;
    if (!given) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Quantity is required.", "quantity"); return; }
    if (failed(cartUpdate(app, o.ownerKey, pid, vid, q), rs)) return;
    sendCartOf(app, o.ownerKey, rs);
}

void hCartRemove(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b; std::string pid, vid; long long q; bool given;
    if (!resolveOwner(app, rq, rs, o) || !readJsonBody(rq, rs, b) || !readCartBody(b, rs, pid, vid, q, given)) return;
    if (failed(cartRemove(app, o.ownerKey, pid, vid), rs)) return;
    sendCartOf(app, o.ownerKey, rs);
}

void hCartUndo(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    if (failed(cartUndo(app, o.ownerKey), rs)) return;
    sendCartOf(app, o.ownerKey, rs);
}

void hCartClear(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    cartClear(app, o.ownerKey);
    sendCartOf(app, o.ownerKey, rs);
}

void hCartDiscount(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!resolveOwner(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    if (failed(cartApplyDiscount(app, o.ownerKey, getString(b, "code")), rs)) return;
    sendCartOf(app, o.ownerKey, rs);
}

void hCartDiscountRemove(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    cartRemoveDiscount(app, o.ownerKey);
    sendCartOf(app, o.ownerKey, rs);
}

// ---------------- wishlist ----------------
void hWishlistGet(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    std::vector<std::string> ids = app.wishlists[o.customerId];
    JsonWriter w; w.beginObject(); w.key("items"); w.beginArray();
    for (size_t i = 0; i < ids.size(); i++) { const Product* p = findProductConst(app, ids[i]); if (p && isVisible(app, *p)) writeProduct(app, *p, w); }
    w.endArray(); w.key("wishlistIds"); writeWishlistIds(app, o.customerId, w); w.endObject();
    sendData(rs, w);
}

static void sendWishIds(AppContext& app, const std::string& cid, HttpResponse& rs) {
    JsonWriter w; w.beginObject(); w.key("wishlistIds"); writeWishlistIds(app, cid, w); w.endObject(); sendData(rs, w);
}

void hWishlistAdd(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    if (failed(wishlistAdd(app, o.customerId, getString(b, "productId")), rs)) return;
    sendWishIds(app, o.customerId, rs);
}

void hWishlistRemove(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    wishlistRemove(app, o.customerId, getString(b, "productId"));
    sendWishIds(app, o.customerId, rs);
}

void hWishlistClear(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    wishlistClear(app, o.customerId);
    sendWishIds(app, o.customerId, rs);
}

void hWishlistMove(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    if (failed(wishlistMoveToCart(app, o.customerId, getString(b, "productId"), getString(b, "variantId")), rs)) return;
    JsonWriter w; w.beginObject(); w.key("cart"); writeCart(buildCartView(app, getOwner(app, o.customerId)), w);
    w.key("wishlistIds"); writeWishlistIds(app, o.customerId, w); w.endObject();
    sendData(rs, w);
}

void hWishlistMoveAll(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    std::vector<std::string> moved; std::vector<std::pair<std::string, std::string> > skipped;
    wishlistMoveAll(app, o.customerId, moved, skipped);
    JsonWriter w; w.beginObject(); w.key("moved"); w.beginArray(); for (size_t i = 0; i < moved.size(); i++) w.str(moved[i]); w.endArray();
    w.key("skipped"); w.beginArray();
    for (size_t i = 0; i < skipped.size(); i++) { w.beginObject(); w.kv("productId", skipped[i].first); w.kv("reason", skipped[i].second); w.endObject(); }
    w.endArray();
    w.key("cart"); writeCart(buildCartView(app, getOwner(app, o.customerId)), w);
    w.key("wishlistIds"); writeWishlistIds(app, o.customerId, w); w.endObject();
    sendData(rs, w);
}

// ---------------- compare ----------------
void hCompareGet(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    JsonWriter w; writeCompare(app, o.ownerKey, w); sendData(rs, w);
}

void hCompareAdd(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!resolveOwner(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    if (failed(compareAdd(app, o.ownerKey, getString(b, "productId")), rs)) return;
    JsonWriter w; writeCompare(app, o.ownerKey, w); sendData(rs, w);
}

void hCompareRemove(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!resolveOwner(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    compareRemove(app, o.ownerKey, getString(b, "productId"));
    JsonWriter w; writeCompare(app, o.ownerKey, w); sendData(rs, w);
}

void hCompareClear(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!resolveOwner(app, rq, rs, o)) return;
    compareClear(app, o.ownerKey);
    JsonWriter w; writeCompare(app, o.ownerKey, w); sendData(rs, w);
}

// ---------------- orders ----------------
void hOrderCreate(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    std::string id;
    if (failed(createOrder(app, o.customerId, b, id), rs)) return;
    Order* created = findOrder(app, id);
    std::string redirect, payError;
    bool online = created && isOnlineProvider(created->paymentMethod);
    if (online) { Status ps = startPayment(app, *created, redirect); if (!ps.ok) payError = ps.message; }
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *created, w, false);
    w.key("payment");
    if (online && payError.empty()) { w.beginObject(); w.kv("provider", created->paymentMethod); w.kv("redirectUrl", redirect); w.endObject(); } else w.beginObject(), w.endObject();
    w.endObject();
    sendData(rs, w, 201);
}

// POST /orders/{id}/pay - a new payment attempt for an unpaid online order of this customer.
void hOrderPay(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    Order* ord = findOrder(app, pget(pp, "id"));
    if (!ord || ord->customerId != o.customerId) { sendJsonError(rs, 404, "NOT_FOUND", "Order not found."); return; }
    if (!canPayAgain(*ord)) { sendJsonError(rs, 422, "PAYMENT_UNAVAILABLE", "This order cannot be paid online right now."); return; }
    std::string redirect;
    if (failed(startPayment(app, *ord, redirect), rs)) return;
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *ord, w, false);
    w.key("payment"); w.beginObject(); w.kv("provider", ord->paymentMethod); w.kv("redirectUrl", redirect); w.endObject(); w.endObject();
    sendData(rs, w);
}

// POST /orders/{id}/payment/refresh - ask the provider what happened (the customer pressed "Check payment status").
void hOrderPaymentRefresh(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    Order* ord = findOrder(app, pget(pp, "id"));
    if (!ord || ord->customerId != o.customerId) { sendJsonError(rs, 404, "NOT_FOUND", "Order not found."); return; }
    int retry = 0;
    if (!app.limiter.consume("payrefresh:" + ord->id, 12, 600, nowEpoch(), retry)) { sendJsonError(rs, 429, "RATE_LIMITED", "Please wait a moment before checking again.", "", "{\"retryAfterSeconds\":" + std::to_string(retry) + "}"); return; }
    std::string message;
    std::string refreshId = ord->id;
    if (failed(refreshPayment(app, refreshId, message), rs)) return;
    ord = findOrder(app, refreshId);                                          // the order list may have changed while the lock was released
    if (!ord) { sendJsonError(rs, 404, "NOT_FOUND", "Order not found."); return; }
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *ord, w, false); w.kv("message", message); w.endObject();
    sendData(rs, w);
}

void hOrderMine(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    JsonWriter w; listOrdersForCustomer(app, o.customerId, rq.query, w); sendData(rs, w);
}

void hOrderGet(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    OwnerInfo o;
    if (!requireCustomer(app, rq, rs, o)) return;
    Order* ord = findOrder(app, pget(pp, "id"));
    if (!ord || ord->customerId != o.customerId) { sendJsonError(rs, 404, "NOT_FOUND", "Order not found."); return; }
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *ord, w, false); w.endObject();
    sendData(rs, w);
}

void hOrderCancel(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    OwnerInfo o; JsonValue b;
    if (!requireCustomer(app, rq, rs, o) || !readJsonBody(rq, rs, b)) return;
    std::string message;
    if (failed(cancelOrderAsCustomer(app, o.customerId, pget(pp, "id"), getString(b, "reason"), message), rs)) return;
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *findOrder(app, pget(pp, "id")), w, false); w.kv("message", message); w.endObject();
    sendData(rs, w);
}

// ---------------- contact / newsletter ----------------
void hContact(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b) || failed(sendContact(app, b, rq.clientIp), rs)) return;
    sendEmptyOk(rs, "{\"sent\":true}");
}

void hNewsletter(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    JsonValue b;
    if (!readJsonBody(rq, rs, b) || failed(subscribeNewsletter(app, b, rq.clientIp), rs)) return;
    sendEmptyOk(rs, "{\"subscribed\":true}");
}
