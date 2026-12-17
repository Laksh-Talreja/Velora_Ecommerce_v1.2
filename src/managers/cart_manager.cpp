// cart_manager.cpp - see cart_manager.h. Undo snapshots are pushed BEFORE each change.
#include "cart_manager.h"
#include "product_manager.h"
#include "storage.h"
#include "tracker.h"
#include "../infra/utils.h"
#include <algorithm>

static Status serverError() { return makeError("SERVER_ERROR", "Something went wrong. Please try again."); }

// ---------------- discounts ----------------
std::string discountStatus(const AppContext& app, const Discount& d) {
    std::string today = epochToLocalDate(nowEpoch(), app.cfg.timezoneOffsetMinutes);
    if (d.endDate < today) return "expired";
    return d.active ? "active" : "paused";
}

Status evaluateDiscount(AppContext& app, const std::string& code, const std::vector<CartItemView>& items, int& amount) {
    const Discount* d = 0;
    for (size_t i = 0; i < app.discounts.size(); i++) if (app.discounts[i].code == code) d = &app.discounts[i];
    std::string today = epochToLocalDate(nowEpoch(), app.cfg.timezoneOffsetMinutes);
    if (!d) return makeError("INVALID_DISCOUNT", "This code is not valid.", "code");
    std::string st = discountStatus(app, *d);
    if (st == "expired") return makeError("DISCOUNT_EXPIRED", "This code has expired.", "code");
    if (st == "paused" || d->startDate > today) return makeError("INVALID_DISCOUNT", "This code is not valid.", "code");
    if (d->usageLimit > 0 && d->usedCount >= d->usageLimit) return makeError("DISCOUNT_USED_UP", "This code has reached its usage limit.", "code");
    int subtotal = 0, eligible = 0;
    for (size_t i = 0; i < items.size(); i++) {
        subtotal += items[i].lineTotal;
        if (d->appliesAll || std::find(d->categories.begin(), d->categories.end(), items[i].category) != d->categories.end()) eligible += items[i].lineTotal;
    }
    if (subtotal < d->minOrder) return makeError("DISCOUNT_MIN_ORDER", "Add PKR " + std::to_string(d->minOrder - subtotal) + " more to use this code.", "code");
    if (eligible == 0) return makeError("INVALID_DISCOUNT", "This code does not apply to the items in your cart.", "code");
    long long raw = d->type == "percent" ? (long long)eligible * d->value / 100 : d->value;      // percent is rounded down
    amount = (int)std::min<long long>(raw, eligible);
    return okStatus();
}

// ---------------- cart view ----------------
// The most of one variant a customer may hold: its stock, or the owner's per-order limit when that is lower.
static int lineLimit(const Product& p, const Variant& v) { return p.maxPerOrder > 0 ? std::min(v.stock, p.maxPerOrder) : v.stock; }

