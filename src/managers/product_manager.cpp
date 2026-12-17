// product_manager.cpp - see product_manager.h.
#include "product_manager.h"
#include "storage.h"
#include "../dsa/sorting.h"
#include "../infra/utils.h"
#include <algorithm>
#include <climits>
#include <set>

Status fieldError(const std::string& field, const std::string& message) { return makeError("VALIDATION_ERROR", message, field); }

// ---------------- lookups ----------------
Product* findProduct(AppContext& app, const std::string& id) {
    int i = app.productIndex.find(id);
    return i < 0 ? 0 : &app.products.getAt(i);
}
const Product* findProductConst(const AppContext& app, const std::string& id) {
    int i = app.productIndex.find(id);
    return i < 0 ? 0 : &app.products.getAt(i);
}
const Category* findCategory(const AppContext& app, const std::string& id) {
    for (size_t i = 0; i < app.categories.size(); i++) if (app.categories[i].id == id) return &app.categories[i];
    return 0;
}
std::string categoryName(const AppContext& app, const std::string& id) {
    const Category* c = findCategory(app, id);
    return c ? c->name : id;
}
bool isVisible(const AppContext& app, const Product& p) {
    const Category* c = findCategory(app, p.category);
    return p.status == "active" && c && c->active;
}
int productScore(const AppContext& app, const Product& p) {
    return p.views * app.cfg.weightView + p.cartAdds * app.cfg.weightCartAdd + p.purchases * app.cfg.weightPurchase;
}

// ---------------- index rebuild ----------------
void refreshRatings(AppContext& app) {
    for (int i = 0; i < app.products.count(); i++) {
        Product& p = app.products.getAt(i);
        int sum = 0, n = 0;
        for (size_t r = 0; r < app.reviews.size(); r++)
            if (app.reviews[r].productId == p.id && app.reviews[r].visible) { sum += app.reviews[r].rating; n++; }
        p.ratingCount = n;
        p.ratingAvg = n ? (double)((sum * 10 + n / 2) / n) / 10.0 : 0.0;     // one decimal, rounded
    }
}

// Rebuilds the hash table (id -> index), the price BST and the related-products graph from the array.
void rebuildIndexes(AppContext& app) {
    app.productIndex.clear();
    app.priceTree.clear();
    int n = app.products.count();
    for (int i = 0; i < n; i++) app.productIndex.insert(app.products.getAt(i).id, i);
    for (int i = 0; i < n; i++) {
        const Product& p = app.products.getAt(i);
        if (isVisible(app, p)) app.priceTree.insert(effectivePrice(p), p.id);
    }
    app.relatedGraph.reset(n);
    for (int i = 0; i < n; i++) {
        const Product& p = app.products.getAt(i);
        for (int k = 0; k < p.relatedCount; k++) {
            int j = app.productIndex.find(p.relatedIds[k]);
            if (j >= 0) app.relatedGraph.addEdge(i, j);
        }
    }
    refreshRatings(app);
}

// ---------------- JSON output ----------------
void writeProduct(const AppContext& app, const Product& p, JsonWriter& w) {
    w.beginObject();
    w.kv("id", p.id); w.kv("sku", p.sku); w.kv("name", p.name); w.kv("category", p.category); w.kv("categoryName", categoryName(app, p.category));
    w.kv("shortDescription", p.shortDescription); w.kv("description", p.description);
    w.kv("descriptionFormat", p.descriptionFormat);
    w.key("descriptionItems"); w.beginArray(); for (size_t i = 0; i < p.descriptionItems.size(); i++) w.str(p.descriptionItems[i]); w.endArray();
    w.key("colors"); w.beginArray();
    for (int i = 0; i < p.colorCount; i++) {
        w.beginObject(); w.kv("name", p.colors[i].name); w.kv("hex", p.colors[i].hex);
        w.key("images"); w.beginArray(); for (int k = 0; k < p.colors[i].imageCount; k++) w.str(p.colors[i].images[k]); w.endArray(); w.endObject();
    }
    w.endArray();
    w.kvNum("maxPerOrder", p.maxPerOrder);
    w.kvNum("price", p.price);
    if (p.salePrice > 0) w.kvNum("salePrice", p.salePrice); else w.kvNull("salePrice");
    w.kvNum("discountPercent", discountPercent(p));
    w.key("images"); w.beginArray(); for (int i = 0; i < p.imageCount; i++) w.str(p.images[i]); w.endArray();
    w.key("specs"); w.beginArray();
    for (int i = 0; i < p.specCount; i++) { w.beginObject(); w.kv("label", p.specs[i].label); w.kv("value", p.specs[i].value); w.endObject(); }
    w.endArray();
    w.kv("variantType", p.variantType);
    w.key("variants"); w.beginArray();
    for (int i = 0; i < p.variantCount; i++) { w.beginObject(); w.kv("id", p.variants[i].id); w.kv("label", p.variants[i].label); w.kv("sku", p.variants[i].sku); w.kvNum("stock", p.variants[i].stock); w.kv("color", p.variants[i].color); w.kv("option", p.variants[i].option); w.endObject(); }
    w.endArray();
    w.kvNum("totalStock", totalStock(p)); w.kv("stockStatus", stockStatus(p, app.cfg.lowStockThreshold));
    w.kv("status", p.status); w.kvBool("isNew", p.isNew); w.kvBool("isFeatured", p.isFeatured);
    w.key("ratingAvg"); w.real(p.ratingAvg, 1); w.kvNum("ratingCount", p.ratingCount);
    w.key("relatedIds"); w.beginArray(); for (int i = 0; i < p.relatedCount; i++) w.str(p.relatedIds[i]); w.endArray();
    w.kv("createdAt", p.createdAt);
    w.endObject();
}

