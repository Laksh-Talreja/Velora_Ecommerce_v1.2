// order_manager.cpp - see order_manager.h.
#include "order_manager.h"
#include "cart_manager.h"
#include "inventory_manager.h"
#include "payment_manager.h"
#include "storage.h"
#include "tracker.h"
#include "../dsa/sorting.h"
#include "../infra/utils.h"
#include <algorithm>

static Status serverError() { return makeError("SERVER_ERROR", "Something went wrong. Please try again."); }
static std::string qget(const Query& q, const char* k) { Query::const_iterator it = q.find(k); return it == q.end() ? "" : it->second; }

Order* findOrder(AppContext& app, const std::string& id) {
    for (size_t i = 0; i < app.orders.size(); i++) if (app.orders[i].id == id) return &app.orders[i];
    return 0;
}

// The allowed moves of the status table (spec 9.4).
std::vector<std::string> allowedStatuses(const std::string& s) {
    std::vector<std::string> v;
    if (s == "new") { v.push_back("confirmed"); v.push_back("cancelled"); }
    else if (s == "confirmed") { v.push_back("processing"); v.push_back("cancelled"); }
    else if (s == "processing") { v.push_back("shipped"); v.push_back("cancelled"); }
    else if (s == "shipped") { v.push_back("delivered"); v.push_back("returned"); }
    else if (s == "delivered") v.push_back("returned");
    return v;
}

void buildOrderQueue(AppContext& app) {
    app.orderQueue.clear();
    std::vector<SortItem> v;
    for (size_t i = 0; i < app.orders.size(); i++) {
        if (app.orders[i].status != "new" || orderNeedsPayment(app.orders[i])) continue;      // unpaid online orders wait for verified payment
        SortItem s; s.index = (int)i; s.text = app.orders[i].createdAt; v.push_back(s);
    }
    SortRule rule; rule.byText = true; rule.ascending = true;
    mergeSortVector(v, rule);                                    // oldest first (ties keep file order)
    for (size_t i = 0; i < v.size(); i++) app.orderQueue.enqueue(app.orders[v[i].index].id);
}

// ---------------- JSON ----------------
void writeOrder(const AppContext& app, const Order& o, JsonWriter& w, bool admin) {
    w.beginObject(); w.kv("id", o.id); w.kv("createdAt", o.createdAt); w.kv("status", o.status); w.kvBool("canCancel", o.status == "new");
    w.key("customer"); w.beginObject(); w.kv("id", o.customerId); w.kv("name", o.customerName); w.kv("phone", o.phone); w.kv("email", o.email); w.endObject();
    w.key("address"); w.beginObject(); w.kv("line", o.addressLine); w.kv("city", o.city); w.kv("postalCode", o.postalCode); w.kv("note", o.note); w.endObject();
    w.key("items"); w.beginArray();
    for (size_t i = 0; i < o.items.size(); i++) {
        const OrderItem& x = o.items[i];
        w.beginObject(); w.kv("productId", x.productId); w.kv("variantId", x.variantId); w.kv("name", x.name); w.kv("variantLabel", x.variantLabel);
        w.kv("image", x.image); w.kvNum("unitPrice", x.unitPrice); w.kvNum("quantity", x.quantity); w.kvNum("lineTotal", x.unitPrice * x.quantity); w.endObject();
    }
    w.endArray();
    w.kvNum("subtotal", o.subtotal); w.kvNum("discountAmount", o.discountAmount); w.kvNum("shipping", o.shipping); w.kvNum("total", o.total);
    if (o.discountCode.empty()) w.kvNull("discountCode"); else w.kv("discountCode", o.discountCode);
    w.kv("paymentMethod", o.paymentMethod);
    if (o.paymentProvider.empty()) w.kvNull("paymentProvider"); else w.kv("paymentProvider", o.paymentProvider);
    w.kv("paymentStatus", o.paymentStatus);
    w.kvBool("canPay", canPayAgain(o));
    { const Payment* lp = latestPayment(app, o.id); if (lp) w.kv("paymentReference", lp->txnRef); else w.kvNull("paymentReference"); }
    if (admin) { const Payment* lp = latestPayment(app, o.id); if (lp) { w.kv("paymentAttemptStatus", lp->status); w.kv("paymentMode", lp->mode); } }
    w.key("statusHistory"); w.beginArray();
    for (size_t i = 0; i < o.history.size(); i++) { w.beginObject(); w.kv("status", o.history[i].status); w.kv("at", o.history[i].at); w.kv("note", o.history[i].note); w.endObject(); }
    w.endArray();
    if (o.cancelReason.empty()) w.kvNull("cancelReason"); else w.kv("cancelReason", o.cancelReason);
    w.kv("estimatedDelivery", app.cfg.estimatedDelivery);
    if (admin) { w.key("allowedStatuses"); w.beginArray(); std::vector<std::string> a = allowedStatuses(o.status); for (size_t i = 0; i < a.size(); i++) w.str(a[i]); w.endArray(); }
    w.endObject();
}

