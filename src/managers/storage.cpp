// storage.cpp - reading and writing the data files (see section "Storage" of the specification).
#include "storage.h"
#include "../infra/file_store.h"
#include "../infra/json.h"
#include "../infra/utils.h"
#include "product_manager.h"
#include <algorithm>
#include <cstdio>

typedef std::vector<std::string> Cols;

static Cols cols(const char* list) { return split(list, ','); }
static std::string P(AppContext& a, const char* file) { return a.dataDir + "/" + file; }
static std::string num(long long n) { return std::to_string(n); }
static std::string flag(bool b) { return b ? "1" : "0"; }
static std::string safe(const std::string& s) { return csvSafeText(s); }

// Removes the guard apostrophe written by csvSafeText.
static std::string unsafe(const std::string& s) {
    if (s.size() >= 2 && s[0] == '\'' && (s[1] == '=' || s[1] == '+' || s[1] == '-' || s[1] == '@' || s[1] == '\t' || s[1] == '\r')) return s.substr(1);
    return s;
}

// A loaded CSV file: columns are read by name so extra or reordered columns do not matter.
struct Table {
    Cols header; std::vector<CsvRow> rows; bool found;
    explicit Table(const std::string& path) { found = readCsv(path, rows, &header); }
    std::string get(size_t r, const char* name) const {
        for (size_t i = 0; i < header.size(); i++) if (header[i] == name) return rows[r][i];
        return "";
    }
    int geti(size_t r, const char* name) const { long long v = 0; parseIntSafe(get(r, name), v); return (int)v; }
    bool getb(size_t r, const char* name) const { return get(r, name) == "1"; }
};

static const Cols& hProducts() { static Cols h = cols("id,sku,name,category,shortDescription,description,price,salePrice,images,specs,variantType,status,isNew,isFeatured,relatedIds,createdAt,descriptionFormat,descriptionItems,colors,maxPerOrder"); return h; }
static const Cols& hVariants() { static Cols h = cols("productId,id,label,sku,stock,color,option"); return h; }
static const Cols& hCategories() { static Cols h = cols("id,name,image,active,order,link"); return h; }
static const Cols& hCustomers() { static Cols h = cols("id,name,email,phone,passwordHash,createdAt,passwordChangedAt,emailVerified"); return h; }
static const Cols& hAdmins() { static Cols h = cols("id,username,displayName,email,role,passwordHash,createdAt,passwordChangedAt,emailVerified"); return h; }
static const Cols& hOrders() { static Cols h = cols("id,createdAt,status,customerId,customerName,phone,email,addressLine,city,postalCode,note,subtotal,discountAmount,shipping,total,discountCode,paymentMethod,paymentProvider,paymentStatus,cancelReason,stockDeducted"); return h; }
static const Cols& hItems() { static Cols h = cols("orderId,productId,variantId,name,variantLabel,image,unitPrice,quantity"); return h; }
static const Cols& hHistory() { static Cols h = cols("orderId,status,at,note"); return h; }
static const Cols& hCarts() { static Cols h = cols("ownerId,productId,variantId,quantity,addedAt,discountCode,lastActivity"); return h; }
static const Cols& hWish() { static Cols h = cols("customerId,productId"); return h; }
static const Cols& hReviews() { static Cols h = cols("id,productId,customerId,name,rating,comment,verified,visible,createdAt"); return h; }
static const Cols& hMessages() { static Cols h = cols("id,name,email,subject,message,createdAt,read"); return h; }
static const Cols& hDiscounts() { static Cols h = cols("id,name,code,type,value,minOrder,usageLimit,usedCount,appliesAll,categories,startDate,endDate,active"); return h; }
static const Cols& hStock() { static Cols h = cols("id,at,productId,variantId,change,newStock,reason,note,by"); return h; }
static const Cols& hPayments() { static Cols h = cols("txnRef,orderId,provider,amount,status,providerRef,responseCode,mode,redirectToken,redirectUsed,tokenExpires,createdAt,updatedAt,attempt,note"); return h; }
static const Cols& hNews() { static Cols h = cols("email,at"); return h; }
static const Cols& hPages() { static Cols h = cols("slug,title,sections"); return h; }
const Cols& eventHeader() { static Cols h = cols("at,ownerKey,type,productId,category,extra"); return h; }
const Cols& auditHeader() { static Cols h = cols("id,at,actor,type,target,summary,ip,result"); return h; }