void writeCategory(const AppContext& app, const Category& c, JsonWriter& w) {
    int count = 0;
    for (int i = 0; i < app.products.count(); i++) if (app.products.getAt(i).category == c.id) count++;
    w.beginObject(); w.kv("id", c.id); w.kv("name", c.name); w.kv("image", c.image); w.kv("link", c.link); w.kvBool("active", c.active); w.kvNum("order", c.order); w.kvNum("productCount", count); w.endObject();
}

void writeCategoryList(const AppContext& app, bool activeOnly, JsonWriter& w) {
    std::vector<SortItem> v;
    for (size_t i = 0; i < app.categories.size(); i++) {
        if (activeOnly && !app.categories[i].active) continue;
        SortItem s; s.index = (int)i; s.number = app.categories[i].order; v.push_back(s);
    }
    SortRule rule; rule.byText = false; rule.ascending = true;
    insertionSortVector(v, rule);                      // at most 20 categories: insertion sort is enough
    w.beginObject(); w.key("items"); w.beginArray();
    for (size_t i = 0; i < v.size(); i++) writeCategory(app, app.categories[v[i].index], w);
    w.endArray(); w.endObject();
}

void writePageMeta(JsonWriter& w, const PageInfo& pg) {
    w.kvNum("page", pg.page); w.kvNum("pageSize", pg.pageSize); w.kvNum("total", pg.total); w.kvNum("totalPages", pg.totalPages);
}

// ---------------- search ----------------
// Linear search with ranking: 0 id equals, 1 name starts with, 2 name contains, 3 SKU or category contains, -1 no match.
static int searchRank(const AppContext& app, const Product& p, const std::string& term) {
    if (term.empty()) return 0;
    std::string name = toLower(p.name);
    if (toLower(p.id) == term) return 0;
    if (startsWith(name, term)) return 1;
    if (contains(name, term)) return 2;
    if (contains(toLower(p.sku), term) || contains(toLower(categoryName(app, p.category)), term)) return 3;
    return -1;
}

void suggestProducts(AppContext& app, const std::string& raw, JsonWriter& w) {
    std::string term = toLower(trim(raw));
    std::vector<SortItem> v;
    for (int i = 0; i < app.products.count() && !term.empty(); i++) {
        const Product& p = app.products.getAt(i);
        int r = isVisible(app, p) ? searchRank(app, p, term) : -1;
        if (r >= 0) { SortItem s; s.index = i; s.number = r; v.push_back(s); }
    }
    SortRule rule; rule.byText = false; rule.ascending = true;
    mergeSortVector(v, rule);
    w.beginObject(); w.key("items"); w.beginArray();
    for (size_t i = 0; i < v.size() && i < 6; i++) {
        const Product& p = app.products.getAt(v[i].index);
        w.beginObject(); w.kv("id", p.id); w.kv("name", p.name); w.kv("category", p.category); w.kv("categoryName", categoryName(app, p.category));
        w.kvNum("price", p.price);
        if (p.salePrice > 0) w.kvNum("salePrice", p.salePrice); else w.kvNull("salePrice");
        w.kv("image", p.imageCount ? p.images[0] : ""); w.endObject();
    }
    w.endArray(); w.endObject();
}

// ---------------- public listing ----------------
static std::string qget(const Query& q, const char* k) { Query::const_iterator it = q.find(k); return it == q.end() ? "" : it->second; }

static bool hasLabelInStock(const Product& p, const std::set<std::string>& labels) {
    for (int k = 0; k < p.variantCount; k++) if (labels.count(p.variants[k].option.empty() ? p.variants[k].label : p.variants[k].option) && p.variants[k].stock > 0) return true;
    return false;
}

// Keeps only the indexes whose product passes the "extra" filters (size, inStock, sale).
static void filterExtras(AppContext& app, const Query& q, std::vector<int>& idx) {
    std::set<std::string> sizes;
    std::vector<std::string> parts = split(qget(q, "size"), ',');
    for (size_t i = 0; i < parts.size(); i++) if (!parts[i].empty()) sizes.insert(parts[i]);
    std::vector<int> keep;
    for (size_t i = 0; i < idx.size(); i++) {
        const Product& p = app.products.getAt(idx[i]);
        if (!sizes.empty() && !hasLabelInStock(p, sizes)) continue;
        if (qget(q, "inStock") == "1" && totalStock(p) == 0) continue;
        if (qget(q, "sale") == "1" && p.salePrice <= 0) continue;
        keep.push_back(idx[i]);
    }
    idx = keep;
}