CartView buildCartView(AppContext& app, OwnerState& o) {
    CartView v; v.itemCount = 0; v.subtotal = 0; v.discountAmount = 0; v.hasIssues = false;
    std::vector<CartLine> lines = o.cart.toVector();
    for (size_t i = 0; i < lines.size(); i++) {                    // a line whose variant id changed after a product edit is re-pointed, not lost
        const Product* p = findProductConst(app, lines[i].productId);
        const Variant* var = p ? resolveVariant(*p, lines[i].variantId, "") : 0;
        if (var && var->id != lines[i].variantId) {
            o.cart.removeNode(lines[i].productId, lines[i].variantId);
            o.cart.addOrMerge(lines[i].productId, var->id, lines[i].quantity, lines[i].addedAt);
        }
    }
    lines = o.cart.toVector();
    for (size_t i = 0; i < lines.size(); i++) {
        const Product* p = findProductConst(app, lines[i].productId);
        if (!p) continue;
        const Variant* var = resolveVariant(*p, lines[i].variantId, "");
        if (!var) continue;
        CartItemView it;
        it.productId = p->id; it.variantId = var->id; it.name = p->name; it.variantLabel = var->label; it.image = p->imageCount ? p->images[0] : "";
        it.color = var->color; it.option = var->option;
        for (int c = 0; c < p->colorCount; c++) if (!var->color.empty() && p->colors[c].name == var->color && p->colors[c].imageCount > 0) it.image = p->colors[c].images[0];
        it.category = p->category; it.unitPrice = effectivePrice(*p); it.quantity = lines[i].quantity; it.lineTotal = it.unitPrice * it.quantity;
        it.maxQuantity = lineLimit(*p, *var);
        if (!isVisible(app, *p)) it.issue = "This product is no longer available — please remove it";
        else if (var->stock == 0) it.issue = "Out of stock — please remove this item";
        else if (it.quantity > var->stock) it.issue = "Only " + std::to_string(var->stock) + " left — please reduce the quantity";
        else if (it.quantity > it.maxQuantity) it.issue = "You can buy up to " + std::to_string(it.maxQuantity) + " of this item — please reduce the quantity";
        if (!it.issue.empty()) v.hasIssues = true;
        v.subtotal += it.lineTotal; v.itemCount += it.quantity;
        v.items.push_back(it);
    }
    if (!o.discountCode.empty() && !v.items.empty()) {
        int amount = 0;
        if (evaluateDiscount(app, o.discountCode, v.items, amount).ok) { v.discountAmount = amount; v.discountCode = o.discountCode; }
        else o.discountCode.clear();                                  // a code that stopped being valid is dropped
    }
    int after = v.subtotal - v.discountAmount;
    v.shipping = (v.items.empty() || after >= app.cfg.freeShippingThreshold) ? 0 : app.cfg.shippingFee;
    v.total = after + v.shipping;
    v.freeShippingRemaining = std::max(0, app.cfg.freeShippingThreshold - after);
    v.canUndo = o.undo.peekLabel(v.undoLabel);
    return v;
}

void writeCart(const CartView& v, JsonWriter& w) {
    w.beginObject(); w.key("items"); w.beginArray();
    for (size_t i = 0; i < v.items.size(); i++) {
        const CartItemView& it = v.items[i];
        w.beginObject(); w.kv("productId", it.productId); w.kv("variantId", it.variantId); w.kv("name", it.name); w.kv("variantLabel", it.variantLabel);
        w.kv("image", it.image); w.kv("color", it.color); w.kv("option", it.option); w.kv("category", it.category); w.kvNum("unitPrice", it.unitPrice); w.kvNum("quantity", it.quantity); w.kvNum("lineTotal", it.lineTotal);
        w.kvNum("maxQuantity", it.maxQuantity);
        if (it.issue.empty()) w.kvNull("issue"); else w.kv("issue", it.issue);
        w.endObject();
    }
    w.endArray(); w.kvNum("itemCount", v.itemCount); w.kvNum("subtotal", v.subtotal);
    w.key("discount");
    if (v.discountCode.empty()) w.nullValue(); else { w.beginObject(); w.kv("code", v.discountCode); w.kvNum("amount", v.discountAmount); w.endObject(); }
    w.kvNum("shipping", v.shipping); w.kvNum("total", v.total); w.kvNum("freeShippingRemaining", v.freeShippingRemaining);
    w.kvBool("hasIssues", v.hasIssues); w.kvBool("canUndo", v.canUndo);
    if (v.canUndo) w.kv("undoLabel", v.undoLabel); else w.kvNull("undoLabel");
    w.endObject();
}

void saveCartIfCustomer(AppContext& app, const std::string& ownerKey) {
    if (!startsWith(ownerKey, "s_")) saveCarts(app);
}

// ---------------- cart operations ----------------
static std::string variantWord(const Product& p) { return p.variantType == "volume" ? "volume" : p.variantType == "option" ? "option" : "size"; }

static std::string describe(const Product& p, const Variant& v) { return p.variantCount > 1 ? p.name + " (" + v.label + ")" : p.name; }