void ensureDataFiles(AppContext& a) {
    ensureCsv(P(a, "products.csv"), hProducts()); ensureCsv(P(a, "variants.csv"), hVariants());
    ensureCsv(P(a, "categories.csv"), hCategories()); ensureCsv(P(a, "customers.csv"), hCustomers());
    ensureCsv(P(a, "admins.csv"), hAdmins()); ensureCsv(P(a, "orders.csv"), hOrders());
    ensureCsv(P(a, "order_items.csv"), hItems()); ensureCsv(P(a, "order_history.csv"), hHistory());
    ensureCsv(P(a, "carts.csv"), hCarts()); ensureCsv(P(a, "wishlist.csv"), hWish());
    ensureCsv(P(a, "reviews.csv"), hReviews()); ensureCsv(P(a, "messages.csv"), hMessages());
    ensureCsv(P(a, "discounts.csv"), hDiscounts()); ensureCsv(P(a, "inventory_log.csv"), hStock());
    ensureCsv(P(a, "events.csv"), eventHeader()); ensureCsv(P(a, "newsletter.csv"), hNews());
    ensureCsv(P(a, "pages.csv"), hPages()); ensureCsv(P(a, "payments.csv"), hPayments()); ensureCsv(P(a, "audit_log.csv"), auditHeader());
}

// ---------------- settings ----------------
Settings defaultSettings() {
    Settings s;
    s.appMode = "development"; s.port = 8080; s.bindAddress = "127.0.0.1"; s.publicDemoMode = false;
    s.adminLoginOtp = true; s.adminAccountOtp = true; s.mailMode = "smtp";
    s.backupEveryHours = 24; s.backupKeep = 10; s.pbkdf2Iterations = 210000; s.timezoneOffsetMinutes = 300; s.maxConnections = 64;
    s.storeName = "Velora"; s.logoPath = "assets/logo/velora-logo.svg";
    s.shippingFee = 300; s.freeShippingThreshold = 10000; s.lowStockThreshold = 5; s.estimatedDelivery = "3-5 working days";
    s.payCod = true; s.payCard = false; s.payWallet = false; s.payEasypaisa = false; s.payJazzcash = false;
    s.weightView = 1; s.weightCartAdd = 3; s.weightPurchase = 5; s.highViewsMin = 20; s.lowConversionPct = 5; s.abandonedMinutes = 30;
    return s;
}

static int iniInt(const std::map<std::string, std::string>& m, const char* key, int def) {
    std::map<std::string, std::string>::const_iterator it = m.find(key);
    long long v;
    return (it != m.end() && parseIntSafe(it->second, v)) ? (int)v : def;
}
static std::string iniStr(const std::map<std::string, std::string>& m, const char* key, const std::string& def) {
    std::map<std::string, std::string>::const_iterator it = m.find(key);
    return it != m.end() ? it->second : def;
}
static bool iniBool(const std::map<std::string, std::string>& m, const char* key, bool def) {
    std::map<std::string, std::string>::const_iterator it = m.find(key);
    return it != m.end() ? (it->second == "true" || it->second == "1") : def;
}