// Price filter through the BST range search (only visible products are in the tree).
static void filterPrice(AppContext& app, const Query& q, std::vector<int>& idx) {
    long long mn = 0, mx = INT_MAX;
    bool any = false;
    if (parseIntSafe(qget(q, "minPrice"), mn)) any = true; else mn = 0;
    if (parseIntSafe(qget(q, "maxPrice"), mx)) any = true; else mx = INT_MAX;
    if (!any) return;
    std::vector<BstEntry> hits;
    app.priceTree.rangeSearch((int)mn, (int)mx, hits);
    std::set<std::string> ids;
    for (size_t i = 0; i < hits.size(); i++) ids.insert(hits[i].productId);
    std::vector<int> keep;
    for (size_t i = 0; i < idx.size(); i++) if (ids.count(app.products.getAt(idx[i]).id)) keep.push_back(idx[i]);
    idx = keep;
}

// Orders indexes by the BST (in-order = cheapest first).
static void orderByTree(AppContext& app, bool ascending, std::vector<int>& idx) {
    std::set<int> wanted(idx.begin(), idx.end());
    std::vector<BstEntry> all;
    if (ascending) app.priceTree.inorder(all); else app.priceTree.reverseInorder(all);
    idx.clear();
    for (size_t i = 0; i < all.size(); i++) {
        int j = app.productIndex.find(all[i].productId);
        if (j >= 0 && wanted.count(j)) idx.push_back(j);
    }
}

static void sortIndexes(AppContext& app, const std::string& sort, bool hasQuery, const std::vector<int>& ranks, std::vector<int>& idx) {
    if (sort == "price_asc" || sort == "price_desc") { orderByTree(app, sort == "price_asc", idx); return; }
    std::vector<SortItem> v;
    SortRule rule; rule.byText = false; rule.ascending = false;
    for (size_t i = 0; i < idx.size(); i++) {
        const Product& p = app.products.getAt(idx[i]);
        SortItem s; s.index = idx[i]; s.number = 0;
        if (sort == "popularity") s.number = productScore(app, p);
        else if (sort == "newest") { s.text = p.createdAt; rule.byText = true; }
        else if (sort == "name_asc") { s.text = toLower(p.name); rule.byText = true; rule.ascending = true; }
        else if (hasQuery && sort.empty()) { s.number = ranks[i]; rule.ascending = true; }
        else s.number = p.isFeatured ? 1 : 0;
        v.push_back(s);
    }
    mergeSortVector(v, rule);                                    // Merge Sort for the catalog
    for (size_t i = 0; i < v.size(); i++) idx[i] = v[i].index;
}

void listProductsPublic(AppContext& app, const Query& q, JsonWriter& w) {
    std::string term = toLower(trim(qget(q, "q")));
    std::vector<int> idx, ranks;
    for (int i = 0; i < app.products.count(); i++) {
        const Product& p = app.products.getAt(i);
        if (!isVisible(app, p)) continue;
        if (!qget(q, "category").empty() && p.category != qget(q, "category")) continue;
        if (qget(q, "isNew") == "1" && !p.isNew) continue;
        if (qget(q, "isFeatured") == "1" && !p.isFeatured) continue;
        int r = searchRank(app, p, term);
        if (r < 0) continue;
        idx.push_back(i); ranks.push_back(r);
    }
    int lo = INT_MAX, hi = 0;
    std::vector<std::string> labels;
    for (size_t i = 0; i < idx.size(); i++) {
        const Product& p = app.products.getAt(idx[i]);
        lo = std::min(lo, effectivePrice(p)); hi = std::max(hi, effectivePrice(p));
        for (int k = 0; k < p.variantCount; k++) { const std::string& lb = p.variants[k].option.empty() ? p.variants[k].label : p.variants[k].option; if (!p.variants[k].option.empty() || p.variants[k].color.empty()) if (std::find(labels.begin(), labels.end(), lb) == labels.end()) labels.push_back(lb); }
    }
    if (idx.empty()) lo = 0;
    filterPrice(app, q, idx);
    filterExtras(app, q, idx);
    ranks.assign(idx.size(), 0);
    for (size_t i = 0; i < idx.size(); i++) ranks[i] = std::max(0, searchRank(app, app.products.getAt(idx[i]), term));
    sortIndexes(app, qget(q, "sort"), !term.empty(), ranks, idx);
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)idx.size(), 12, 50);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeProduct(app, app.products.getAt(idx[i]), w);
    w.endArray(); writePageMeta(w, pg);
    w.key("priceRange"); w.beginObject(); w.kvNum("min", lo); w.kvNum("max", hi); w.endObject();
    w.key("variantLabels"); w.beginArray(); for (size_t i = 0; i < labels.size(); i++) w.str(labels[i]); w.endArray();
    w.endObject();
}