void writeOrderSummary(const Order& o, JsonWriter& w) {
    int count = 0;
    for (size_t i = 0; i < o.items.size(); i++) count += o.items[i].quantity;
    w.beginObject(); w.kv("id", o.id); w.kv("createdAt", o.createdAt); w.kv("customerName", o.customerName); w.kvNum("itemCount", count); w.kvNum("total", o.total);
    w.kv("status", o.status); w.kv("paymentMethod", o.paymentMethod); w.kv("paymentStatus", o.paymentStatus); w.kvBool("canCancel", o.status == "new"); w.endObject();
}

// Newest orders first, using merge sort on the timestamp text.
static std::vector<int> newestFirst(const AppContext& app, const std::vector<int>& idx) {
    std::vector<SortItem> v;
    for (size_t i = 0; i < idx.size(); i++) { SortItem s; s.index = idx[i]; s.text = app.orders[idx[i]].createdAt; v.push_back(s); }
    SortRule rule; rule.byText = true; rule.ascending = false;
    mergeSortVector(v, rule);
    std::vector<int> out;
    for (size_t i = 0; i < v.size(); i++) out.push_back(v[i].index);
    return out;
}

void listOrdersForCustomer(AppContext& app, const std::string& customerId, const Query& q, JsonWriter& w) {
    std::vector<int> idx;
    for (size_t i = 0; i < app.orders.size(); i++) if (app.orders[i].customerId == customerId) idx.push_back((int)i);
    idx = newestFirst(app, idx);
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)idx.size(), 10, 50);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeOrderSummary(app.orders[idx[i]], w);
    w.endArray(); writePageMeta(w, pg); w.endObject();
}

void listOrdersAdmin(AppContext& app, const Query& q, JsonWriter& w) {
    std::string term = toLower(trim(qget(q, "q"))), from = qget(q, "from"), to = qget(q, "to"), status = qget(q, "status");
    std::vector<int> idx;
    for (size_t i = 0; i < app.orders.size(); i++) {
        const Order& o = app.orders[i];
        if (!term.empty() && !contains(toLower(o.id), term) && !contains(toLower(o.customerName), term) && !contains(o.phone, term)) continue;
        if (!status.empty() && o.status != status) continue;
        std::string day = isoToLocalDate(o.createdAt, app.cfg.timezoneOffsetMinutes);
        if (isValidDate(from) && day < from) continue;
        if (isValidDate(to) && day > to) continue;
        idx.push_back((int)i);
    }
    idx = newestFirst(app, idx);
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)idx.size(), 10, 100);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeOrderSummary(app.orders[idx[i]], w);
    w.endArray(); writePageMeta(w, pg); w.endObject();
}

void writeQueue(AppContext& app, JsonWriter& w) {
    std::vector<std::string> ids = app.orderQueue.toVector();
    w.beginObject(); w.kvNum("count", (long long)ids.size()); w.key("items"); w.beginArray();
    for (size_t i = 0; i < ids.size(); i++) { Order* o = findOrder(app, ids[i]); if (o) writeOrderSummary(*o, w); }
    w.endArray(); w.endObject();
}