bool loadSettings(AppContext& a, std::string& error) {
    Settings s = defaultSettings();
    std::map<std::string, std::string> m;
    if (!readIni(a.configDir + "/settings.ini", m)) { error = "config/settings.ini was not found"; return false; }
    s.appMode = iniStr(m, "app_mode", s.appMode); s.port = iniInt(m, "port", s.port); s.bindAddress = iniStr(m, "bind_address", s.bindAddress);
    s.publicDemoMode = iniBool(m, "public_demo_mode", false); s.allowedOrigin = iniStr(m, "allowed_origin", "");
    s.adminLoginOtp = iniBool(m, "admin_login_otp", true); s.adminAccountOtp = iniBool(m, "admin_account_otp", true);
    s.mailMode = iniStr(m, "mail_mode", s.mailMode); s.backupEveryHours = iniInt(m, "backup_every_hours", 24); s.backupKeep = iniInt(m, "backup_keep", 10);
    s.pbkdf2Iterations = iniInt(m, "pbkdf2_iterations", 210000); s.timezoneOffsetMinutes = iniInt(m, "timezone_offset_minutes", 300);
    s.maxConnections = iniInt(m, "max_connections", 64);
    s.storeName = iniStr(m, "store_name", s.storeName); s.logoPath = iniStr(m, "store_logo", s.logoPath);
    s.shippingFee = iniInt(m, "shipping_fee", 300); s.freeShippingThreshold = iniInt(m, "free_shipping_threshold", 10000);
    s.lowStockThreshold = iniInt(m, "low_stock_threshold", 5); s.estimatedDelivery = iniStr(m, "estimated_delivery", s.estimatedDelivery);
    s.payCod = iniBool(m, "pay_cod", true); s.payCard = iniBool(m, "pay_card_demo", false); s.payWallet = iniBool(m, "pay_wallet_demo", false);
    s.payEasypaisa = iniBool(m, "pay_easypaisa", false); s.payJazzcash = iniBool(m, "pay_jazzcash", false);
    s.weightView = iniInt(m, "weight_view", 1); s.weightCartAdd = iniInt(m, "weight_cart_add", 3); s.weightPurchase = iniInt(m, "weight_purchase", 5);
    s.highViewsMin = iniInt(m, "high_views_min", 20); s.lowConversionPct = iniInt(m, "low_conversion_pct", 5); s.abandonedMinutes = iniInt(m, "abandoned_minutes", 30);
    if (s.appMode != "development" && s.appMode != "presentation" && s.appMode != "production") { error = "app_mode must be development, presentation or production"; return false; }
    if (s.mailMode != "console" && s.mailMode != "smtp" && s.mailMode != "brevo_api") { error = "mail_mode must be console, smtp or brevo_api"; return false; }
    if (s.port < 1 || s.port > 65535 || s.maxConnections < 1) { error = "port or max_connections is out of range"; return false; }
    if (s.pbkdf2Iterations < 100000) { error = "pbkdf2_iterations must be at least 100000"; return false; }
    a.cfg = s;
    return true;
}

bool saveSettingsFile(AppContext& a) {
    std::map<std::string, std::string> c;
    const Settings& s = a.cfg;
    c["store_name"] = s.storeName; c["store_logo"] = s.logoPath; c["shipping_fee"] = num(s.shippingFee);
    c["free_shipping_threshold"] = num(s.freeShippingThreshold); c["low_stock_threshold"] = num(s.lowStockThreshold);
    c["estimated_delivery"] = s.estimatedDelivery; c["pay_cod"] = s.payCod ? "true" : "false";
    c["pay_easypaisa"] = s.payEasypaisa ? "true" : "false"; c["pay_jazzcash"] = s.payJazzcash ? "true" : "false";
    c["pay_card_demo"] = s.payCard ? "true" : "false"; c["pay_wallet_demo"] = s.payWallet ? "true" : "false";
    c["weight_view"] = num(s.weightView); c["weight_cart_add"] = num(s.weightCartAdd); c["weight_purchase"] = num(s.weightPurchase);
    c["high_views_min"] = num(s.highViewsMin); c["low_conversion_pct"] = num(s.lowConversionPct); c["abandoned_minutes"] = num(s.abandonedMinutes);
    return writeIni(a.configDir + "/settings.ini", c);
}

bool saveContentFile(AppContext& a) { return writeIni(a.configDir + "/content.ini", a.content); }

// ---------------- loading ----------------
static std::string jsonArrayText(const JsonValue* arr, size_t i) {
    return (arr && i < arr->items.size() && arr->items[i].type == JSON_STRING) ? arr->items[i].stringValue : "";
}