// ---------------- admin listing ----------------
void listProductsAdmin(AppContext& app, const Query& q, JsonWriter& w) {
    std::string term = toLower(trim(qget(q, "q")));
    std::vector<SortItem> v;
    std::string sort = qget(q, "sort").empty() ? "newest" : qget(q, "sort");
    bool desc = sort.size() > 5 && sort.compare(sort.size() - 5, 5, "_desc") == 0;
    std::string key = sort;
    if (desc) key = sort.substr(0, sort.size() - 5); else if (sort.size() > 4 && sort.compare(sort.size() - 4, 4, "_asc") == 0) key = sort.substr(0, sort.size() - 4);
    SortRule rule; rule.byText = (key == "name" || key == "newest"); rule.ascending = (key == "newest") ? desc : !desc;
    for (int i = 0; i < app.products.count(); i++) {
        const Product& p = app.products.getAt(i);
        if (!term.empty() && !contains(toLower(p.name), term) && !contains(toLower(p.sku), term) && !contains(toLower(p.id), term)) continue;
        if (!qget(q, "category").empty() && p.category != qget(q, "category")) continue;
        if (!qget(q, "status").empty() && p.status != qget(q, "status")) continue;
        if (!qget(q, "stockStatus").empty() && stockStatus(p, app.cfg.lowStockThreshold) != qget(q, "stockStatus")) continue;
        SortItem s; s.index = i;
        s.number = key == "price" ? effectivePrice(p) : key == "stock" ? totalStock(p) : 0;
        s.text = key == "name" ? toLower(p.name) : p.createdAt;
        v.push_back(s);
    }
    mergeSortVector(v, rule);
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)v.size(), 10, 100);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeProduct(app, app.products.getAt(v[i].index), w);
    w.endArray(); writePageMeta(w, pg); w.endObject();
}

// ---------------- admin product editing ----------------
static bool safeAlnumDash(const std::string& s) {
    if (s.empty()) return false;
    for (size_t i = 0; i < s.size(); i++) if (!isalnum((unsigned char)s[i]) && s[i] != '-') return false;
    return true;
}

static bool safeImagePath(const std::string& s) {
    if (s.empty() || s.size() > 200 || s[0] == '/' || contains(s, "..") || contains(s, "\\") || contains(s, ":") || contains(s, "//")) return false;
    for (size_t i = 0; i < s.size(); i++) if ((unsigned char)s[i] < 32) return false;
    return true;
}

static bool imageExtOk(const std::string& s) {
    std::string l = toLower(s);
    const char* ex[] = { ".jpg", ".jpeg", ".png", ".webp", ".svg" };
    for (int i = 0; i < 5; i++) { std::string e = ex[i]; if (l.size() > e.size() && l.compare(l.size() - e.size(), e.size(), e) == 0) return true; }
    return false;
}

// True when a SKU (compared in lower case) is used by another product or any variant.
static bool skuTaken(AppContext& app, const std::string& sku, const std::string& exceptProduct) {
    std::string low = toLower(sku);
    for (int i = 0; i < app.products.count(); i++) {
        const Product& p = app.products.getAt(i);
        if (p.id == exceptProduct) continue;
        if (toLower(p.sku) == low) return true;
        for (int k = 0; k < p.variantCount; k++) if (toLower(p.variants[k].sku) == low) return true;
    }
    return false;
}

// Checks the simple fields of a product body and copies them into 'p'.
static Status readBasics(AppContext& app, const JsonValue& b, Product& p) {
    if (b.type != JSON_OBJECT) return fieldError("", "Send a JSON object.");
    std::string name = trim(stripControl(getString(b, "name"), false)), sku = trim(getString(b, "sku"));
    if (name.size() < 3 || name.size() > 80) return fieldError("name", "Name must be 3 to 80 characters.");
    if (!safeAlnumDash(sku) || sku.size() > 40) return fieldError("sku", "Use letters, numbers and dashes only.");
    if (skuTaken(app, sku, p.id)) return makeError("DUPLICATE_SKU", "This SKU is already used.", "sku");
    std::string cat = getString(b, "category");
    if (!findCategory(app, cat)) return fieldError("category", "Choose a category.");
    std::string fmt = getString(b, "descriptionFormat", "paragraph");
    if (fmt != "paragraph" && fmt != "bullets") return fieldError("descriptionFormat", "Choose paragraph or bullet points.");
    std::string shortD = trim(stripControl(getString(b, "shortDescription"), false));
    std::string desc;
    std::vector<std::string> items;
    if (fmt == "bullets") {
        const JsonValue* di = getArray(b, "descriptionItems");
        if (di) for (size_t i = 0; i < di->items.size(); i++) {
            std::string it = trim(stripControl(di->items[i].type == JSON_STRING ? di->items[i].stringValue : "", false));
            if (it.empty()) continue;
            if (it.size() < 2 || it.size() > 200) return fieldError("descriptionItems[" + std::to_string(i) + "]", "Each bullet point must be 2 to 200 characters.");
            items.push_back(it);
        }
        if (items.empty()) return fieldError("descriptionItems", "Add at least one bullet point.");
        if (items.size() > 20) return fieldError("descriptionItems", "Use at most 20 bullet points.");
        for (size_t i = 0; i < items.size(); i++) desc += (i ? "\n" : "") + items[i];
    } else {
        desc = trim(stripControl(getString(b, "description"), true));
        if (desc.size() < 20 || desc.size() > 2000) return fieldError("description", "Description must be 20 to 2000 characters.");
    }
    if (shortD.size() > 160) return fieldError("shortDescription", "Keep the short description under 160 characters.");
    long long price = 0, sale = 0;
    if (!getInt(b, "price", price) || price < 1 || price > 100000000) return fieldError("price", "Price must be a whole number above 0.");
    if (!isNullOrMissing(b, "salePrice") && (!getInt(b, "salePrice", sale) || sale < 0 || sale >= price)) return fieldError("salePrice", "Sale price must be lower than the price.");
    std::string status = getString(b, "status", "draft"), vt = getString(b, "variantType", "size");
    if (status != "draft" && status != "active" && status != "archived") return fieldError("status", "Choose draft, active or archived.");
    if (vt != "size" && vt != "volume" && vt != "option" && vt != "color") return fieldError("variantType", "Choose size, volume, colour or option.");
    p.name = name; p.sku = sku; p.category = cat; p.description = desc; p.shortDescription = shortD; p.descriptionFormat = fmt; p.descriptionItems = items;
    p.price = (int)price; p.salePrice = (int)sale; p.status = status; p.variantType = vt;
    long long mpo = 0;
    if (!isNullOrMissing(b, "maxPerOrder") && (!getInt(b, "maxPerOrder", mpo) || mpo < 0 || mpo > 100000)) return fieldError("maxPerOrder", "Purchase limit must be 0 (no limit) or a whole number.");
    p.maxPerOrder = (int)mpo;
    p.isNew = getBool(b, "isNew", false); p.isFeatured = getBool(b, "isFeatured", false);
    return okStatus();
}