// ---------------- create ----------------
static std::string nextOrderId(const AppContext& app) {
    long long max = 1000;
    for (size_t i = 0; i < app.orders.size(); i++) { long long n; if (app.orders[i].id.size() > 4 && parseIntSafe(app.orders[i].id.substr(4), n) && n > max) max = n; }
    return "ORD-" + std::to_string(max + 1);
}

static Status readCheckoutFields(AppContext& app, const JsonValue& b, Order& o, const Customer& account) {
    const JsonValue* c = getObject(b, "customer");
    const JsonValue* a = getObject(b, "address");
    if (!c) return fieldError("customer.name", "Please enter your full name.");
    if (!a) return fieldError("address.line", "Please enter your full delivery address.");
    std::string name = trim(stripControl(getString(*c, "name"), false)), phone;
    if (name.size() < 2 || name.size() > 60) return fieldError("customer.name", "Please enter your full name.");
    if (!normalisePkPhone(getString(*c, "phone"), phone)) return fieldError("customer.phone", "Enter a valid mobile number, like 0300 1234567.");
    if (!isValidEmail(trim(getString(*c, "email")))) return fieldError("customer.email", "Enter a valid email address.");
    std::string line = trim(stripControl(getString(*a, "line"), false)), city = trim(stripControl(getString(*a, "city"), false));
    std::string postal = trim(getString(*a, "postalCode")), note = trim(stripControl(getString(*a, "note"), true));
    if (city.size() < 2 || city.size() > 40) return fieldError("address.city", "Please enter your city.");
    if (line.size() < 10 || line.size() > 200) return fieldError("address.line", "Please enter your full delivery address.");
    if (postal.size() > 10 || !(postal.empty() || isAllDigits(postal))) return fieldError("address.postalCode", "Enter a valid postal code.");
    if (note.size() > 200) return fieldError("address.note", "Keep the note under 200 characters.");
    std::string method = getString(b, "paymentMethod"), provider = getString(b, "paymentProvider");
    if (isOnlineProvider(method)) {
        std::string missing;
        bool on = method == "easypaisa" ? app.cfg.payEasypaisa : app.cfg.payJazzcash;
        if (!on || !providerConfigured(method, missing))
            return makeError("PAYMENT_UNAVAILABLE", std::string(method == "easypaisa" ? "Easypaisa" : "JazzCash") + " payments are not available right now. Please choose another payment method.", "paymentMethod");
    }
    bool enabled = isOnlineProvider(method) || (method == "cod" && app.cfg.payCod) || (method == "card_demo" && app.cfg.payCard && app.cfg.appMode != "production") ||
                   (method == "wallet_demo" && app.cfg.payWallet && app.cfg.appMode != "production");
    if (!enabled) return fieldError("paymentMethod", "Choose an available payment method.");
    if (method == "wallet_demo" && provider != "easypaisa" && provider != "jazzcash") return fieldError("paymentProvider", "Choose Easypaisa or JazzCash.");
    o.customerId = account.id; o.customerName = name; o.phone = phone; o.email = account.email;     // the account e-mail is used
    o.addressLine = line; o.city = city; o.postalCode = postal; o.note = note;
    o.paymentMethod = method; o.paymentProvider = method == "wallet_demo" ? provider : (isOnlineProvider(method) ? method : "");
    o.paymentStatus = method == "cod" ? "pay_on_delivery" : isOnlineProvider(method) ? "awaiting_payment" : "paid_demo";
    return okStatus();
}

