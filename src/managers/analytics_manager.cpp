// analytics_manager.cpp - numbers come from the events log (views, cart adds) and the orders (sales, purchases).
#include "analytics_manager.h"
#include "cart_manager.h"
#include "inventory_manager.h"
#include "order_manager.h"
#include "tracker.h"
#include "../dsa/sorting.h"
#include "../infra/utils.h"
#include <algorithm>

static std::string qget(const Query& q, const char* k) { Query::const_iterator it = q.find(k); return it == q.end() ? "" : it->second; }
static std::string today(const AppContext& app) { return epochToLocalDate(nowEpoch(), app.cfg.timezoneOffsetMinutes); }

// ---------------- date ranges ----------------
static Status readRange(AppContext& app, const Query& q, bool dashboard, DateRange& r) {
    std::string t = today(app), range = qget(q, "range"), from = qget(q, "from"), to = qget(q, "to");
    if (dashboard && range.empty()) range = "week";
    if (range == "today") { r.from = t; r.to = t; }
    else if (range == "week") { r.from = addDays(t, -6); r.to = t; }
    else if (range == "month") { r.from = t.substr(0, 8) + "01"; r.to = t; }
    else if (range == "last30") { r.from = addDays(t, -29); r.to = t; }
    else if (range.empty() || range == "custom") {
        if (range.empty() && from.empty() && to.empty()) { r.from = addDays(t, -29); r.to = t; }
        else {
            if (!isValidDate(from)) return makeError("VALIDATION_ERROR", "Choose a valid start date.", "from");
            if (!isValidDate(to)) return makeError("VALIDATION_ERROR", "Choose a valid end date.", "to");
            r.from = from; r.to = to;
        }
    } else return makeError("VALIDATION_ERROR", "Unknown range.", "range");
    if (r.from > r.to) return makeError("VALIDATION_ERROR", "The end date can't be before the start date.", "to");
    if (daysBetween(r.from, r.to) > 366) return makeError("VALIDATION_ERROR", "Choose a range of at most one year.", "to");
    return okStatus();
}

static bool inRange(const AppContext& app, const std::string& iso, const DateRange& r) {
    std::string d = isoToLocalDate(iso, app.cfg.timezoneOffsetMinutes);
    return d >= r.from && d <= r.to;
}

// ---------------- collected numbers ----------------
struct ProdStat { int index, views, cartAdds, purchases, revenue; };
struct DayStat { std::string date; int orders, sales, cancelled, views, cartAdds, purchases; };
struct CatStat { std::string id, name; int views, cartAdds, purchases, sales; };

struct Collected {
    std::vector<ProdStat> products;
    std::vector<DayStat> days;
    std::vector<CatStat> cats;
    int sales, orders, saleOrders, cancelled, views, cartAdds, purchases;
};

static int dayIndex(const Collected& c, const AppContext& app, const std::string& iso) {
    std::string d = isoToLocalDate(iso, app.cfg.timezoneOffsetMinutes);
    for (size_t i = 0; i < c.days.size(); i++) if (c.days[i].date == d) return (int)i;
    return -1;
}

static CatStat* catOf(Collected& c, const std::string& id) {
    for (size_t i = 0; i < c.cats.size(); i++) if (c.cats[i].id == id) return &c.cats[i];
    return 0;
}

static void collectEvents(AppContext& app, const DateRange& r, Collected& c) {
    for (size_t i = 0; i < app.events.size(); i++) {
        const Event& e = app.events[i];
        if (!inRange(app, e.at, r)) continue;
        int di = dayIndex(c, app, e.at);
        int pi = e.productId.empty() ? -1 : app.productIndex.find(e.productId);
        CatStat* cat = catOf(c, pi >= 0 ? app.products.getAt(pi).category : e.category);
        if (e.type == "view" && pi >= 0) { c.products[pi].views++; c.views++; if (di >= 0) c.days[di].views++; if (cat) cat->views++; }
        else if (e.type == "cart_add" && pi >= 0) { c.products[pi].cartAdds++; c.cartAdds++; if (di >= 0) c.days[di].cartAdds++; if (cat) cat->cartAdds++; }
        else if (e.type == "category_view" && cat) cat->views++;
    }
}