static Status readImagesAndSpecs(const JsonValue& b, Product& p) {
    const JsonValue* imgs = getArray(b, "images");
    if (!imgs || imgs->items.empty()) return fieldError("images[0]", "Enter the main image path.");
    if ((int)imgs->items.size() > MAX_IMAGES) return fieldError("images", "Use at most 8 images.");
    p.imageCount = 0;
    for (size_t i = 0; i < imgs->items.size(); i++) {
        std::string path = trim(imgs->items[i].type == JSON_STRING ? imgs->items[i].stringValue : "");
        if (!safeImagePath(path) || !imageExtOk(path)) return fieldError("images[" + std::to_string(i) + "]", "Upload a JPG, PNG or WebP image.");
        p.images[p.imageCount++] = path;
    }
    p.colorCount = 0;
    const JsonValue* cols = getArray(b, "colors");
    if (cols && (int)cols->items.size() > MAX_COLORS) return fieldError("colors", "Use at most 8 colours.");
    for (size_t i = 0; cols && i < cols->items.size(); i++) {
        std::string at = "colors[" + std::to_string(i) + "]";
        ColorOption& c = p.colors[p.colorCount];
        c.name = trim(stripControl(getString(cols->items[i], "name"), false)); c.hex = trim(getString(cols->items[i], "hex")); c.imageCount = 0;
        if (c.name.empty() || c.name.size() > 20) return fieldError(at + ".name", "Each colour needs a name (up to 20 characters).");
        for (int k = 0; k < p.colorCount; k++) if (toLower(p.colors[k].name) == toLower(c.name)) return fieldError(at + ".name", "Colour names must be different.");
        if (!c.hex.empty()) {
            bool ok = c.hex.size() == 7 && c.hex[0] == '#';
            for (size_t k = 1; ok && k < 7; k++) ok = isxdigit((unsigned char)c.hex[k]) != 0;
            if (!ok) return fieldError(at + ".hex", "Colour code must look like #C9A24D.");
        }
        const JsonValue* ci = getArray(cols->items[i], "images");
        if (ci && (int)ci->items.size() > MAX_COLOR_IMAGES) return fieldError(at + ".images", "Use at most 5 images per colour.");
        for (size_t k = 0; ci && k < ci->items.size(); k++) {
            std::string path = trim(ci->items[k].type == JSON_STRING ? ci->items[k].stringValue : "");
            if (!safeImagePath(path) || !imageExtOk(path)) return fieldError(at + ".images[" + std::to_string(k) + "]", "Upload a JPG, PNG or WebP image.");
            c.images[c.imageCount++] = path;
        }
        p.colorCount++;
    }
    p.specCount = 0;
    const JsonValue* specs = getArray(b, "specs");
    for (size_t i = 0; specs && i < specs->items.size(); i++) {
        std::string l = trim(stripControl(getString(specs->items[i], "label"), false)), v = trim(stripControl(getString(specs->items[i], "value"), false));
        if (l.empty() && v.empty()) continue;
        if (l.empty() || v.empty() || l.size() > 40 || v.size() > 100 || p.specCount >= MAX_SPECS) return fieldError("specs[" + std::to_string(i) + "]", "Each spec needs a label and a value (at most 10 specs).");
        p.specs[p.specCount].label = l; p.specs[p.specCount].value = v; p.specCount++;
    }
    return okStatus();
}