Status createOrder(AppContext& app, const std::string& customerId, const JsonValue& body, std::string& orderId) {
    const Customer* account = 0;
    for (size_t i = 0; i < app.customers.size(); i++) if (app.customers[i].id == customerId) account = &app.customers[i];
    if (!account) return makeError("UNAUTHORIZED", "Your session has expired. Please log in again.");
    Order o;
    Status s = readCheckoutFields(app, body, o, *account);
    if (!s.ok) return s;
    OwnerState& owner = getOwner(app, customerId);
    CartView cart = buildCartView(app, owner);                    // prices and totals are always recomputed here
    if (cart.items.empty()) return makeError("CART_EMPTY", "Your cart is empty.");
    for (size_t i = 0; i < cart.items.size(); i++) {
        if (cart.items[i].issue.empty()) continue;
        if (cart.items[i].maxQuantity == 0) return makeError("OUT_OF_STOCK", "This item is out of stock.", "quantity");
        return makeError("INSUFFICIENT_STOCK", "Only " + std::to_string(cart.items[i].maxQuantity) + " left in stock.", "quantity");
    }
    o.id = nextOrderId(app); o.createdAt = nowIso(); o.status = "new"; o.stockDeducted = false;
    for (size_t i = 0; i < cart.items.size(); i++) {
        OrderItem x; const CartItemView& c = cart.items[i];
        x.productId = c.productId; x.variantId = c.variantId; x.name = c.name; x.variantLabel = c.variantLabel; x.image = c.image; x.unitPrice = c.unitPrice; x.quantity = c.quantity;
        o.items.push_back(x);
    }
    o.subtotal = cart.subtotal; o.discountAmount = cart.discountAmount; o.shipping = cart.shipping; o.total = cart.total; o.discountCode = cart.discountCode;
    StatusEntry first; first.status = "new"; first.at = o.createdAt; first.note = "Order placed";
    o.history.push_back(first);
    for (size_t i = 0; i < app.discounts.size(); i++) if (!o.discountCode.empty() && app.discounts[i].code == o.discountCode) app.discounts[i].usedCount++;
    app.orders.push_back(o);
    if (!orderNeedsPayment(o)) app.orderQueue.enqueue(o.id);                 // online orders join the queue only once payment is verified
    owner.cart.clear(); owner.undo.clear(); owner.discountCode.clear();     // the order is final: undo cannot bring the cart back
    touchOwner(app, owner);
    orderId = o.id;
    bool ok = saveOrders(app) && saveDiscounts(app) && saveCarts(app);
    return ok ? okStatus() : serverError();
}

// ---------------- stock moves ----------------
static Status deductStock(AppContext& app, Order& o) {
    // 1. Check EVERY line first (nothing is changed unless all lines can be served). The variant is found by id, or - for orders
    //    placed before a product edit renamed its variants - by the label saved on the order line.
    for (size_t i = 0; i < o.items.size(); i++) {
        const Product* p = findProductConst(app, o.items[i].productId);
        if (!p) return makeError("VARIANT_NOT_FOUND", "Can't confirm: " + o.items[i].name + " no longer exists in the catalogue.");
        const Variant* v = resolveVariant(*p, o.items[i].variantId, o.items[i].variantLabel);
        if (!v) {
            Status e = makeError("VARIANT_NOT_FOUND", "Can't confirm: the option \"" + o.items[i].variantLabel + "\" of " + o.items[i].name + " no longer exists (the product was edited). Choose which current option this order line should use, or cancel the order.");
            e.detailsJson = "{\"index\":" + std::to_string(i) + ",\"name\":\"" + jsonEscape(o.items[i].name) + "\",\"variantLabel\":\"" + jsonEscape(o.items[i].variantLabel) + "\",\"options\":[";
            for (int k = 0; k < p->variantCount; k++) e.detailsJson += std::string(k ? "," : "") + "{\"id\":\"" + jsonEscape(p->variants[k].id) + "\",\"label\":\"" + jsonEscape(p->variants[k].label) + "\",\"stock\":" + std::to_string(p->variants[k].stock) + "}";
            e.detailsJson += "]}";
            return e;
        }
        long long need = 0;                                                  // the same variant may appear on two lines
        for (size_t j = 0; j < o.items.size(); j++) {
            const Product* pj = findProductConst(app, o.items[j].productId);
            if (pj == p && resolveVariant(*pj, o.items[j].variantId, o.items[j].variantLabel) == v) need += o.items[j].quantity;
        }
        if (v->stock < need)
            return makeError("INSUFFICIENT_STOCK", "Can't confirm: only " + std::to_string(v->stock) + " of " + o.items[i].name + " (" + o.items[i].variantLabel + ") left, but this order needs " + std::to_string(need) + ".");
    }
    // 2. Deduct and log. The order line is re-pointed to the real variant id so a later cancel restores the SAME variant.
    for (size_t i = 0; i < o.items.size(); i++) {
        Product* p = findProduct(app, o.items[i].productId);
        Variant* v = p ? resolveVariant(*p, o.items[i].variantId, o.items[i].variantLabel) : 0;
        if (!v) continue;
        o.items[i].variantId = v->id;
        v->stock -= o.items[i].quantity;
        addStockEntry(app, *p, *v, -o.items[i].quantity, "order_confirmed", o.id, "System");
    }
    o.stockDeducted = true;
    return okStatus();
}