static void collectOrders(AppContext& app, const DateRange& r, Collected& c) {
    for (size_t i = 0; i < app.orders.size(); i++) {
        const Order& o = app.orders[i];
        if (!inRange(app, o.createdAt, r)) continue;
        int di = dayIndex(c, app, o.createdAt);
        c.orders++;
        if (di >= 0) c.days[di].orders++;
        if (o.status == "cancelled") { c.cancelled++; if (di >= 0) c.days[di].cancelled++; }
        if (!countsAsSale(o.status)) continue;
        c.sales += o.total; c.saleOrders++;
        if (di >= 0) c.days[di].sales += o.total;
        for (size_t k = 0; k < o.items.size(); k++) {
            int pi = app.productIndex.find(o.items[k].productId);
            c.purchases += o.items[k].quantity;
            if (di >= 0) c.days[di].purchases += o.items[k].quantity;
            if (pi < 0) continue;
            c.products[pi].purchases += o.items[k].quantity; c.products[pi].revenue += o.items[k].unitPrice * o.items[k].quantity;
            CatStat* cat = catOf(c, app.products.getAt(pi).category);
            if (cat) { cat->purchases += o.items[k].quantity; cat->sales += o.items[k].unitPrice * o.items[k].quantity; }
        }
    }
}

static Collected collect(AppContext& app, const DateRange& r) {
    Collected c; c.sales = c.orders = c.saleOrders = c.cancelled = c.views = c.cartAdds = c.purchases = 0;
    for (int i = 0; i < app.products.count(); i++) { ProdStat p; p.index = i; p.views = p.cartAdds = p.purchases = p.revenue = 0; c.products.push_back(p); }
    for (size_t i = 0; i < app.categories.size(); i++) { CatStat k; k.id = app.categories[i].id; k.name = app.categories[i].name; k.views = k.cartAdds = k.purchases = k.sales = 0; c.cats.push_back(k); }
    for (std::string d = r.from; d <= r.to; d = addDays(d, 1)) { DayStat s; s.date = d; s.orders = s.sales = s.cancelled = s.views = s.cartAdds = s.purchases = 0; c.days.push_back(s); }
    collectEvents(app, r, c);
    collectOrders(app, r, c);
    return c;
}

// Percentage with one decimal; a zero denominator gives "no value" (-1).
static double pct(long long a, long long b) { return b == 0 ? -1 : (double)((a * 1000 + b / 2) / b) / 10.0; }
static void writePct(JsonWriter& w, const char* key, double v) { w.key(key); if (v < 0) w.nullValue(); else w.real(v, 1); }

static int scoreOf(const AppContext& app, const ProdStat& p) { return p.views * app.cfg.weightView + p.cartAdds * app.cfg.weightCartAdd + p.purchases * app.cfg.weightPurchase; }

// Product indexes ordered by a number (Quick Sort, descending unless asked otherwise).
static std::vector<int> orderProducts(const AppContext& app, const Collected& c, int mode, bool descending) {
    std::vector<SortItem> v;
    for (size_t i = 0; i < c.products.size(); i++) {
        SortItem s; s.index = (int)i;
        s.number = mode == 0 ? scoreOf(app, c.products[i]) : mode == 1 ? c.products[i].views : mode == 2 ? c.products[i].purchases : c.products[i].cartAdds;
        v.push_back(s);
    }
    SortRule rule; rule.byText = false; rule.ascending = !descending;
    quickSortVector(v, rule);
    std::vector<int> out;
    for (size_t i = 0; i < v.size(); i++) out.push_back(v[i].index);
    return out;
}

static void writeBest(const AppContext& app, const Collected& c, bool views, JsonWriter& w) {
    std::vector<int> o = orderProducts(app, c, views ? 1 : 2, true);
    int best = o.empty() ? -1 : o[0];
    int n = best < 0 ? 0 : (views ? c.products[best].views : c.products[best].purchases);
    if (best < 0 || n == 0) { w.nullValue(); return; }
    w.beginObject(); w.kv("productId", app.products.getAt(best).id); w.kv("name", app.products.getAt(best).name);
    w.kvNum(views ? "views" : "units", n); w.kvNum("count", n); w.endObject();
}

static void writeAbandoned(AppContext& app, JsonWriter& w) {
    w.beginArray();
    for (std::map<std::string, OwnerState>::iterator it = app.owners.begin(); it != app.owners.end(); ++it) {
        if (!it->second.abandonedMarked || it->second.cart.isEmpty()) continue;
        CartView v = buildCartView(app, it->second);
        w.beginObject(); w.kv("sessionId", it->first); w.kvNum("itemCount", v.itemCount); w.kvNum("value", v.subtotal); w.kv("lastActivityAt", epochToIso(it->second.lastActivity)); w.endObject();
    }
    w.endArray();
}