// Keeps each variant's id STABLE when a product is edited. Orders, carts, the inventory log and stock all point to the id, so
// regenerating it from the label (the old behaviour) orphaned them: confirming an old order then found no variant ("0 left").
static void assignVariantIds(Product& p, const Product* old) {
    int n = p.variantCount, m = old ? old->variantCount : 0;
    std::vector<int> from(n, -1); std::vector<bool> used(m, false);
    auto same = [](const std::string& a, const std::string& b) { return toLower(a) == toLower(b); };
    auto key = [](const Variant& v) -> const std::string& { return v.option.empty() ? v.label : v.option; };
    auto take = [&](int i, int j) { from[i] = j; used[j] = true; };
    for (int i = 0; i < n; i++) for (int j = 0; j < m && from[i] < 0; j++)                       // 1. the client sent a known id
        if (!used[j] && !p.variants[i].id.empty() && old->variants[j].id == p.variants[i].id) take(i, j);
    for (int i = 0; i < n; i++) for (int j = 0; j < m && from[i] < 0; j++)                       // 2. same colour / option label
        if (!used[j] && same(old->variants[j].label, p.variants[i].label)) take(i, j);
    for (int i = 0; i < n; i++) for (int j = 0; j < m && from[i] < 0; j++)                       // 3. same SKU
        if (!used[j] && !p.variants[i].sku.empty() && same(old->variants[j].sku, p.variants[i].sku)) take(i, j);
    for (int i = 0; i < n; i++) for (int j = 0; j < m && from[i] < 0; j++) {                     // 4. same option, colours added / removed
        const Variant& a = p.variants[i]; const Variant& b = old->variants[j];
        if (!used[j] && same(key(a), key(b)) && (a.color.empty() || b.color.empty() || same(a.color, b.color))) take(i, j);
    }
    auto has = [](const std::string& hay, const std::string& needle) { return !needle.empty() && toLower(hay).find(toLower(needle)) != std::string::npos; };
    for (int i = 0; i < n; i++) {                                                                // 5. "Black dial" became the colour "Black" (or the reverse)
        if (from[i] >= 0) continue;
        int hit = -1, cnt = 0;
        for (int j = 0; j < m; j++) {
            if (used[j]) continue;
            const Variant& a = p.variants[i]; const Variant& b = old->variants[j];
            bool rel = (!a.color.empty() && b.color.empty() && has(b.label, a.color)) || (!b.color.empty() && a.color.empty() && has(a.label, b.color));
            if (rel) { hit = j; cnt++; }
        }
        if (cnt == 1) take(i, hit);
    }
    int freeNew = 0, freeOld = 0, ni = -1, oj = -1;                                              // 6. one variant renamed
    for (int i = 0; i < n; i++) if (from[i] < 0) { freeNew++; ni = i; }
    for (int j = 0; j < m; j++) if (!used[j]) { freeOld++; oj = j; }
    if (freeNew == 1 && freeOld == 1) take(ni, oj);
    std::set<std::string> taken;
    for (int i = 0; i < n; i++) if (from[i] >= 0) taken.insert(old->variants[from[i]].id);
    for (int i = 0; i < n; i++) {
        if (from[i] >= 0) { p.variants[i].id = old->variants[from[i]].id; continue; }
        std::string id = makeVariantId(p.id, p.variants[i].label);
        for (int t = 2; taken.count(id); t++) id = makeVariantId(p.id, p.variants[i].label) + "_" + std::to_string(t);
        taken.insert(id); p.variants[i].id = id;
    }
}

// Builds the variant list; remembers old stock so changes can be written to the inventory log.
static Status readVariants(AppContext& app, const JsonValue& b, Product& p, const Product* old) {
    const JsonValue* vs = getArray(b, "variants");
    if (!vs || vs->items.empty()) return fieldError("variants[0].option", "Add at least one variant.");
    if ((int)vs->items.size() > MAX_VARIANTS) return fieldError("variants", "Use at most 60 variants.");
    p.variantCount = 0;
    std::set<std::string> labels;
    for (size_t i = 0; i < vs->items.size(); i++) {
        std::string at = "variants[" + std::to_string(i) + "]";
        std::string color = trim(stripControl(getString(vs->items[i], "color"), false));
        std::string option = trim(stripControl(getString(vs->items[i], "option"), false));
        std::string legacy = trim(stripControl(getString(vs->items[i], "label"), false));
        if (option.empty() && color.empty()) option = legacy;
        if (p.colorCount > 0) {
            bool known = false;
            for (int k = 0; k < p.colorCount; k++) if (p.colors[k].name == color) known = true;
            if (!known) return fieldError(at + ".color", "Choose one of the colours added above.");
        } else if (!color.empty()) return fieldError(at + ".color", "Add this colour to the product colours first.");
        if (option.size() > 20) return fieldError(at + ".option", "Keep the option under 20 characters.");
        std::string label = color.empty() ? option : option.empty() ? color : color + " / " + option;
        if (label.empty()) return fieldError(at + ".option", "Each variant needs an option or a colour.");
        if (labels.count(toLower(label))) return fieldError(at + ".option", "This colour and option combination is repeated.");
        long long stock = 0;
        if (!getInt(vs->items[i], "stock", stock) || stock < 0 || stock > 100000) return fieldError(at + ".stock", "Stock must be 0 or more.");
        std::string vsku = trim(getString(vs->items[i], "sku"));
        if (vsku.empty()) { vsku = p.sku + "-"; for (size_t k = 0; k < label.size(); k++) vsku += isalnum((unsigned char)label[k]) ? label[k] : '-'; }
        if (!safeAlnumDash(vsku) || vsku.size() > 80) return fieldError(at + ".sku", "Use letters, numbers and dashes only.");
        std::string lowSku = toLower(vsku);
        if (lowSku == toLower(p.sku) || skuTaken(app, vsku, p.id)) return makeError("DUPLICATE_SKU", "This SKU is already used.", at + ".sku");
        for (int k = 0; k < p.variantCount; k++) if (toLower(p.variants[k].sku) == lowSku) return makeError("DUPLICATE_SKU", "This SKU is already used.", at + ".sku");
        labels.insert(toLower(label));
        Variant& v = p.variants[p.variantCount++];
        v.id = getString(vs->items[i], "id"); v.label = label; v.sku = vsku; v.stock = (int)stock; v.color = color; v.option = option;   // id: explicit one from the client, settled below
    }
    assignVariantIds(p, old);
    return okStatus();
}