static void restoreStock(AppContext& app, Order& o, const std::string& reason) {
    if (!o.stockDeducted) return;                                            // never restore stock that was not deducted (no double restore)
    for (size_t i = 0; i < o.items.size(); i++) {
        Product* p = findProduct(app, o.items[i].productId);
        Variant* v = p ? resolveVariant(*p, o.items[i].variantId, o.items[i].variantLabel) : 0;
        if (!v) continue;                                                    // the product / option was deleted: nothing to give back to
        v->stock += o.items[i].quantity;
        o.items[i].variantId = v->id;
        addStockEntry(app, *p, *v, o.items[i].quantity, reason, o.id, "System");
    }
    o.stockDeducted = false;
}

// Adds or removes the units of an order from the "purchases" counters.
static void adjustPurchases(AppContext& app, const Order& o, int sign) {
    for (size_t i = 0; i < o.items.size(); i++) {
        Product* p = findProduct(app, o.items[i].productId);
        if (!p) continue;
        p->purchases = std::max(0, p->purchases + sign * o.items[i].quantity);
        if (sign > 0) recordPurchase(app, o.customerId, *p, o.items[i].quantity);
    }
}

static Status saveAfterChange(AppContext& app) {
    bool ok = saveOrders(app) && saveProducts(app) && saveStockLog(app) && saveDiscounts(app);
    if (ok) rebuildCounters(app);
    return ok ? okStatus() : serverError();
}

// ---------------- status changes ----------------
Status changeOrderStatus(AppContext& app, const std::string& orderId, const std::string& status, const std::string& rawNote, std::string& message) {
    Order* o = findOrder(app, orderId);
    if (!o) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    std::string note = trim(stripControl(rawNote, false));
    if (note.size() > 200) return fieldError("note", "Keep the note under 200 characters.");
    std::vector<std::string> ok = allowedStatuses(o->status);
    if (std::find(ok.begin(), ok.end(), status) == ok.end()) return makeError("INVALID_STATUS_TRANSITION", "This order cannot move to that status.");
    if (status == "returned" && note.empty()) return fieldError("note", "Enter a reason.");
    message = "Order " + status + ".";
    if (status == "confirmed" && orderNeedsPayment(*o)) return makeError("PAYMENT_NOT_VERIFIED", "This order is waiting for an online payment that has not been verified yet. It cannot be confirmed until the payment is verified.");
    if (status == "confirmed") {
        Status s = deductStock(app, *o);
        if (!s.ok) return s;
        adjustPurchases(app, *o, +1);
        std::string front;
        if (app.orderQueue.peek(front) && front == o->id) app.orderQueue.dequeue(front);   // normal case: O(1) dequeue
        else app.orderQueue.removeById(o->id);                                              // confirmed out of turn: O(n)
        message = "Order confirmed. Stock updated.";
    } else if (status == "cancelled" || status == "returned") {
        bool wasSale = o->stockDeducted;
        restoreStock(app, *o, status == "cancelled" ? "order_cancelled" : "order_returned");
        if (wasSale) adjustPurchases(app, *o, -1);
        if (status == "cancelled") {
            app.orderQueue.removeById(o->id);
            if (isOnlineProvider(o->paymentMethod) && o->paymentStatus != "paid") { o->paymentStatus = "cancelled"; closePaymentsForOrder(app, o->id); }
            for (size_t i = 0; i < app.discounts.size(); i++) if (!o->discountCode.empty() && app.discounts[i].code == o->discountCode && app.discounts[i].usedCount > 0) app.discounts[i].usedCount--;
            message = wasSale ? "Order cancelled. Stock restored." : "Order cancelled.";
        } else message = "Order returned. Stock restored.";
    }
    o->status = status;
    StatusEntry e; e.status = status; e.at = nowIso(); e.note = note;
    o->history.push_back(e);
    return saveAfterChange(app);
}