static int abandonedCount(AppContext& app) {
    int n = 0;
    for (std::map<std::string, OwnerState>::iterator it = app.owners.begin(); it != app.owners.end(); ++it) if (it->second.abandonedMarked && !it->second.cart.isEmpty()) n++;
    return n;
}

// ---------------- dashboard ----------------
static void writeLowStock(AppContext& app, JsonWriter& w) {
    std::vector<InventoryRow> rows = inventoryRows(app);
    std::vector<SortItem> v;
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].stockStatus != "in_stock") { SortItem s; s.index = (int)i; s.number = rows[i].stock; v.push_back(s); }
    SortRule rule; rule.byText = false; rule.ascending = true;
    insertionSortVector(v, rule);
    w.beginArray();
    for (size_t i = 0; i < v.size() && i < 5; i++) {
        const InventoryRow& r = rows[v[i].index];
        w.beginObject(); w.kv("productId", r.productId); w.kv("name", r.name); w.kv("variantId", r.variantId); w.kv("variantLabel", r.variantLabel); w.kvNum("stock", r.stock); w.kv("stockStatus", r.stockStatus); w.endObject();
    }
    w.endArray();
}

static void writeInterestRows(AppContext& app, const Collected& c, int limit, JsonWriter& w, bool full) {
    std::vector<int> o = orderProducts(app, c, 1, true);
    int n = 0;
    w.beginArray();
    for (size_t i = 0; i < o.size() && n < limit; i++) {
        const ProdStat& p = c.products[o[i]];
        double conv = pct(p.purchases, p.views);
        if (p.views < app.cfg.highViewsMin || conv < 0 || conv >= app.cfg.lowConversionPct) continue;
        n++;
        w.beginObject(); w.kv("productId", app.products.getAt(p.index).id); w.kv("name", app.products.getAt(p.index).name); w.kvNum("views", p.views);
        if (full) w.kvNum("cartAdds", p.cartAdds);
        w.kvNum("purchases", p.purchases); writePct(w, full ? "conversionPct" : "conversionPct", conv);
        if (full) w.kv("hint", p.cartAdds > p.purchases * 3 ? "Added to carts but rarely bought - check price or delivery cost" : "Viewed a lot - improve photos and description");
        w.endObject();
    }
    w.endArray();
}

Status writeDashboard(AppContext& app, const Query& q, JsonWriter& w) {
    markAbandonedCarts(app);
    DateRange r;
    Status s = readRange(app, q, true, r);
    if (!s.ok) return s;
    Collected c = collect(app, r);
    int pending = 0, completed = 0, cancelled = 0, low = 0, out = 0;
    for (size_t i = 0; i < app.orders.size(); i++) { if (app.orders[i].status == "new") pending++; if (app.orders[i].status == "delivered") completed++; if (app.orders[i].status == "cancelled") cancelled++; }
    std::vector<InventoryRow> rows = inventoryRows(app);
    for (size_t i = 0; i < rows.size(); i++) { if (rows[i].stockStatus == "low_stock") low++; if (rows[i].stockStatus == "out_of_stock") out++; }
    w.beginObject();
    w.key("range"); w.beginObject(); w.kv("from", r.from); w.kv("to", r.to); w.endObject();
    w.key("cards"); w.beginObject();
    w.kvNum("sales", c.sales); w.kvNum("orders", c.orders); w.kvNum("pending", pending); w.kvNum("completed", completed); w.kvNum("cancelled", cancelled);
    w.kvNum("products", app.products.count()); w.kvNum("lowStock", low); w.kvNum("outOfStock", out);
    w.key("mostViewed"); writeBest(app, c, true, w); w.key("mostPurchased"); writeBest(app, c, false, w);
    w.endObject();
    w.key("salesSeries"); w.beginArray();
    for (size_t i = 0; i < c.days.size(); i++) { w.beginObject(); w.kv("date", c.days[i].date); w.kvNum("total", c.days[i].sales); w.endObject(); }
    w.endArray();
    w.key("topProducts"); w.beginArray();
    std::vector<int> top = orderProducts(app, c, 2, true);
    for (size_t i = 0, n = 0; i < top.size() && n < 5; i++) {
        if (c.products[top[i]].purchases == 0) break;
        n++; w.beginObject(); w.kv("productId", app.products.getAt(top[i]).id); w.kv("name", app.products.getAt(top[i]).name); w.kvNum("purchases", c.products[top[i]].purchases); w.endObject();
    }
    w.endArray();
    w.key("categoryInterest"); w.beginArray();
    for (size_t i = 0; i < c.cats.size(); i++) { w.beginObject(); w.kv("category", c.cats[i].name); w.kvNum("views", c.cats[i].views); w.kvNum("cartAdds", c.cats[i].cartAdds); w.kvNum("purchases", c.cats[i].purchases); w.endObject(); }
    w.endArray();
    w.key("recentOrders"); w.beginArray();
    std::vector<SortItem> v;
    for (size_t i = 0; i < app.orders.size(); i++) { SortItem it; it.index = (int)i; it.text = app.orders[i].createdAt; v.push_back(it); }
    SortRule rule; rule.byText = true; rule.ascending = false;
    mergeSortVector(v, rule);
    for (size_t i = 0; i < v.size() && i < 5; i++) writeOrderSummary(app.orders[v[i].index], w);
    w.endArray();
    w.key("lowStockItems"); writeLowStock(app, w);
    w.key("highInterestLowSales"); writeInterestRows(app, c, 3, w, false);
    w.endObject();
    return okStatus();
}

