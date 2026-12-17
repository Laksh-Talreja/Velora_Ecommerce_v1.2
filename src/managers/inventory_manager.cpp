// inventory_manager.cpp - see inventory_manager.h.
#include "inventory_manager.h"
#include "storage.h"
#include "../dsa/sorting.h"
#include "../infra/utils.h"
#include <cstdio>

static std::string qget(const Query& q, const char* k) { Query::const_iterator it = q.find(k); return it == q.end() ? "" : it->second; }

std::vector<InventoryRow> inventoryRows(const AppContext& app) {
    std::vector<InventoryRow> rows;
    for (int i = 0; i < app.products.count(); i++) {
        const Product& p = app.products.getAt(i);
        if (p.status == "archived") continue;
        for (int k = 0; k < p.variantCount; k++) {
            InventoryRow r;
            r.productId = p.id; r.name = p.name; r.image = p.imageCount ? p.images[0] : ""; r.category = p.category;
            r.variantId = p.variants[k].id; r.variantLabel = p.variants[k].label; r.sku = p.variants[k].sku; r.stock = p.variants[k].stock;
            r.stockStatus = variantStockStatus(p.variants[k], app.cfg.lowStockThreshold);
            rows.push_back(r);
        }
    }
    return rows;
}

void writeInventoryRow(const InventoryRow& r, JsonWriter& w) {
    w.beginObject(); w.kv("productId", r.productId); w.kv("name", r.name); w.kv("image", r.image); w.kv("category", r.category);
    w.kv("variantId", r.variantId); w.kv("variantLabel", r.variantLabel); w.kv("sku", r.sku); w.kvNum("stock", r.stock); w.kv("stockStatus", r.stockStatus);
    w.endObject();
}

void writeStockEntry(const AppContext& app, const StockEntry& e, JsonWriter& w) {
    const Product* p = findProductConst(app, e.productId);
    std::string label = e.variantId;
    if (p) for (int k = 0; k < p->variantCount; k++) if (p->variants[k].id == e.variantId) label = p->variants[k].label;
    w.beginObject(); w.kv("id", e.id); w.kv("at", e.at); w.kv("productId", e.productId); w.kv("productName", p ? p->name : "Deleted product");
    w.kv("variantId", e.variantId); w.kv("variantLabel", label); w.kvNum("change", e.change); w.kv("reason", e.reason); w.kv("note", e.note);
    w.kvNum("newStock", e.newStock); w.kv("by", e.by); w.endObject();
}

void listInventory(AppContext& app, const Query& q, JsonWriter& w) {
    std::vector<InventoryRow> all = inventoryRows(app), rows;
    int units = 0, low = 0, out = 0;
    for (size_t i = 0; i < all.size(); i++) { units += all[i].stock; if (all[i].stockStatus == "low_stock") low++; if (all[i].stockStatus == "out_of_stock") out++; }
    std::string term = toLower(trim(qget(q, "q")));
    std::vector<std::string> wanted = split(qget(q, "stockStatus"), ',');
    std::vector<SortItem> v;
    for (size_t i = 0; i < all.size(); i++) {
        const InventoryRow& r = all[i];
        if (!term.empty() && !contains(toLower(r.name), term) && !contains(toLower(r.sku), term) && !contains(toLower(r.productId), term)) continue;
        if (!qget(q, "category").empty() && r.category != qget(q, "category")) continue;
        bool ok = wanted.empty() || (wanted.size() == 1 && wanted[0].empty());
        for (size_t k = 0; k < wanted.size(); k++) if (wanted[k] == r.stockStatus) ok = true;
        if (!ok) continue;
        SortItem s; s.index = (int)rows.size(); s.number = r.stock;
        rows.push_back(r); v.push_back(s);
    }
    if (wanted.size() > 1) { SortRule rule; rule.byText = false; rule.ascending = true; mergeSortVector(v, rule); }
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)v.size(), 10, 100);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeInventoryRow(rows[v[i].index], w);
    w.endArray(); writePageMeta(w, pg);
    w.key("summary"); w.beginObject(); w.kvNum("totalUnits", units); w.kvNum("lowStock", low); w.kvNum("outOfStock", out); w.endObject();
    w.endObject();
}