// Checks quantity against stock (0 = out of stock) and the owner's optional per-order limit.
static Status checkStock(const Product& p, const Variant& v, long long quantity) {
    if (quantity < 1) return makeError("VALIDATION_ERROR", "Quantity must be at least 1.", "quantity");
    if (v.stock == 0) return makeError("OUT_OF_STOCK", "This item is out of stock.", "quantity");
    if (quantity > v.stock) return makeError("INSUFFICIENT_STOCK", "Only " + std::to_string(v.stock) + " left in stock.", "quantity");
    if (p.maxPerOrder > 0 && quantity > p.maxPerOrder) return makeError("VALIDATION_ERROR", "You can buy up to " + std::to_string(p.maxPerOrder) + " of this item.", "quantity");
    return okStatus();
}

static Status findVariant(AppContext& app, const std::string& productId, const std::string& variantId, Product*& p, Variant*& v) {
    p = findProduct(app, productId); v = 0;
    if (!p || !isVisible(app, *p)) return makeError("NOT_FOUND", "This product isn't available.");
    for (int k = 0; k < p->variantCount; k++) if (p->variants[k].id == variantId) v = &p->variants[k];   // adding to the cart needs an exact id
    if (variantId.empty() || !v) return makeError("VARIANT_REQUIRED", "Please choose a " + variantWord(*p) + ".", "variantId");
    return okStatus();
}

Status cartAdd(AppContext& app, const std::string& ownerKey, const std::string& productId, const std::string& variantId, long long quantity, bool quantityGiven) {
    Product* p; Variant* v;
    Status s = findVariant(app, productId, variantId, p, v);
    if (!s.ok) return s;
    if (!quantityGiven) quantity = 1;
    if (quantity < 1) return makeError("VALIDATION_ERROR", "Quantity must be at least 1.", "quantity");
    OwnerState& o = getOwner(app, ownerKey);
    CartNode* line = o.cart.find(p->id, v->id);
    long long total = (line ? line->quantity : 0) + quantity;
    s = checkStock(*p, *v, total);
    if (!s.ok) return s;
    o.undo.push("Added " + describe(*p, *v), o.cart);
    o.cart.addOrMerge(p->id, v->id, (int)quantity, nowIso());
    recordCartAdd(app, ownerKey, *p);
    touchOwner(app, o);
    saveCartIfCustomer(app, ownerKey);
    return okStatus();
}

Status cartUpdate(AppContext& app, const std::string& ownerKey, const std::string& productId, const std::string& variantId, long long quantity) {
    OwnerState& o = getOwner(app, ownerKey);
    Product* p = findProduct(app, productId);
    if (!p || !o.cart.find(productId, variantId)) return makeError("NOT_FOUND", "That item is no longer in your cart.");
    Variant* v = 0;
    for (int k = 0; k < p->variantCount; k++) if (p->variants[k].id == variantId) v = &p->variants[k];
    if (!v) return makeError("NOT_FOUND", "That item is no longer in your cart.");
    Status s = checkStock(*p, *v, quantity);
    if (!s.ok) return s;
    o.undo.push("Changed " + describe(*p, *v), o.cart);
    o.cart.setQuantity(productId, variantId, (int)quantity);
    touchOwner(app, o);
    saveCartIfCustomer(app, ownerKey);
    return okStatus();
}

Status cartRemove(AppContext& app, const std::string& ownerKey, const std::string& productId, const std::string& variantId) {
    OwnerState& o = getOwner(app, ownerKey);
    if (!o.cart.find(productId, variantId)) return okStatus();
    const Product* p = findProductConst(app, productId);
    std::string label = "Removed item";
    if (p) for (int k = 0; k < p->variantCount; k++) if (p->variants[k].id == variantId) label = "Removed " + describe(*p, p->variants[k]);
    o.undo.push(label, o.cart);
    o.cart.removeNode(productId, variantId);
    touchOwner(app, o);
    saveCartIfCustomer(app, ownerKey);
    return okStatus();
}

Status cartUndo(AppContext& app, const std::string& ownerKey) {
    OwnerState& o = getOwner(app, ownerKey);
    std::string label;
    if (!o.undo.pop(o.cart, label)) return makeError("NOTHING_TO_UNDO", "Nothing to undo.");
    touchOwner(app, o);
    saveCartIfCustomer(app, ownerKey);
    return okStatus();
}