// ---------------- analytics tabs ----------------
static void writeProductRows(AppContext& app, const Collected& c, const std::vector<int>& order, size_t limit, JsonWriter& w) {
    w.beginArray();
    for (size_t i = 0; i < order.size() && i < limit; i++) {
        const ProdStat& p = c.products[order[i]]; const Product& pr = app.products.getAt(p.index);
        w.beginObject(); w.kv("productId", pr.id); w.kv("name", pr.name); w.kv("category", categoryName(app, pr.category)); w.kvNum("views", p.views); w.kvNum("cartAdds", p.cartAdds);
        w.kvNum("purchases", p.purchases); w.kvNum("revenue", p.revenue); w.kvNum("stock", totalStock(pr)); w.kvNum("score", scoreOf(app, p)); w.endObject();
    }
    w.endArray();
}

Status writeAnalytics(AppContext& app, const std::string& report, const Query& q, JsonWriter& w) {
    markAbandonedCarts(app);
    DateRange r;
    Status s = readRange(app, q, false, r);
    if (!s.ok) return s;
    Collected c = collect(app, r);
    int abandoned = abandonedCount(app);
    w.beginObject();
    if (report == "sales") {
        w.key("totals"); w.beginObject(); w.kvNum("sales", c.sales); w.kvNum("orders", c.orders); w.kvNum("avgOrderValue", c.saleOrders ? (c.sales + c.saleOrders / 2) / c.saleOrders : 0); w.kvNum("cancelled", c.cancelled); w.endObject();
        w.key("series"); w.beginArray();
        for (size_t i = 0; i < c.days.size(); i++) { w.beginObject(); w.kv("date", c.days[i].date); w.kvNum("orders", c.days[i].orders); w.kvNum("sales", c.days[i].sales); w.endObject(); }
        w.endArray();
    } else if (report == "products") {
        w.key("mostViewed"); writeBest(app, c, true, w); w.key("mostPurchased"); writeBest(app, c, false, w);
        w.key("rows"); writeProductRows(app, c, orderProducts(app, c, 0, true), 1000, w);
        w.key("lowSales"); writeProductRows(app, c, orderProducts(app, c, 2, false), 5, w);
    } else if (report == "activity") {
        w.key("totals"); w.beginObject(); w.kvNum("views", c.views); w.kvNum("cartAdds", c.cartAdds); w.kvNum("purchases", c.purchases); w.kvNum("abandonedCarts", abandoned); w.endObject();
        w.key("series"); w.beginArray();
        for (size_t i = 0; i < c.days.size(); i++) { w.beginObject(); w.kv("date", c.days[i].date); w.kvNum("views", c.days[i].views); w.kvNum("cartAdds", c.days[i].cartAdds); w.kvNum("purchases", c.days[i].purchases); w.endObject(); }
        w.endArray();
        w.key("abandoned"); writeAbandoned(app, w);
    } else if (report == "conversion") {
        w.key("overall"); w.beginObject(); w.kvNum("views", c.views); w.kvNum("cartAdds", c.cartAdds); w.kvNum("purchases", c.purchases); w.kvNum("abandoned", abandoned);
        writePct(w, "viewToPurchasePct", pct(c.purchases, c.views)); writePct(w, "cartToPurchasePct", pct(c.purchases, c.cartAdds)); writePct(w, "abandonmentPct", pct(abandoned, c.cartAdds)); w.endObject();
        w.key("rows"); w.beginArray();
        for (size_t i = 0; i < c.products.size(); i++) {
            const ProdStat& p = c.products[i];
            w.beginObject(); w.kv("productId", app.products.getAt(i).id); w.kv("name", app.products.getAt(i).name); w.kvNum("views", p.views); w.kvNum("cartAdds", p.cartAdds); w.kvNum("purchases", p.purchases);
            writePct(w, "viewToPurchasePct", pct(p.purchases, p.views)); writePct(w, "cartToPurchasePct", pct(p.purchases, p.cartAdds)); w.endObject();
        }
        w.endArray();
    } else if (report == "categories") {
        int best = -1, bestN = 0;
        for (size_t i = 0; i < c.cats.size(); i++) { int n = c.cats[i].views + c.cats[i].cartAdds + c.cats[i].purchases; if (n > bestN) { bestN = n; best = (int)i; } }
        w.key("trendingCategory"); if (best < 0) w.nullValue(); else w.str(c.cats[best].name);
        w.key("rows"); w.beginArray();
        for (size_t i = 0; i < c.cats.size(); i++) {
            const CatStat& k = c.cats[i];
            w.beginObject(); w.kv("category", k.name); w.kvNum("views", k.views); w.kvNum("cartAdds", k.cartAdds); w.kvNum("purchases", k.purchases); w.kvNum("interactions", k.views + k.cartAdds + k.purchases); w.kvNum("sales", k.sales); w.endObject();
        }
        w.endArray();
    } else if (report == "high-interest-low-sales") {
        w.key("thresholds"); w.beginObject(); w.kvNum("minViews", app.cfg.highViewsMin); w.kvNum("maxConversionPct", app.cfg.lowConversionPct); w.endObject();
        w.key("rows"); writeInterestRows(app, c, 1000, w, true);
    } else return makeError("NOT_FOUND", "Unknown report.");
    w.endObject();
    return okStatus();
}

