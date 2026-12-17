// tracker.cpp - see tracker.h. Counters are plain integers (O(1) updates).
#include "tracker.h"
#include "product_manager.h"
#include "storage.h"
#include "../infra/utils.h"
#include <algorithm>

OwnerState& getOwner(AppContext& app, const std::string& key) { return app.owners[key]; }

void touchOwner(AppContext& app, OwnerState& o) { (void)app; o.lastActivity = nowEpoch(); o.abandonedMarked = false; }

bool countsAsSale(const std::string& status) {
    return status == "confirmed" || status == "processing" || status == "shipped" || status == "delivered";
}

static CategoryCounter* counterFor(AppContext& app, const std::string& category) {
    for (size_t i = 0; i < app.categories.size() && i < (size_t)MAX_CATEGORIES; i++)
        if (app.categories[i].id == category) { app.categoryCounters[i].category = category; return &app.categoryCounters[i]; }
    return 0;
}

void rebuildCounters(AppContext& app) {
    for (int i = 0; i < MAX_CATEGORIES; i++) { app.categoryCounters[i].category = ""; app.categoryCounters[i].views = 0; app.categoryCounters[i].cartAdds = 0; app.categoryCounters[i].purchases = 0; }
    for (int i = 0; i < app.products.count(); i++) { Product& p = app.products.getAt(i); p.views = 0; p.cartAdds = 0; p.purchases = 0; }
    for (size_t i = 0; i < app.events.size(); i++) {
        const Event& e = app.events[i];
        Product* p = findProduct(app, e.productId);
        if (e.type == "view" && p) { p->views++; CategoryCounter* c = counterFor(app, p->category); if (c) c->views++; }
        else if (e.type == "cart_add" && p) { p->cartAdds++; CategoryCounter* c = counterFor(app, p->category); if (c) c->cartAdds++; }
        else if (e.type == "category_view") { CategoryCounter* c = counterFor(app, e.category); if (c) c->views++; }
    }
    for (size_t i = 0; i < app.orders.size(); i++) {           // purchases come from orders that count as sales
        if (!countsAsSale(app.orders[i].status)) continue;
        for (size_t k = 0; k < app.orders[i].items.size(); k++) {
            Product* p = findProduct(app, app.orders[i].items[k].productId);
            if (!p) continue;
            p->purchases += app.orders[i].items[k].quantity;
            CategoryCounter* c = counterFor(app, p->category);
            if (c) c->purchases += app.orders[i].items[k].quantity;
        }
    }
}

static Event makeEvent(const std::string& owner, const std::string& type, const std::string& productId, const std::string& category, const std::string& extra) {
    Event e; e.at = nowIso(); e.ownerKey = owner; e.type = type; e.productId = productId; e.category = category; e.extra = extra;
    return e;
}

void recordView(AppContext& app, const std::string& ownerKey, Product& p) {
    OwnerState& o = getOwner(app, ownerKey);
    o.recent.erase(std::remove(o.recent.begin(), o.recent.end(), p.id), o.recent.end());   // newest first, no duplicates
    o.recent.insert(o.recent.begin(), p.id);
    if (o.recent.size() > 12) o.recent.resize(12);
    std::string key = ownerKey + "|" + p.id;
    long long now = nowEpoch();
    std::map<std::string, long long>::iterator it = app.viewSeen.find(key);
    if (it != app.viewSeen.end() && now - it->second < 30) return;
    app.viewSeen[key] = now;
    p.views++;
    CategoryCounter* c = counterFor(app, p.category);
    if (c) c->views++;
    appendEvent(app, makeEvent(ownerKey, "view", p.id, p.category, ""));
}

void recordCartAdd(AppContext& app, const std::string& ownerKey, Product& p) {
    p.cartAdds++;
    CategoryCounter* c = counterFor(app, p.category);
    if (c) c->cartAdds++;
    appendEvent(app, makeEvent(ownerKey, "cart_add", p.id, p.category, ""));
}

void recordCategoryView(AppContext& app, const std::string& ownerKey, const std::string& category) {
    CategoryCounter* c = counterFor(app, category);
    if (c) c->views++;
    appendEvent(app, makeEvent(ownerKey, "category_view", "", category, ""));
}

void recordPurchase(AppContext& app, const std::string& ownerKey, const Product& p, int quantity) {
    appendEvent(app, makeEvent(ownerKey, "purchase", p.id, p.category, std::to_string(quantity)));
}

int markAbandonedCarts(AppContext& app) {
    int marked = 0;
    long long limit = nowEpoch() - (long long)app.cfg.abandonedMinutes * 60;
    for (std::map<std::string, OwnerState>::iterator it = app.owners.begin(); it != app.owners.end(); ++it) {
        OwnerState& o = it->second;
        if (o.cart.isEmpty() || o.abandonedMarked || o.lastActivity == 0 || o.lastActivity > limit) continue;
        o.abandonedMarked = true;
        marked++;
    }
    return marked;
}