void listStockHistory(AppContext& app, const Query& q, JsonWriter& w) {
    std::vector<const StockEntry*> list;
    for (size_t i = app.stockLog.size(); i > 0; i--) {                      // newest first
        const StockEntry& e = app.stockLog[i - 1];
        if (qget(q, "productId").empty() || e.productId == qget(q, "productId")) list.push_back(&e);
    }
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)list.size(), 10, 100);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeStockEntry(app, *list[i], w);
    w.endArray(); writePageMeta(w, pg); w.endObject();
}

void addStockEntry(AppContext& app, const Product& p, const Variant& v, int change, const std::string& reason, const std::string& note, const std::string& by) {
    std::vector<std::string> ids;
    for (size_t i = 0; i < app.stockLog.size(); i++) ids.push_back(app.stockLog[i].id);
    StockEntry e;
    e.id = makeNextId("h", ids, 3); e.at = nowIso(); e.productId = p.id; e.variantId = v.id; e.change = change; e.newStock = v.stock;
    e.reason = reason; e.note = note; e.by = by;
    app.stockLog.push_back(e);
}

Status adjustStock(AppContext& app, const JsonValue& body, const std::string& by, JsonWriter& w) {
    Product* p = findProduct(app, getString(body, "productId"));
    if (!p) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    Variant* v = 0;
    for (int k = 0; k < p->variantCount; k++) if (p->variants[k].id == getString(body, "variantId")) v = &p->variants[k];
    if (!v) return makeError("NOT_FOUND", "Variant not found.");
    long long qty = 0;
    std::string type = getString(body, "type"), reason = trim(stripControl(getString(body, "reason"), false)), note = trim(stripControl(getString(body, "note"), false));
    if (type != "increase" && type != "reduce") return fieldError("type", "Choose increase or reduce.");
    if (!getInt(body, "quantity", qty) || qty < 1 || qty > 100000) return fieldError("quantity", "Enter a whole number above 0.");
    if (reason.empty() || reason.size() > 40) return fieldError("reason", "Choose a reason.");
    if (note.size() > 200) return fieldError("note", "Keep the note under 200 characters.");
    int change = type == "reduce" ? -(int)qty : (int)qty;
    if (v->stock + change < 0) return makeError("INSUFFICIENT_STOCK", "You can't reduce stock below 0.", "quantity");
    v->stock += change;
    addStockEntry(app, *p, *v, change, reason, note, by);
    if (!saveProducts(app) || !saveStockLog(app)) return makeError("SERVER_ERROR", "Something went wrong. Please try again.");
    std::vector<InventoryRow> rows = inventoryRows(app);
    w.beginObject(); w.key("row");
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].variantId == v->id && rows[i].productId == p->id) writeInventoryRow(rows[i], w);
    w.key("history"); writeStockEntry(app, app.stockLog.back(), w);
    w.endObject();
    return okStatus();
}

int repairStockFromLog(AppContext& app) {
    int repaired = 0;
    for (int i = 0; i < app.products.count(); i++) {
        Product& p = app.products.getAt(i);
        for (int k = 0; k < p.variantCount; k++) {
            const StockEntry* last = 0;
            for (size_t e = 0; e < app.stockLog.size(); e++) if (app.stockLog[e].variantId == p.variants[k].id && app.stockLog[e].productId == p.id) last = &app.stockLog[e];
            if (last && last->newStock != p.variants[k].stock) {
                std::printf("WARNING: stock of %s was %d but the log says %d. Repaired from the log.\n", p.variants[k].id.c_str(), p.variants[k].stock, last->newStock);
                p.variants[k].stock = last->newStock;
                repaired++;
            }
        }
    }
    return repaired;
}