static void loadProducts(AppContext& a) {
    Table t(P(a, "products.csv")), v(P(a, "variants.csv"));
    for (size_t r = 0; r < t.rows.size(); r++) {
        Product p; initProduct(p);
        p.id = t.get(r, "id"); p.sku = t.get(r, "sku"); p.name = unsafe(t.get(r, "name")); p.category = t.get(r, "category");
        p.shortDescription = unsafe(t.get(r, "shortDescription")); p.description = unsafe(t.get(r, "description"));
        p.price = t.geti(r, "price"); p.salePrice = t.geti(r, "salePrice");
        JsonValue imgs, specs, rel;
        if (parseJson(t.get(r, "images"), imgs) && imgs.type == JSON_ARRAY)
            for (size_t i = 0; i < imgs.items.size() && p.imageCount < MAX_IMAGES; i++) p.images[p.imageCount++] = jsonArrayText(&imgs, i);
        if (parseJson(t.get(r, "specs"), specs) && specs.type == JSON_ARRAY)
            for (size_t i = 0; i < specs.items.size() && p.specCount < MAX_SPECS; i++) {
                p.specs[p.specCount].label = unsafe(getString(specs.items[i], "label")); p.specs[p.specCount].value = unsafe(getString(specs.items[i], "value")); p.specCount++;
            }
        if (parseJson(t.get(r, "relatedIds"), rel) && rel.type == JSON_ARRAY)
            for (size_t i = 0; i < rel.items.size() && p.relatedCount < MAX_RELATED; i++) p.relatedIds[p.relatedCount++] = jsonArrayText(&rel, i);
        p.variantType = t.get(r, "variantType"); p.status = t.get(r, "status"); p.isNew = t.getb(r, "isNew"); p.isFeatured = t.getb(r, "isFeatured");
        p.createdAt = t.get(r, "createdAt");
        p.descriptionFormat = t.get(r, "descriptionFormat") == "bullets" ? "bullets" : "paragraph";
        p.maxPerOrder = t.geti(r, "maxPerOrder");
        JsonValue ditems, cols2;
        if (parseJson(t.get(r, "descriptionItems"), ditems) && ditems.type == JSON_ARRAY)
            for (size_t i = 0; i < ditems.items.size(); i++) p.descriptionItems.push_back(unsafe(jsonArrayText(&ditems, i)));
        if (parseJson(t.get(r, "colors"), cols2) && cols2.type == JSON_ARRAY)
            for (size_t i = 0; i < cols2.items.size() && p.colorCount < MAX_COLORS; i++) {
                ColorOption& c = p.colors[p.colorCount++];
                c.name = unsafe(getString(cols2.items[i], "name")); c.hex = getString(cols2.items[i], "hex"); c.imageCount = 0;
                const JsonValue* ci = getArray(cols2.items[i], "images");
                for (size_t k = 0; ci && k < ci->items.size() && c.imageCount < MAX_COLOR_IMAGES; k++) c.images[c.imageCount++] = jsonArrayText(ci, k);
            }
        for (size_t k = 0; k < v.rows.size(); k++) {
            if (v.get(k, "productId") != p.id || p.variantCount >= MAX_VARIANTS) continue;
            Variant& x = p.variants[p.variantCount++];
            x.id = v.get(k, "id"); x.label = v.get(k, "label"); x.sku = v.get(k, "sku"); x.stock = v.geti(k, "stock");
            x.color = unsafe(v.get(k, "color")); x.option = unsafe(v.get(k, "option"));
        }
        a.products.add(p);
    }
}

static void loadOrders(AppContext& a) {
    Table t(P(a, "orders.csv")), it(P(a, "order_items.csv")), h(P(a, "order_history.csv"));
    for (size_t r = 0; r < t.rows.size(); r++) {
        Order o;
        o.id = t.get(r, "id"); o.createdAt = t.get(r, "createdAt"); o.status = t.get(r, "status"); o.customerId = t.get(r, "customerId");
        o.customerName = unsafe(t.get(r, "customerName")); o.phone = t.get(r, "phone"); o.email = t.get(r, "email");
        o.addressLine = unsafe(t.get(r, "addressLine")); o.city = unsafe(t.get(r, "city")); o.postalCode = t.get(r, "postalCode"); o.note = unsafe(t.get(r, "note"));
        o.subtotal = t.geti(r, "subtotal"); o.discountAmount = t.geti(r, "discountAmount"); o.shipping = t.geti(r, "shipping"); o.total = t.geti(r, "total");
        o.discountCode = t.get(r, "discountCode"); o.paymentMethod = t.get(r, "paymentMethod"); o.paymentProvider = t.get(r, "paymentProvider");
        o.paymentStatus = t.get(r, "paymentStatus"); o.cancelReason = unsafe(t.get(r, "cancelReason")); o.stockDeducted = t.getb(r, "stockDeducted");
        for (size_t k = 0; k < it.rows.size(); k++) {
            if (it.get(k, "orderId") != o.id) continue;
            OrderItem x;
            x.productId = it.get(k, "productId"); x.variantId = it.get(k, "variantId"); x.name = unsafe(it.get(k, "name"));
            x.variantLabel = it.get(k, "variantLabel"); x.image = it.get(k, "image"); x.unitPrice = it.geti(k, "unitPrice"); x.quantity = it.geti(k, "quantity");
            o.items.push_back(x);
        }
        for (size_t k = 0; k < h.rows.size(); k++) {
            if (h.get(k, "orderId") != o.id) continue;
            StatusEntry e; e.status = h.get(k, "status"); e.at = h.get(k, "at"); e.note = unsafe(h.get(k, "note"));
            o.history.push_back(e);
        }
        a.orders.push_back(o);
    }
}