Status cartClear(AppContext& app, const std::string& ownerKey) {
    OwnerState& o = getOwner(app, ownerKey);
    if (!o.cart.isEmpty()) o.undo.push("Cleared cart", o.cart);
    o.cart.clear();
    o.discountCode.clear();
    touchOwner(app, o);
    saveCartIfCustomer(app, ownerKey);
    return okStatus();
}

Status cartApplyDiscount(AppContext& app, const std::string& ownerKey, const std::string& rawCode) {
    std::string code = trim(rawCode);
    for (size_t i = 0; i < code.size(); i++) code[i] = (char)toupper((unsigned char)code[i]);
    if (code.empty() || code.size() > 20) return makeError("VALIDATION_ERROR", "Enter a discount code.", "code");
    OwnerState& o = getOwner(app, ownerKey);
    CartView v = buildCartView(app, o);
    if (v.items.empty()) return makeError("CART_EMPTY", "Your cart is empty.");
    int amount = 0;
    Status s = evaluateDiscount(app, code, v.items, amount);
    if (!s.ok) return s;
    o.discountCode = code;
    touchOwner(app, o);
    saveCartIfCustomer(app, ownerKey);
    return okStatus();
}

void cartRemoveDiscount(AppContext& app, const std::string& ownerKey) {
    getOwner(app, ownerKey).discountCode.clear();
    saveCartIfCustomer(app, ownerKey);
}

// Moves a guest's cart, compare list and recent views into the account (lines merge, stock cap).
void mergeGuestIntoCustomer(AppContext& app, const std::string& guestKey, const std::string& customerId) {
    std::map<std::string, OwnerState>::iterator g = app.owners.find(guestKey);
    if (g == app.owners.end() || guestKey == customerId) return;
    OwnerState& from = g->second;
    OwnerState& to = getOwner(app, customerId);
    std::vector<CartLine> lines = from.cart.toVector();
    for (size_t i = 0; i < lines.size(); i++) {
        const Product* p = findProductConst(app, lines[i].productId);
        int cap = 100000;
        if (p) for (int k = 0; k < p->variantCount; k++) if (p->variants[k].id == lines[i].variantId && p->variants[k].stock > 0) cap = lineLimit(*p, p->variants[k]);
        CartNode* same = to.cart.find(lines[i].productId, lines[i].variantId);
        int qty = std::min(cap, (same ? same->quantity : 0) + lines[i].quantity);
        if (same) to.cart.setQuantity(lines[i].productId, lines[i].variantId, qty);
        else to.cart.addOrMerge(lines[i].productId, lines[i].variantId, qty, lines[i].addedAt);
    }
    if (to.discountCode.empty()) to.discountCode = from.discountCode;
    if (to.compare.empty()) to.compare = from.compare;
    for (size_t i = 0; i < from.recent.size(); i++) if (std::find(to.recent.begin(), to.recent.end(), from.recent[i]) == to.recent.end()) to.recent.push_back(from.recent[i]);
    if (to.recent.size() > 12) to.recent.resize(12);
    app.owners.erase(g);
    touchOwner(app, to);
    saveCarts(app);
}

// ---------------- wishlist ----------------
void writeWishlistIds(AppContext& app, const std::string& customerId, JsonWriter& w) {
    w.beginArray();
    std::vector<std::string>& ids = app.wishlists[customerId];
    for (size_t i = 0; i < ids.size(); i++) w.str(ids[i]);
    w.endArray();
}

Status wishlistAdd(AppContext& app, const std::string& customerId, const std::string& productId) {
    Product* p = findProduct(app, productId);
    if (!p) return makeError("NOT_FOUND", "This product isn't available.");
    std::vector<std::string>& ids = app.wishlists[customerId];
    if (std::find(ids.begin(), ids.end(), productId) == ids.end()) ids.insert(ids.begin(), productId);
    return saveWishlists(app) ? okStatus() : serverError();
}

void wishlistRemove(AppContext& app, const std::string& customerId, const std::string& productId) {
    std::vector<std::string>& ids = app.wishlists[customerId];
    ids.erase(std::remove(ids.begin(), ids.end(), productId), ids.end());
    saveWishlists(app);
}