// ---------------- CSV export ----------------
static std::string cell(const std::string& s) {
    std::string t = csvSafeText(s), out = "\"";
    for (size_t i = 0; i < t.size(); i++) { if (t[i] == '"') out += "\"\""; else if (t[i] != '\n' && t[i] != '\r') out += t[i]; }
    return out + "\"";
}

// Turns the JSON of a report into CSV: the first array of objects ("rows", else "series") becomes the table.
Status exportReportCsv(AppContext& app, const std::string& report, const Query& q, std::string& csv, std::string& filename) {
    std::string name = report == "interest" ? "high-interest-low-sales" : report;
    if (name != "sales" && name != "products" && name != "activity" && name != "conversion" && name != "categories" && name != "high-interest-low-sales")
        return makeError("VALIDATION_ERROR", "Unknown report.", "report");
    JsonWriter w;
    Status s = writeAnalytics(app, name, q, w);
    if (!s.ok) return s;
    JsonValue doc;
    parseJson(w.text(), doc);
    const JsonValue* rows = getArray(doc, "rows");
    if (!rows) rows = getArray(doc, "series");
    if (!rows || rows->items.empty()) csv = "No data\n";
    else {
        const JsonValue& first = rows->items[0];
        for (size_t k = 0; k < first.memberKeys.size(); k++) csv += (k ? "," : "") + cell(first.memberKeys[k]);
        csv += "\n";
        for (size_t i = 0; i < rows->items.size(); i++) {
            for (size_t k = 0; k < first.memberKeys.size(); k++) {
                const JsonValue* v = member(rows->items[i], first.memberKeys[k]);
                std::string t;
                if (v && v->type == JSON_STRING) t = v->stringValue;
                else if (v && v->type == JSON_NUMBER) t = v->isInteger ? std::to_string(v->intValue) : std::to_string(v->numberValue).substr(0, std::to_string(v->numberValue).find('.') + 2);
                csv += (k ? "," : "") + cell(t);
            }
            csv += "\n";
        }
    }
    filename = "velora-" + report + "-" + today(app) + ".csv";
    return okStatus();
}