static void loadSmall(AppContext& a) {
    { Table t(P(a, "categories.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { Category c; c.id = t.get(r, "id"); c.name = t.get(r, "name"); c.image = t.get(r, "image"); c.link = t.get(r, "link"); c.active = t.getb(r, "active"); c.order = t.geti(r, "order"); a.categories.push_back(c); } }
    { Table t(P(a, "customers.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { Customer c; c.id = t.get(r, "id"); c.name = unsafe(t.get(r, "name")); c.email = t.get(r, "email"); c.phone = t.get(r, "phone");
        c.passwordHash = t.get(r, "passwordHash"); c.createdAt = t.get(r, "createdAt"); c.passwordChangedAt = t.get(r, "passwordChangedAt"); c.emailVerified = t.getb(r, "emailVerified"); a.customers.push_back(c); } }
    { Table t(P(a, "admins.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { AdminAccount c; c.id = t.get(r, "id"); c.username = t.get(r, "username"); c.displayName = unsafe(t.get(r, "displayName")); c.email = t.get(r, "email");
        c.role = t.get(r, "role"); c.passwordHash = t.get(r, "passwordHash"); c.createdAt = t.get(r, "createdAt"); c.passwordChangedAt = t.get(r, "passwordChangedAt"); c.emailVerified = t.getb(r, "emailVerified"); a.admins.push_back(c); } }
    { Table t(P(a, "reviews.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { Review x; x.id = t.get(r, "id"); x.productId = t.get(r, "productId"); x.customerId = t.get(r, "customerId"); x.name = unsafe(t.get(r, "name"));
        x.rating = t.geti(r, "rating"); x.comment = unsafe(t.get(r, "comment")); x.verified = t.getb(r, "verified"); x.visible = t.getb(r, "visible"); x.createdAt = t.get(r, "createdAt"); a.reviews.push_back(x); } }
    { Table t(P(a, "messages.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { Message x; x.id = t.get(r, "id"); x.name = unsafe(t.get(r, "name")); x.email = t.get(r, "email"); x.subject = unsafe(t.get(r, "subject"));
        x.message = unsafe(t.get(r, "message")); x.createdAt = t.get(r, "createdAt"); x.read = t.getb(r, "read"); a.messages.push_back(x); } }
    { Table t(P(a, "discounts.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { Discount d; d.id = t.get(r, "id"); d.name = unsafe(t.get(r, "name")); d.code = t.get(r, "code"); d.type = t.get(r, "type"); d.value = t.geti(r, "value");
        d.minOrder = t.geti(r, "minOrder"); d.usageLimit = t.geti(r, "usageLimit"); d.usedCount = t.geti(r, "usedCount"); d.appliesAll = t.getb(r, "appliesAll");
        d.categories = split(t.get(r, "categories"), '|'); if (d.categories.size() == 1 && d.categories[0].empty()) d.categories.clear();
        d.startDate = t.get(r, "startDate"); d.endDate = t.get(r, "endDate"); d.active = t.getb(r, "active"); a.discounts.push_back(d); } }
    { Table t(P(a, "inventory_log.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { StockEntry x; x.id = t.get(r, "id"); x.at = t.get(r, "at"); x.productId = t.get(r, "productId"); x.variantId = t.get(r, "variantId");
        x.change = t.geti(r, "change"); x.newStock = t.geti(r, "newStock"); x.reason = unsafe(t.get(r, "reason")); x.note = unsafe(t.get(r, "note")); x.by = unsafe(t.get(r, "by")); a.stockLog.push_back(x); } }
    { Table t(P(a, "events.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { Event e; e.at = t.get(r, "at"); e.ownerKey = t.get(r, "ownerKey"); e.type = t.get(r, "type"); e.productId = t.get(r, "productId"); e.category = t.get(r, "category"); e.extra = t.get(r, "extra"); a.events.push_back(e); } }
    { Table t(P(a, "payments.csv")); a.payments.clear();
      for (size_t r = 0; r < t.rows.size(); r++) {
          Payment p; p.txnRef = t.get(r, "txnRef"); p.orderId = t.get(r, "orderId"); p.provider = t.get(r, "provider"); p.amount = t.geti(r, "amount");
          p.status = t.get(r, "status"); p.providerRef = t.get(r, "providerRef"); p.responseCode = t.get(r, "responseCode"); p.mode = t.get(r, "mode");
          p.redirectToken = t.get(r, "redirectToken"); p.redirectUsed = t.get(r, "redirectUsed") == "1"; p.tokenExpires = 0; parseIntSafe(t.get(r, "tokenExpires"), p.tokenExpires);
          p.createdAt = t.get(r, "createdAt"); p.updatedAt = t.get(r, "updatedAt"); p.attempt = t.geti(r, "attempt"); p.note = t.get(r, "note");
          a.payments.push_back(p);
      } }
    { Table t(P(a, "newsletter.csv")); for (size_t r = 0; r < t.rows.size(); r++) a.newsletter.push_back(t.get(r, "email")); }
    { Table t(P(a, "pages.csv"));
      for (size_t r = 0; r < t.rows.size(); r++) { Page p; p.slug = t.get(r, "slug"); p.title = t.get(r, "title"); p.sectionsJson = t.get(r, "sections"); a.pages.push_back(p); } }
    { Table t(P(a, "wishlist.csv")); for (size_t r = 0; r < t.rows.size(); r++) a.wishlists[t.get(r, "customerId")].push_back(t.get(r, "productId")); }
}

static void loadCarts(AppContext& a) {
    Table t(P(a, "carts.csv"));
    for (size_t r = 0; r < t.rows.size(); r++) {
        OwnerState& o = a.owners[t.get(r, "ownerId")];
        o.cart.addOrMerge(t.get(r, "productId"), t.get(r, "variantId"), t.geti(r, "quantity"), t.get(r, "addedAt"));
        o.discountCode = t.get(r, "discountCode");
        long long last = 0; parseIntSafe(t.get(r, "lastActivity"), last); o.lastActivity = last;
    }
}

bool loadAllData(AppContext& a, std::string& error) {
    ensureDataFiles(a);
    reportLeftoverTmp(a.dataDir);
    loadSmall(a); loadProducts(a); loadOrders(a); loadCarts(a);
    std::map<std::string, std::string> m;
    readIni(a.configDir + "/content.ini", m);
    a.content = m;
    if (a.categories.empty() && a.products.count() == 0) { error = "data/ has no categories or products (is the seed data missing?)"; return false; }
    return true;
}

// ---------------- saving ----------------
static std::string jsonStrings(const std::string* v, int n) {
    JsonWriter w; w.beginArray();
    for (int i = 0; i < n; i++) w.str(v[i]);
    w.endArray();
    return w.text();
}

bool saveProducts(AppContext& a) {
    std::vector<CsvRow> pr, vr;
    for (int i = 0; i < a.products.count(); i++) {
        const Product& p = a.products.getAt(i);
        JsonWriter sp; sp.beginArray();
        for (int k = 0; k < p.specCount; k++) { sp.beginObject(); sp.kv("label", safe(p.specs[k].label)); sp.kv("value", safe(p.specs[k].value)); sp.endObject(); }
        sp.endArray();
        CsvRow row;
        row.push_back(p.id); row.push_back(p.sku); row.push_back(safe(p.name)); row.push_back(p.category); row.push_back(safe(p.shortDescription));
        row.push_back(safe(p.description)); row.push_back(num(p.price)); row.push_back(num(p.salePrice)); row.push_back(jsonStrings(p.images, p.imageCount));
        row.push_back(sp.text()); row.push_back(p.variantType); row.push_back(p.status); row.push_back(flag(p.isNew)); row.push_back(flag(p.isFeatured));
        row.push_back(jsonStrings(p.relatedIds, p.relatedCount)); row.push_back(p.createdAt);
        {
            JsonWriter di; di.beginArray(); for (size_t k = 0; k < p.descriptionItems.size(); k++) di.str(safe(p.descriptionItems[k])); di.endArray();
            JsonWriter cw; cw.beginArray();
            for (int k = 0; k < p.colorCount; k++) {
                cw.beginObject(); cw.kv("name", safe(p.colors[k].name)); cw.kv("hex", p.colors[k].hex);
                cw.key("images"); cw.beginArray(); for (int j = 0; j < p.colors[k].imageCount; j++) cw.str(p.colors[k].images[j]); cw.endArray();
                cw.endObject();
            }
            cw.endArray();
            row.push_back(p.descriptionFormat); row.push_back(di.text()); row.push_back(cw.text()); row.push_back(num(p.maxPerOrder));
        }
        pr.push_back(row);
        for (int k = 0; k < p.variantCount; k++) {
            CsvRow v; v.push_back(p.id); v.push_back(p.variants[k].id); v.push_back(p.variants[k].label); v.push_back(p.variants[k].sku); v.push_back(num(p.variants[k].stock));
            v.push_back(safe(p.variants[k].color)); v.push_back(safe(p.variants[k].option));
            vr.push_back(v);
        }
    }
    return writeCsvAtomic(P(a, "variants.csv"), hVariants(), vr) && writeCsvAtomic(P(a, "products.csv"), hProducts(), pr);
}

bool saveCategories(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.categories.size(); i++) { const Category& c = a.categories[i]; CsvRow r; r.push_back(c.id); r.push_back(safe(c.name)); r.push_back(c.image); r.push_back(flag(c.active)); r.push_back(num(c.order)); r.push_back(c.link); rows.push_back(r); }
    return writeCsvAtomic(P(a, "categories.csv"), hCategories(), rows);
}

bool saveCustomers(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.customers.size(); i++) { const Customer& c = a.customers[i]; CsvRow r;
        r.push_back(c.id); r.push_back(safe(c.name)); r.push_back(c.email); r.push_back(c.phone); r.push_back(c.passwordHash); r.push_back(c.createdAt); r.push_back(c.passwordChangedAt); r.push_back(flag(c.emailVerified)); rows.push_back(r); }
    return writeCsvAtomic(P(a, "customers.csv"), hCustomers(), rows);
}

bool saveAdmins(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.admins.size(); i++) { const AdminAccount& c = a.admins[i]; CsvRow r;
        r.push_back(c.id); r.push_back(c.username); r.push_back(safe(c.displayName)); r.push_back(c.email); r.push_back(c.role); r.push_back(c.passwordHash);
        r.push_back(c.createdAt); r.push_back(c.passwordChangedAt); r.push_back(flag(c.emailVerified)); rows.push_back(r); }
    return writeCsvAtomic(P(a, "admins.csv"), hAdmins(), rows);
}

bool saveOrders(AppContext& a) {
    std::vector<CsvRow> orows, irows, hrows;
    for (size_t i = 0; i < a.orders.size(); i++) {
        const Order& o = a.orders[i]; CsvRow r;
        r.push_back(o.id); r.push_back(o.createdAt); r.push_back(o.status); r.push_back(o.customerId); r.push_back(safe(o.customerName)); r.push_back(o.phone); r.push_back(o.email);
        r.push_back(safe(o.addressLine)); r.push_back(safe(o.city)); r.push_back(o.postalCode); r.push_back(safe(o.note)); r.push_back(num(o.subtotal)); r.push_back(num(o.discountAmount));
        r.push_back(num(o.shipping)); r.push_back(num(o.total)); r.push_back(o.discountCode); r.push_back(o.paymentMethod); r.push_back(o.paymentProvider); r.push_back(o.paymentStatus);
        r.push_back(safe(o.cancelReason)); r.push_back(flag(o.stockDeducted));
        orows.push_back(r);
        for (size_t k = 0; k < o.items.size(); k++) { const OrderItem& x = o.items[k]; CsvRow q;
            q.push_back(o.id); q.push_back(x.productId); q.push_back(x.variantId); q.push_back(safe(x.name)); q.push_back(x.variantLabel); q.push_back(x.image); q.push_back(num(x.unitPrice)); q.push_back(num(x.quantity)); irows.push_back(q); }
        for (size_t k = 0; k < o.history.size(); k++) { CsvRow q; q.push_back(o.id); q.push_back(o.history[k].status); q.push_back(o.history[k].at); q.push_back(safe(o.history[k].note)); hrows.push_back(q); }
    }
    return writeCsvAtomic(P(a, "order_items.csv"), hItems(), irows) && writeCsvAtomic(P(a, "order_history.csv"), hHistory(), hrows) &&
           writeCsvAtomic(P(a, "orders.csv"), hOrders(), orows);
}

bool saveCarts(AppContext& a) {
    std::vector<CsvRow> rows;
    for (std::map<std::string, OwnerState>::iterator it = a.owners.begin(); it != a.owners.end(); ++it) {
        if (startsWith(it->first, "s_")) continue;                    // guest carts live in memory only
        std::vector<CartLine> lines = it->second.cart.toVector();
        for (size_t i = 0; i < lines.size(); i++) { CsvRow r;
            r.push_back(it->first); r.push_back(lines[i].productId); r.push_back(lines[i].variantId); r.push_back(num(lines[i].quantity)); r.push_back(lines[i].addedAt);
            r.push_back(it->second.discountCode); r.push_back(num(it->second.lastActivity)); rows.push_back(r); }
    }
    return writeCsvAtomic(P(a, "carts.csv"), hCarts(), rows);
}

bool saveWishlists(AppContext& a) {
    std::vector<CsvRow> rows;
    for (std::map<std::string, std::vector<std::string> >::iterator it = a.wishlists.begin(); it != a.wishlists.end(); ++it)
        for (size_t i = 0; i < it->second.size(); i++) { CsvRow r; r.push_back(it->first); r.push_back(it->second[i]); rows.push_back(r); }
    return writeCsvAtomic(P(a, "wishlist.csv"), hWish(), rows);
}

bool saveReviews(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.reviews.size(); i++) { const Review& x = a.reviews[i]; CsvRow r;
        r.push_back(x.id); r.push_back(x.productId); r.push_back(x.customerId); r.push_back(safe(x.name)); r.push_back(num(x.rating)); r.push_back(safe(x.comment));
        r.push_back(flag(x.verified)); r.push_back(flag(x.visible)); r.push_back(x.createdAt); rows.push_back(r); }
    return writeCsvAtomic(P(a, "reviews.csv"), hReviews(), rows);
}

bool saveMessages(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.messages.size(); i++) { const Message& x = a.messages[i]; CsvRow r;
        r.push_back(x.id); r.push_back(safe(x.name)); r.push_back(x.email); r.push_back(safe(x.subject)); r.push_back(safe(x.message)); r.push_back(x.createdAt); r.push_back(flag(x.read)); rows.push_back(r); }
    return writeCsvAtomic(P(a, "messages.csv"), hMessages(), rows);
}

bool saveDiscounts(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.discounts.size(); i++) { const Discount& d = a.discounts[i]; CsvRow r;
        r.push_back(d.id); r.push_back(safe(d.name)); r.push_back(d.code); r.push_back(d.type); r.push_back(num(d.value)); r.push_back(num(d.minOrder)); r.push_back(num(d.usageLimit));
        r.push_back(num(d.usedCount)); r.push_back(flag(d.appliesAll)); r.push_back(join(d.categories, "|")); r.push_back(d.startDate); r.push_back(d.endDate); r.push_back(flag(d.active)); rows.push_back(r); }
    return writeCsvAtomic(P(a, "discounts.csv"), hDiscounts(), rows);
}

bool saveStockLog(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.stockLog.size(); i++) { const StockEntry& x = a.stockLog[i]; CsvRow r;
        r.push_back(x.id); r.push_back(x.at); r.push_back(x.productId); r.push_back(x.variantId); r.push_back(num(x.change)); r.push_back(num(x.newStock));
        r.push_back(safe(x.reason)); r.push_back(safe(x.note)); r.push_back(safe(x.by)); rows.push_back(r); }
    return writeCsvAtomic(P(a, "inventory_log.csv"), hStock(), rows);
}

bool savePayments(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.payments.size(); i++) {
        const Payment& p = a.payments[i]; CsvRow r;
        r.push_back(p.txnRef); r.push_back(p.orderId); r.push_back(p.provider); r.push_back(num(p.amount)); r.push_back(p.status); r.push_back(safe(p.providerRef));
        r.push_back(safe(p.responseCode)); r.push_back(p.mode); r.push_back(p.redirectToken); r.push_back(p.redirectUsed ? "1" : "0"); r.push_back(num((int)p.tokenExpires));
        r.push_back(p.createdAt); r.push_back(p.updatedAt); r.push_back(num(p.attempt)); r.push_back(safe(p.note)); rows.push_back(r);
    }
    return writeCsvAtomic(P(a, "payments.csv"), hPayments(), rows);
}

bool saveNewsletter(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.newsletter.size(); i++) { CsvRow r; r.push_back(a.newsletter[i]); r.push_back(""); rows.push_back(r); }
    return writeCsvAtomic(P(a, "newsletter.csv"), hNews(), rows);
}

bool savePages(AppContext& a) {
    std::vector<CsvRow> rows;
    for (size_t i = 0; i < a.pages.size(); i++) { CsvRow r; r.push_back(a.pages[i].slug); r.push_back(a.pages[i].title); r.push_back(a.pages[i].sectionsJson); rows.push_back(r); }
    return writeCsvAtomic(P(a, "pages.csv"), hPages(), rows);
}

bool appendEvent(AppContext& a, const Event& e) {
    a.events.push_back(e);
    CsvRow r; r.push_back(e.at); r.push_back(e.ownerKey); r.push_back(e.type); r.push_back(e.productId); r.push_back(e.category); r.push_back(e.extra);
    return appendCsvLine(P(a, "events.csv"), eventHeader(), r);
}