void wishlistClear(AppContext& app, const std::string& customerId) { app.wishlists[customerId].clear(); saveWishlists(app); }

Status wishlistMoveToCart(AppContext& app, const std::string& customerId, const std::string& productId, const std::string& variantId) {
    Status s = cartAdd(app, customerId, productId, variantId, 1, true);
    if (!s.ok) return s;
    wishlistRemove(app, customerId, productId);
    return okStatus();
}

void wishlistMoveAll(AppContext& app, const std::string& customerId, std::vector<std::string>& moved, std::vector<std::pair<std::string, std::string> >& skipped) {
    std::vector<std::string> ids = app.wishlists[customerId];
    for (size_t i = 0; i < ids.size(); i++) {
        const Product* p = findProductConst(app, ids[i]);
        if (!p || !isVisible(app, *p)) { skipped.push_back(std::make_pair(ids[i], std::string("No longer available"))); continue; }
        const Variant* firstInStock = 0;
        for (int k = 0; k < p->variantCount; k++) if (p->variants[k].stock > 0 && !firstInStock) firstInStock = &p->variants[k];
        if (!firstInStock) { skipped.push_back(std::make_pair(ids[i], std::string("Out of stock"))); continue; }
        if (p->variantCount > 1) { skipped.push_back(std::make_pair(ids[i], std::string("Choose a " + variantWord(*p)))); continue; }
        Status s = cartAdd(app, customerId, ids[i], firstInStock->id, 1, true);
        if (s.ok) { moved.push_back(ids[i]); wishlistRemove(app, customerId, ids[i]); }
        else skipped.push_back(std::make_pair(ids[i], s.message));
    }
}

// ---------------- compare ----------------
static void cleanCompare(AppContext& app, OwnerState& o) {
    std::vector<std::string> keep;
    for (size_t i = 0; i < o.compare.size(); i++) { const Product* p = findProductConst(app, o.compare[i]); if (p && isVisible(app, *p)) keep.push_back(o.compare[i]); }
    o.compare = keep;
}

Status compareAdd(AppContext& app, const std::string& ownerKey, const std::string& productId) {
    Product* p = findProduct(app, productId);
    if (!p || !isVisible(app, *p)) return makeError("NOT_FOUND", "This product isn't available.");
    OwnerState& o = getOwner(app, ownerKey);
    cleanCompare(app, o);
    if (std::find(o.compare.begin(), o.compare.end(), productId) != o.compare.end()) return okStatus();
    if (!o.compare.empty()) {
        const Product* first = findProductConst(app, o.compare[0]);
        if (first && first->category != p->category) return makeError("COMPARE_CATEGORY_MISMATCH", "You can only compare products from the same category.");
    }
    if (o.compare.size() >= 3) return makeError("COMPARE_LIMIT", "You can compare up to 3 products.");
    o.compare.push_back(productId);
    return okStatus();
}

void compareRemove(AppContext& app, const std::string& ownerKey, const std::string& productId) {
    OwnerState& o = getOwner(app, ownerKey);
    o.compare.erase(std::remove(o.compare.begin(), o.compare.end(), productId), o.compare.end());
}

void compareClear(AppContext& app, const std::string& ownerKey) { getOwner(app, ownerKey).compare.clear(); }

void writeCompare(AppContext& app, const std::string& ownerKey, JsonWriter& w) {
    OwnerState& o = getOwner(app, ownerKey);
    cleanCompare(app, o);
    w.beginObject();
    const Product* first = o.compare.empty() ? 0 : findProductConst(app, o.compare[0]);
    if (first) w.kv("category", first->category); else w.kvNull("category");
    w.key("items"); w.beginArray();
    for (size_t i = 0; i < o.compare.size(); i++) { const Product* p = findProductConst(app, o.compare[i]); if (p) writeProduct(app, *p, w); }
    w.endArray();
    w.key("compareIds"); w.beginArray(); for (size_t i = 0; i < o.compare.size(); i++) w.str(o.compare[i]); w.endArray();
    w.endObject();
}