static Status readRelated(AppContext& app, const JsonValue& b, Product& p) {
    p.relatedCount = 0;
    const JsonValue* rel = getArray(b, "relatedIds");
    if (!rel) return okStatus();
    if ((int)rel->items.size() > MAX_RELATED) return fieldError("relatedIds", "Choose up to 6 related products.");
    for (size_t i = 0; i < rel->items.size(); i++) {
        std::string id = rel->items[i].type == JSON_STRING ? rel->items[i].stringValue : "";
        bool dup = false;
        for (int k = 0; k < p.relatedCount; k++) if (p.relatedIds[k] == id) dup = true;
        if (id == p.id || dup || !findProduct(app, id)) return fieldError("relatedIds", "Related products must exist and be different from this one.");
        p.relatedIds[p.relatedCount++] = id;
    }
    return okStatus();
}

// Keeps related links two-way: every product listed here also lists this one, and nobody else does.
static void syncRelated(AppContext& app, const Product& p) {
    for (int i = 0; i < app.products.count(); i++) {
        Product& o = app.products.getAt(i);
        if (o.id == p.id) continue;
        bool linked = false;
        for (int k = 0; k < p.relatedCount; k++) if (p.relatedIds[k] == o.id) linked = true;
        int pos = -1;
        for (int k = 0; k < o.relatedCount; k++) if (o.relatedIds[k] == p.id) pos = k;
        if (!linked && pos >= 0) { for (int k = pos; k + 1 < o.relatedCount; k++) o.relatedIds[k] = o.relatedIds[k + 1]; o.relatedCount--; }
        if (linked && pos < 0 && o.relatedCount < MAX_RELATED) o.relatedIds[o.relatedCount++] = p.id;
    }
}

static void logStock(AppContext& app, const Product& p, const Variant& v, int change, const std::string& reason, const std::string& note, const std::string& by) {
    std::vector<std::string> ids;
    for (size_t i = 0; i < app.stockLog.size(); i++) ids.push_back(app.stockLog[i].id);
    StockEntry e;
    e.id = makeNextId("h", ids, 3); e.at = nowIso(); e.productId = p.id; e.variantId = v.id; e.change = change; e.newStock = v.stock;
    e.reason = reason; e.note = note; e.by = by;
    app.stockLog.push_back(e);
}

Status saveProduct(AppContext& app, const JsonValue& body, const std::string& editId, std::string& outId) {
    Product* existing = editId.empty() ? 0 : findProduct(app, editId);
    if (!editId.empty() && !existing) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    Product p;
    if (existing) p = *existing; else initProduct(p);
    if (!existing) {
        std::vector<std::string> ids;
        for (int i = 0; i < app.products.count(); i++) ids.push_back(app.products.getAt(i).id);
        p.id = makeNextId("p", ids, 3);
        p.createdAt = nowIso();
    }
    Status s = readBasics(app, body, p);
    if (s.ok) s = readImagesAndSpecs(body, p);
    if (s.ok) s = readVariants(app, body, p, existing);
    if (s.ok) s = readRelated(app, body, p);
    if (!s.ok) return s;
    Product old; initProduct(old); if (existing) old = *existing;
    if (existing) *existing = p; else app.products.add(p);
    Product* saved = findProduct(app, p.id);
    if (!saved) { rebuildIndexes(app); saved = findProduct(app, p.id); }
    for (int k = 0; k < p.variantCount; k++) {                         // log stock edits made in the product form
        int before = 0; bool found = false;
        for (int j = 0; j < old.variantCount; j++) if (old.variants[j].id == p.variants[k].id) { before = old.variants[j].stock; found = true; }
        if (!found ? p.variants[k].stock != 0 : before != p.variants[k].stock) logStock(app, p, p.variants[k], p.variants[k].stock - before, found ? "Manual edit" : "Initial stock", "", "Store Owner");
    }
    syncRelated(app, p);
    rebuildIndexes(app);
    outId = p.id;
    if (!saveProducts(app) || !saveStockLog(app)) return makeError("SERVER_ERROR", "Something went wrong. Please try again.");
    return okStatus();
}