Status cancelOrderAsAdmin(AppContext& app, const std::string& orderId, const std::string& rawReason, const std::string& rawNote, std::string& message) {
    std::string reason = trim(stripControl(rawReason, false)), note = trim(stripControl(rawNote, false));
    if (reason.empty() || reason.size() > 60) return fieldError("reason", "Choose a reason.");
    Order* o = findOrder(app, orderId);
    if (!o) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    Status s = changeOrderStatus(app, orderId, "cancelled", note.empty() ? reason : reason + " — " + note, message);
    if (s.ok) { o->cancelReason = reason; saveOrders(app); }
    return s;
}

Status cancelOrderAsCustomer(AppContext& app, const std::string& customerId, const std::string& orderId, const std::string& rawReason, std::string& message) {
    Order* o = findOrder(app, orderId);
    if (!o || o->customerId != customerId) return makeError("NOT_FOUND", "Order not found.");           // someone else's order looks missing
    if (o->status != "new") return makeError("INVALID_STATUS_TRANSITION", "This order can no longer be cancelled.");
    std::string reason = trim(stripControl(rawReason, false));
    if (reason.size() > 200) return fieldError("reason", "Keep the reason under 200 characters.");
    if (reason.empty()) reason = "Cancelled by customer";
    Status s = changeOrderStatus(app, orderId, "cancelled", reason, message);
    if (s.ok) { o->cancelReason = reason; message = "Order cancelled"; saveOrders(app); }
    return s;
}

Status processNextOrder(AppContext& app, std::string& orderId, std::string& message) {
    std::string front;
    if (!app.orderQueue.peek(front)) return makeError("QUEUE_EMPTY", "No orders are waiting.");
    Status s = changeOrderStatus(app, front, "confirmed", "Processed from the queue", message);
    if (!s.ok) return s;                                            // the order stays at the front of the queue
    orderId = front;
    message = "Order " + front + " confirmed";
    return okStatus();
}

// Admin repair: points one line of a not-yet-confirmed order at a current variant of the same product.
Status relinkOrderItem(AppContext& app, const std::string& orderId, long long index, const std::string& variantId, std::string& message) {
    Order* o = findOrder(app, orderId);
    if (!o) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    if (o->stockDeducted || o->status == "cancelled" || o->status == "returned" || o->status == "delivered")
        return makeError("INVALID_STATUS_TRANSITION", "This order's stock has already been handled, so its items can't be changed.");
    if (index < 0 || index >= (long long)o->items.size()) return fieldError("index", "Unknown order line.");
    OrderItem& it = o->items[(size_t)index];
    Product* p = findProduct(app, it.productId);
    Variant* v = 0;
    if (p) for (int k = 0; k < p->variantCount; k++) if (p->variants[k].id == variantId) v = &p->variants[k];
    if (!v) return fieldError("variantId", "Choose one of the product's current options.");
    it.variantId = v->id; it.variantLabel = v->label;
    StatusEntry e; e.status = o->status; e.at = nowIso(); e.note = "Order line " + std::to_string(index + 1) + " (" + it.name + ") re-linked to option " + v->label; o->history.push_back(e);
    if (!saveOrders(app)) return makeError("SERVER_ERROR", "Something went wrong. Please try again.");
    message = "Order line updated.";
    return okStatus();
}