Status deleteProduct(AppContext& app, const std::string& id) {
    int idx = app.productIndex.find(id);
    if (idx < 0) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    for (size_t i = 0; i < app.orders.size(); i++)
        for (size_t k = 0; k < app.orders[i].items.size(); k++)
            if (app.orders[i].items[k].productId == id) return makeError("PRODUCT_IN_ORDERS", "This product is in existing orders. Archive it instead.");
    app.products.removeAt(idx);
    for (int i = 0; i < app.products.count(); i++) {
        Product& o = app.products.getAt(i);
        for (int k = 0; k < o.relatedCount; k++) if (o.relatedIds[k] == id) { for (int j = k; j + 1 < o.relatedCount; j++) o.relatedIds[j] = o.relatedIds[j + 1]; o.relatedCount--; break; }
    }
    for (std::map<std::string, std::vector<std::string> >::iterator it = app.wishlists.begin(); it != app.wishlists.end(); ++it)
        it->second.erase(std::remove(it->second.begin(), it->second.end(), id), it->second.end());
    for (size_t i = 0; i < app.reviews.size();) { if (app.reviews[i].productId == id) app.reviews.erase(app.reviews.begin() + i); else i++; }
    for (std::map<std::string, OwnerState>::iterator it = app.owners.begin(); it != app.owners.end(); ++it) {
        std::vector<CartLine> lines = it->second.cart.toVector();
        for (size_t k = 0; k < lines.size(); k++) if (lines[k].productId == id) it->second.cart.removeNode(lines[k].productId, lines[k].variantId);
        it->second.compare.erase(std::remove(it->second.compare.begin(), it->second.compare.end(), id), it->second.compare.end());
        it->second.recent.erase(std::remove(it->second.recent.begin(), it->second.recent.end(), id), it->second.recent.end());
    }
    rebuildIndexes(app);
    bool ok = saveProducts(app) && saveReviews(app) && saveWishlists(app) && saveCarts(app);
    return ok ? okStatus() : makeError("SERVER_ERROR", "Something went wrong. Please try again.");
}

Status bulkProducts(AppContext& app, const JsonValue& body, int& updated) {
    const JsonValue* ids = getArray(body, "ids");
    std::string action = getString(body, "action"), value = getString(body, "value");
    if (!ids || ids->items.empty() || ids->items.size() > 200) return fieldError("ids", "Choose at least one product.");
    if (action == "set_status") { if (value != "draft" && value != "active" && value != "archived") return fieldError("value", "Choose draft, active or archived."); }
    else if (action == "set_category") { if (!findCategory(app, value)) return fieldError("value", "Choose a category."); }
    else return fieldError("action", "Unknown action.");
    updated = 0;
    for (size_t i = 0; i < ids->items.size(); i++) {
        Product* p = findProduct(app, ids->items[i].type == JSON_STRING ? ids->items[i].stringValue : "");
        if (!p) continue;
        if (action == "set_status") p->status = value; else p->category = value;
        updated++;
    }
    rebuildIndexes(app);
    return saveProducts(app) ? okStatus() : makeError("SERVER_ERROR", "Something went wrong. Please try again.");
}

// ---------------- categories ----------------
static std::string slugOf(const std::string& name) {
    std::string out;
    for (size_t i = 0; i < name.size(); i++) {
        char c = (char)tolower((unsigned char)name[i]);
        if (isalnum((unsigned char)c)) out += c; else if (!out.empty() && out[out.size() - 1] != '-') out += '-';
    }
    while (!out.empty() && out[out.size() - 1] == '-') out.erase(out.size() - 1);
    return out;
}

Status saveCategory(AppContext& app, const JsonValue& body, const std::string& editId, std::string& outId) {
    Category* existing = 0;
    for (size_t i = 0; i < app.categories.size(); i++) if (app.categories[i].id == editId) existing = &app.categories[i];
    if (!editId.empty() && !existing) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    std::string name = trim(stripControl(isStringMember(body, "name") || !existing ? getString(body, "name") : existing->name, false));
    if (name.size() < 2 || name.size() > 30) return fieldError("name", "Name must be 2 to 30 characters.");
    std::string slug = existing ? existing->id : slugOf(name);
    if (slug.empty()) return fieldError("name", "Use letters or numbers in the name.");
    for (size_t i = 0; i < app.categories.size(); i++)
        if (&app.categories[i] != existing && (app.categories[i].id == slug || toLower(app.categories[i].name) == toLower(name))) return makeError("DUPLICATE_CODE", "This category already exists.", "name");
    if (!existing && (int)app.categories.size() >= MAX_CATEGORIES) return fieldError("name", "You can have at most 20 categories.");
    std::string image = isStringMember(body, "image") ? trim(getString(body, "image")) : (existing ? existing->image : "");
    if (!image.empty() && !safeImagePath(image)) return fieldError("image", "Enter a relative image path.");
    std::string link = isStringMember(body, "link") ? trim(stripControl(getString(body, "link"), false)) : (existing ? existing->link : "");
    {   std::string l = toLower(link);                     // optional custom destination; empty = the category's own catalogue page
        if (link.size() > 200 || startsWith(l, "javascript:") || startsWith(l, "data:") || startsWith(l, "vbscript:") || contains(l, "<") || (!link.empty() && link[0] == '/' && startsWith(link, "//")))
            return fieldError("link", "Enter a page like catalog.html?category=watches, or a full https:// address.");
    }
    Category c;
    if (existing) c = *existing; else { c.id = slug; c.active = true; c.order = (int)app.categories.size() + 1; }
    c.name = name; c.image = image; c.link = link;
    c.active = getBool(body, "active", c.active);
    c.order = (int)getIntOr(body, "order", c.order);
    if (existing) *existing = c; else app.categories.push_back(c);
    outId = c.id;
    rebuildIndexes(app);
    return saveCategories(app) ? okStatus() : makeError("SERVER_ERROR", "Something went wrong. Please try again.");
}
