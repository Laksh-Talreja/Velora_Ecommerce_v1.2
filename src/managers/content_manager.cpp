// content_manager.cpp - see content_manager.h.
#include "content_manager.h"
#include "payment_manager.h"
#include "order_manager.h"
#include "storage.h"
#include "tracker.h"
#include "../dsa/sorting.h"
#include "../infra/utils.h"
#include <algorithm>
#include <set>

static std::string qget(const Query& q, const char* k) { Query::const_iterator it = q.find(k); return it == q.end() ? "" : it->second; }
static Status serverError() { return makeError("SERVER_ERROR", "Something went wrong. Please try again."); }

static Status hourLimit(AppContext& app, const std::string& what, const std::string& ip) {
    int retry = 0;
    if (app.limiter.consume(what + ":" + ip, 5, 3600, nowEpoch(), retry)) return okStatus();
    Status s = makeError("RATE_LIMITED", "Too many requests. Please slow down.");
    s.detailsJson = "{\"retryAfterSeconds\":" + std::to_string(retry) + "}";
    return s;
}

// ---------------- reviews ----------------
static void writeSummary(AppContext& app, const std::string& pid, JsonWriter& w) {
    int dist[6] = {0, 0, 0, 0, 0, 0}, n = 0, sum = 0;
    for (size_t i = 0; i < app.reviews.size(); i++)
        if (app.reviews[i].productId == pid && app.reviews[i].visible && app.reviews[i].rating >= 1 && app.reviews[i].rating <= 5) { dist[app.reviews[i].rating]++; n++; sum += app.reviews[i].rating; }
    w.beginObject(); w.key("average"); w.real(n ? (double)((sum * 10 + n / 2) / n) / 10.0 : 0.0, 1); w.kvNum("count", n);
    w.key("distribution"); w.beginObject();
    for (int k = 1; k <= 5; k++) w.kvNum(std::to_string(k), dist[k]);
    w.endObject(); w.endObject();
}

static void writeReview(const AppContext& app, const Review& r, JsonWriter& w) {
    const Product* p = findProductConst(app, r.productId);
    w.beginObject(); w.kv("id", r.id); w.kv("productId", r.productId); w.kv("name", r.name); w.kvNum("rating", r.rating); w.kv("comment", r.comment);
    w.kvBool("verified", r.verified); w.kvBool("visible", r.visible); w.kv("createdAt", r.createdAt); w.kv("productName", p ? p->name : "Deleted product"); w.endObject();
}

static std::vector<int> reviewsNewestFirst(const AppContext& app, const std::vector<int>& idx) {
    std::vector<SortItem> v;
    for (size_t i = 0; i < idx.size(); i++) { SortItem s; s.index = idx[i]; s.text = app.reviews[idx[i]].createdAt; v.push_back(s); }
    SortRule rule; rule.byText = true; rule.ascending = false;
    mergeSortVector(v, rule);
    std::vector<int> out;
    for (size_t i = 0; i < v.size(); i++) out.push_back(v[i].index);
    return out;
}

Status listReviewsPublic(AppContext& app, const std::string& pid, const Query& q, JsonWriter& w) {
    if (!findProduct(app, pid)) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    std::vector<int> idx;
    for (size_t i = 0; i < app.reviews.size(); i++) if (app.reviews[i].productId == pid && app.reviews[i].visible) idx.push_back((int)i);
    idx = reviewsNewestFirst(app, idx);
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)idx.size(), 5, 50);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeReview(app, app.reviews[idx[i]], w);
    w.endArray(); writePageMeta(w, pg); w.key("summary"); writeSummary(app, pid, w); w.endObject();
    return okStatus();
}

Status createReview(AppContext& app, const std::string& cid, const std::string& pid, const JsonValue& body, const std::string& ip, JsonWriter& w) {
    Product* p = findProduct(app, pid);
    Customer* c = 0;
    for (size_t i = 0; i < app.customers.size(); i++) if (app.customers[i].id == cid) c = &app.customers[i];
    if (!p || !c) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    long long rating = 0;
    if (!getInt(body, "rating", rating) || rating < 1 || rating > 5) return fieldError("rating", "Please choose a rating.");
    std::string comment = trim(stripControl(getString(body, "comment"), true));
    if (comment.size() < 10 || comment.size() > 500) return fieldError("comment", "Your comment must be 10 to 500 characters.");
    for (size_t i = 0; i < app.reviews.size(); i++)
        if (app.reviews[i].productId == pid && app.reviews[i].customerId == cid) return makeError("REVIEW_ALREADY_SUBMITTED", "You have already reviewed this product.");
    Status lim = hourLimit(app, "review", ip);
    if (!lim.ok) return lim;
    Review r;
    std::vector<std::string> ids;
    for (size_t i = 0; i < app.reviews.size(); i++) ids.push_back(app.reviews[i].id);
    r.id = makeNextId("r", ids, 3); r.productId = pid; r.customerId = cid; r.name = c->name; r.rating = (int)rating; r.comment = comment;
    r.createdAt = nowIso(); r.visible = true; r.verified = false;
    for (size_t i = 0; i < app.orders.size(); i++) {
        if (app.orders[i].customerId != cid || !countsAsSale(app.orders[i].status)) continue;
        for (size_t k = 0; k < app.orders[i].items.size(); k++) if (app.orders[i].items[k].productId == pid) r.verified = true;
    }
    app.reviews.push_back(r);
    refreshRatings(app);
    if (!saveReviews(app)) return serverError();
    w.beginObject(); w.key("review"); writeReview(app, r, w); w.key("summary"); writeSummary(app, pid, w); w.endObject();
    return okStatus();
}

void listReviewsAdmin(AppContext& app, const Query& q, JsonWriter& w) {
    std::string term = toLower(trim(qget(q, "q"))), status = qget(q, "status");
    long long rating = 0;
    bool byRating = parseIntSafe(qget(q, "rating"), rating);
    std::vector<int> idx;
    for (size_t i = 0; i < app.reviews.size(); i++) {
        const Review& r = app.reviews[i]; const Product* p = findProductConst(app, r.productId);
        if (!term.empty() && !contains(toLower(p ? p->name : ""), term) && !contains(toLower(r.name), term)) continue;
        if (status == "visible" && !r.visible) continue;
        if (status == "hidden" && r.visible) continue;
        if (byRating && r.rating != rating) continue;
        idx.push_back((int)i);
    }
    idx = reviewsNewestFirst(app, idx);
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)idx.size(), 10, 100);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeReview(app, app.reviews[idx[i]], w);
    w.endArray(); writePageMeta(w, pg); w.endObject();
}

Status setReviewVisible(AppContext& app, const std::string& id, bool visible, JsonWriter& w) {
    for (size_t i = 0; i < app.reviews.size(); i++) if (app.reviews[i].id == id) {
        app.reviews[i].visible = visible;
        refreshRatings(app);
        if (!saveReviews(app)) return serverError();
        w.beginObject(); w.key("review"); writeReview(app, app.reviews[i], w); w.endObject();
        return okStatus();
    }
    return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
}

Status deleteReview(AppContext& app, const std::string& id) {
    for (size_t i = 0; i < app.reviews.size(); i++) if (app.reviews[i].id == id) {
        app.reviews.erase(app.reviews.begin() + i);
        refreshRatings(app);
        return saveReviews(app) ? okStatus() : serverError();
    }
    return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
}

// ---------------- contact / newsletter / messages ----------------
Status sendContact(AppContext& app, const JsonValue& b, const std::string& ip) {
    std::string name = trim(stripControl(getString(b, "name"), false)), email = toLower(trim(getString(b, "email")));
    std::string subject = trim(stripControl(getString(b, "subject"), false)), msg = trim(stripControl(getString(b, "message"), true));
    if (name.size() < 2 || name.size() > 60) return fieldError("name", "Please enter your name.");
    if (!isValidEmail(email) || email.size() > 120) return fieldError("email", "Enter a valid email address.");
    if (subject.size() > 80) return fieldError("subject", "Keep the subject under 80 characters.");
    if (msg.size() < 10 || msg.size() > 1000) return fieldError("message", "Your message must be 10 to 1000 characters.");
    Status lim = hourLimit(app, "contact", ip);
    if (!lim.ok) return lim;
    Message m;
    std::vector<std::string> ids;
    for (size_t i = 0; i < app.messages.size(); i++) ids.push_back(app.messages[i].id);
    m.id = makeNextId("m", ids, 3); m.name = name; m.email = email; m.subject = subject.empty() ? "Other" : subject; m.message = msg; m.createdAt = nowIso(); m.read = false;
    app.messages.push_back(m);
    return saveMessages(app) ? okStatus() : serverError();
}

Status subscribeNewsletter(AppContext& app, const JsonValue& b, const std::string& ip) {
    std::string email = toLower(trim(getString(b, "email")));
    if (!isValidEmail(email) || email.size() > 120) return fieldError("email", "Enter a valid email address.");
    Status lim = hourLimit(app, "newsletter", ip);
    if (!lim.ok) return lim;
    if (std::find(app.newsletter.begin(), app.newsletter.end(), email) == app.newsletter.end()) app.newsletter.push_back(email);
    return saveNewsletter(app) ? okStatus() : serverError();
}

static void writeMessage(const Message& m, JsonWriter& w) {
    w.beginObject(); w.kv("id", m.id); w.kv("name", m.name); w.kv("email", m.email); w.kv("subject", m.subject); w.kv("message", m.message); w.kv("createdAt", m.createdAt); w.kvBool("read", m.read); w.endObject();
}

void listMessages(AppContext& app, const Query& q, JsonWriter& w) {
    std::vector<SortItem> v;
    int unread = 0;
    for (size_t i = 0; i < app.messages.size(); i++) {
        if (!app.messages[i].read) unread++;
        if (qget(q, "status") == "unread" && app.messages[i].read) continue;
        SortItem s; s.index = (int)i; s.text = app.messages[i].createdAt; v.push_back(s);
    }
    SortRule rule; rule.byText = true; rule.ascending = false;
    mergeSortVector(v, rule);
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)v.size(), 10, 100);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeMessage(app.messages[v[i].index], w);
    w.endArray(); writePageMeta(w, pg); w.kvNum("unread", unread); w.endObject();
}

Status setMessageRead(AppContext& app, const std::string& id, bool read, JsonWriter& w) {
    for (size_t i = 0; i < app.messages.size(); i++) if (app.messages[i].id == id) {
        app.messages[i].read = read;
        if (!saveMessages(app)) return serverError();
        w.beginObject(); w.key("message"); writeMessage(app.messages[i], w); w.endObject();
        return okStatus();
    }
    return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
}

Status deleteMessage(AppContext& app, const std::string& id) {
    for (size_t i = 0; i < app.messages.size(); i++) if (app.messages[i].id == id) { app.messages.erase(app.messages.begin() + i); return saveMessages(app) ? okStatus() : serverError(); }
    return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
}

// ---------------- discounts ----------------
static std::string statusOf(const AppContext& app, const Discount& d) {
    std::string today = epochToLocalDate(nowEpoch(), app.cfg.timezoneOffsetMinutes);
    if (d.endDate < today) return "expired";
    return d.active ? "active" : "paused";
}

void writeDiscount(const AppContext& app, const Discount& d, JsonWriter& w) {
    w.beginObject(); w.kv("id", d.id); w.kv("name", d.name); w.kv("code", d.code); w.kv("type", d.type); w.kvNum("value", d.value); w.kvNum("minOrder", d.minOrder);
    w.kv("startDate", d.startDate); w.kv("endDate", d.endDate);
    if (d.usageLimit > 0) w.kvNum("usageLimit", d.usageLimit); else w.kvNull("usageLimit");
    w.kvNum("usedCount", d.usedCount);
    w.key("appliesTo"); w.beginObject(); w.kvBool("all", d.appliesAll); w.key("categories"); w.beginArray(); for (size_t i = 0; i < d.categories.size(); i++) w.str(d.categories[i]); w.endArray(); w.endObject();
    w.kvBool("active", d.active); w.kv("status", statusOf(app, d)); w.endObject();
}

void listDiscounts(AppContext& app, JsonWriter& w) {
    w.beginObject(); w.key("items"); w.beginArray();
    for (size_t i = 0; i < app.discounts.size(); i++) writeDiscount(app, app.discounts[i], w);
    w.endArray(); w.endObject();
}

static Status readDiscount(AppContext& app, const JsonValue& b, const Discount* existing, Discount& d) {
    std::string name = trim(stripControl(getString(b, "name"), false)), code = trim(getString(b, "code")), type = getString(b, "type");
    if (name.size() < 3 || name.size() > 40) return fieldError("name", "Name must be 3 to 40 characters.");
    bool codeOk = code.size() >= 4 && code.size() <= 20;
    for (size_t i = 0; i < code.size(); i++) if (!(isupper((unsigned char)code[i]) || isdigit((unsigned char)code[i]))) codeOk = false;
    if (!codeOk) return fieldError("code", "Use 4 to 20 capital letters or numbers.");
    for (size_t i = 0; i < app.discounts.size(); i++) if (&app.discounts[i] != existing && app.discounts[i].code == code) return makeError("DUPLICATE_CODE", "This code already exists.", "code");
    if (type != "percent" && type != "fixed") return fieldError("type", "Choose a type.");
    long long value = 0, minOrder = 0, limit = 0;
    if (!getInt(b, "value", value) || value < 1 || (type == "percent" && value > 90) || value > 10000000) return fieldError("value", type == "percent" ? "Percentage must be 1 to 90." : "Amount must be at least PKR 1.");
    if (!isNullOrMissing(b, "minOrder") && (!getInt(b, "minOrder", minOrder) || minOrder < 0)) return fieldError("minOrder", "Minimum order must be 0 or more.");
    if (!isNullOrMissing(b, "usageLimit") && (!getInt(b, "usageLimit", limit) || limit < 0)) return fieldError("usageLimit", "Usage limit must be 1 or more.");
    std::string start = getString(b, "startDate"), end = getString(b, "endDate");
    if (!isValidDate(start)) return fieldError("startDate", "Choose a start date.");
    if (!isValidDate(end) || end < start) return fieldError("endDate", "End date can't be before the start date.");
    const JsonValue* ap = getObject(b, "appliesTo");
    bool all = ap ? getBool(*ap, "all", true) : true;
    std::vector<std::string> cats;
    const JsonValue* arr = ap ? getArray(*ap, "categories") : 0;
    for (size_t i = 0; arr && i < arr->items.size(); i++) {
        std::string id = arr->items[i].type == JSON_STRING ? arr->items[i].stringValue : "";
        if (!findCategory(app, id)) return fieldError("appliesTo.categories", "Choose existing categories.");
        cats.push_back(id);
    }
    if (!all && cats.empty()) return fieldError("appliesTo.categories", "Choose at least one category.");
    d.name = name; d.code = code; d.type = type; d.value = (int)value; d.minOrder = (int)minOrder; d.usageLimit = (int)limit; d.startDate = start; d.endDate = end;
    d.appliesAll = all; d.categories = all ? std::vector<std::string>() : cats;
    d.active = getBool(b, "active", existing ? existing->active : true);
    return okStatus();
}

Status saveDiscount(AppContext& app, const JsonValue& b, const std::string& editId, JsonWriter& w) {
    Discount* existing = 0;
    for (size_t i = 0; i < app.discounts.size(); i++) if (app.discounts[i].id == editId) existing = &app.discounts[i];
    if (!editId.empty() && !existing) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    Discount d;
    if (existing) d = *existing; else {
        std::vector<std::string> ids;
        for (size_t i = 0; i < app.discounts.size(); i++) ids.push_back(app.discounts[i].id);
        d.id = makeNextId("d", ids, 3); d.usedCount = 0;
    }
    Status s = readDiscount(app, b, existing, d);
    if (!s.ok) return s;
    std::string id = d.id;
    if (existing) *existing = d; else app.discounts.push_back(d);
    if (!saveDiscounts(app)) return serverError();
    for (size_t i = 0; i < app.discounts.size(); i++) if (app.discounts[i].id == id) { w.beginObject(); w.key("discount"); writeDiscount(app, app.discounts[i], w); w.endObject(); }
    return okStatus();
}

Status toggleDiscount(AppContext& app, const std::string& id, JsonWriter& w) {
    for (size_t i = 0; i < app.discounts.size(); i++) if (app.discounts[i].id == id) {
        app.discounts[i].active = !app.discounts[i].active;
        if (!saveDiscounts(app)) return serverError();
        w.beginObject(); w.key("discount"); writeDiscount(app, app.discounts[i], w); w.endObject();
        return okStatus();
    }
    return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
}

Status deleteDiscount(AppContext& app, const std::string& id) {
    for (size_t i = 0; i < app.discounts.size(); i++) if (app.discounts[i].id == id) { app.discounts.erase(app.discounts.begin() + i); return saveDiscounts(app) ? okStatus() : serverError(); }
    return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
}

// ---------------- customers ----------------
static void writeCustomerRow(AppContext& app, const Customer& c, JsonWriter& w) {
    int count = 0, spent = 0; std::string last;
    for (size_t i = 0; i < app.orders.size(); i++) {
        const Order& o = app.orders[i];
        if (o.customerId != c.id) continue;
        count++;
        if (o.status != "cancelled" && o.status != "returned") spent += o.total;
        if (o.createdAt > last) last = o.createdAt;
    }
    w.beginObject(); w.kv("id", c.id); w.kv("name", c.name); w.kv("phone", c.phone); w.kv("email", c.email); w.kvNum("orderCount", count); w.kvNum("totalSpent", spent);
    if (last.empty()) w.kvNull("lastOrderAt"); else w.kv("lastOrderAt", last);
    w.endObject();
}

void listCustomers(AppContext& app, const Query& q, JsonWriter& w) {
    std::string term = toLower(trim(qget(q, "q")));
    std::vector<int> idx;
    for (size_t i = 0; i < app.customers.size(); i++) {
        const Customer& c = app.customers[i];
        if (term.empty() || contains(toLower(c.name), term) || contains(c.email, term) || contains(c.phone, term)) idx.push_back((int)i);
    }
    PageInfo pg = makePage(qget(q, "page"), qget(q, "pageSize"), (int)idx.size(), 10, 100);
    w.beginObject(); w.key("items"); w.beginArray();
    for (int i = pg.start; i < pg.end; i++) writeCustomerRow(app, app.customers[idx[i]], w);
    w.endArray(); writePageMeta(w, pg); w.endObject();
}

Status getCustomerDetail(AppContext& app, const std::string& id, JsonWriter& w) {
    const Customer* c = 0;
    for (size_t i = 0; i < app.customers.size(); i++) if (app.customers[i].id == id) c = &app.customers[i];
    if (!c) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    w.beginObject(); w.key("customer"); writeCustomerRow(app, *c, w);
    w.key("orders"); w.beginArray();
    for (size_t i = app.orders.size(); i > 0; i--) if (app.orders[i - 1].customerId == id) writeOrderSummary(app.orders[i - 1], w);
    w.endArray(); w.endObject();
    return okStatus();
}

// ---------------- content ----------------
static std::string cget(const AppContext& app, const std::string& key, const std::string& def = "") {
    std::map<std::string, std::string>::const_iterator it = app.content.find(key);
    return it == app.content.end() ? def : it->second;
}

static void writeGroup(const AppContext& app, const std::string& group, const char* const* keys, int n, JsonWriter& w) {
    w.beginObject();
    for (int i = 0; i < n; i++) w.kv(keys[i], cget(app, group + "." + keys[i]));
    w.endObject();
}

static const char* const HERO_KEYS[8] = {"eyebrow", "title", "subtitle", "primaryLabel", "primaryLink", "secondaryLabel", "secondaryLink", "image"};
static const char* const HOME_KEYS[6] = {"categoriesTitle", "selectionTitle", "trust1", "trust2", "trust3", "trust4"};   // blank = the built-in wording
static const char* const PROMO_KEYS[5] = {"title", "text", "code", "buttonLabel", "link"};
static const char* const CONTACT_KEYS[8] = {"address", "phone", "email", "hours", "instagram", "facebook", "tiktok", "whatsapp"};

static void writeContact(const AppContext& app, JsonWriter& w) { writeGroup(app, "contact", CONTACT_KEYS, 8, w); }

void writeConfig(AppContext& app, JsonWriter& w) {
    const Settings& s = app.cfg;
    w.beginObject(); w.kv("storeName", s.storeName); w.kv("currency", "PKR");
    w.key("announcement"); w.beginObject(); w.kv("text", cget(app, "announcement.text")); w.kvBool("enabled", cget(app, "announcement.enabled", "true") == "true"); w.endObject();
    w.kvNum("freeShippingThreshold", s.freeShippingThreshold); w.kvNum("shippingFee", s.shippingFee); w.kvNum("lowStockThreshold", s.lowStockThreshold);
    w.kv("estimatedDelivery", s.estimatedDelivery);
    w.key("contact"); writeContact(app, w);
    w.key("paymentMethods"); writePaymentMethods(app, w, false);
    w.kvBool("publicDemoMode", s.publicDemoMode);
    w.endObject();
}

void writeHomeContent(AppContext& app, JsonWriter& w) {
    w.beginObject(); w.key("hero"); writeGroup(app, "hero", HERO_KEYS, 8, w); w.key("promo"); writeGroup(app, "promo", PROMO_KEYS, 5, w); w.key("home"); writeGroup(app, "home", HOME_KEYS, 6, w); w.endObject();
}

static const char* pageSlugKey(const std::string& slug) { return slug == "about" ? "about" : slug == "faq" ? "faq" : slug == "shipping-returns" ? "shipping-returns" : ""; }

Status writePage(AppContext& app, const std::string& slug, JsonWriter& w) {
    if (!*pageSlugKey(slug)) return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    for (size_t i = 0; i < app.pages.size(); i++) if (app.pages[i].slug == slug) {
        w.beginObject(); w.kv("slug", slug); w.kv("title", app.pages[i].title); w.key("sections"); w.raw(app.pages[i].sectionsJson.empty() ? "[]" : app.pages[i].sectionsJson); w.endObject();
        return okStatus();
    }
    return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
}

void writeAdminContent(AppContext& app, JsonWriter& w) {
    w.beginObject();
    w.key("announcement"); w.beginObject(); w.kv("text", cget(app, "announcement.text")); w.kvBool("enabled", cget(app, "announcement.enabled", "true") == "true"); w.endObject();
    w.key("hero"); writeGroup(app, "hero", HERO_KEYS, 8, w); w.key("promo"); writeGroup(app, "promo", PROMO_KEYS, 5, w); w.key("home"); writeGroup(app, "home", HOME_KEYS, 6, w);
    w.key("featuredProductIds"); w.beginArray();
    for (int i = 0; i < app.products.count(); i++) if (app.products.getAt(i).isFeatured) w.str(app.products.getAt(i).id);
    w.endArray();
    const char* slugs[3] = {"about", "faq", "shipping-returns"}; const char* keys[3] = {"about", "faq", "shippingReturns"};
    for (int k = 0; k < 3; k++) {
        w.key(keys[k]); std::string json = "[]";
        for (size_t i = 0; i < app.pages.size(); i++) if (app.pages[i].slug == slugs[k] && !app.pages[i].sectionsJson.empty()) json = app.pages[i].sectionsJson;
        w.raw(json);
    }
    w.key("contact"); writeContact(app, w);
    w.endObject();
}

static bool safeLink(const std::string& s) {
    if (s.size() > 200) return false;
    std::string l = toLower(s);
    return !(startsWith(l, "javascript:") || startsWith(l, "data:") || startsWith(l, "vbscript:") || contains(l, "<"));
}

// Phone and WhatsApp numbers are stored in international form (+92...) so tel: and wa.me links always work.
static bool normalizePhoneValue(const std::string& input, bool whatsapp, std::string& out) {
    const std::string in = input;                       // callers pass the same string as input and output
    out.clear();
    if (in.empty()) return true;
    std::string digits;
    for (size_t i = 0; i < in.size(); i++) {
        char c = in[i];
        if (isdigit((unsigned char)c)) digits += c;
        else if (c == '+' && i == 0) continue;
        else if (c == ' ' || c == '-' || c == '(' || c == ')') continue;
        else return false;
    }
    if (digits.size() > 1 && digits[0] == '0' && digits[1] != '0') digits = "92" + digits.substr(1);   // 03xx... -> 923xx...
    else if (digits.size() > 2 && digits[0] == '0' && digits[1] == '0') digits = digits.substr(2);
    if (digits.size() < 10 || digits.size() > 15) return false;
    out = "+" + digits;
    (void)whatsapp;
    return true;
}

// Copies the allowed keys of a group from the request into content.ini after checking length and links.
static Status copyGroup(AppContext& app, const std::string& group, const JsonValue& b, const char* const* keys, int n) {
    std::map<std::string, std::string> next;
    for (int i = 0; i < n; i++) {
        if (!isStringMember(b, keys[i])) continue;
        std::string v = trim(stripControl(getString(b, keys[i]), false));
        bool link = std::string(keys[i]).find("Link") != std::string::npos || std::string(keys[i]) == "link" || std::string(keys[i]) == "image";
        if (v.size() > 300 || (link && !safeLink(v))) return fieldError(keys[i], "This value is not allowed.");
        if (group == "contact" && (std::string(keys[i]) == "phone" || std::string(keys[i]) == "whatsapp")) {
            if (!normalizePhoneValue(v, std::string(keys[i]) == "whatsapp", v)) return fieldError(keys[i], "Enter a valid phone number, for example +92 300 1234567.");
        }
        if (group == "contact" && v.size() > 0 && (std::string(keys[i]) == "instagram" || std::string(keys[i]) == "facebook" || std::string(keys[i]) == "tiktok") && v != "#" && v.compare(0, 8, "https://") != 0) return fieldError(keys[i], "Enter the full link starting with https://");
        next[group + "." + keys[i]] = v;
    }
    for (std::map<std::string, std::string>::iterator it = next.begin(); it != next.end(); ++it) app.content[it->first] = it->second;
    return okStatus();
}

static Status saveSections(AppContext& app, const std::string& slug, const std::string& title, const JsonValue& b) {
    const JsonValue* rows = getArray(b, "sections");
    if (!rows || rows->items.size() > 20) return fieldError("sections", "Add up to 20 sections.");
    JsonWriter w; w.beginArray();
    for (size_t i = 0; i < rows->items.size(); i++) {
        std::string h = trim(stripControl(getString(rows->items[i], "heading"), false)), t = trim(stripControl(getString(rows->items[i], "text"), true));
        if (h.empty() || t.empty() || h.size() > 100 || t.size() > 2000) return fieldError("sections", "Fill in both fields on every row.");
        w.beginObject(); w.kv("heading", h); w.kv("text", t); w.endObject();
    }
    w.endArray();
    bool found = false;
    for (size_t i = 0; i < app.pages.size(); i++) if (app.pages[i].slug == slug) { app.pages[i].sectionsJson = w.text(); found = true; }
    if (!found) { Page p; p.slug = slug; p.title = title; p.sectionsJson = w.text(); app.pages.push_back(p); }
    return savePages(app) ? okStatus() : serverError();
}

Status saveContentSection(AppContext& app, const std::string& section, const JsonValue& b) {
    Status s = okStatus();
    if (b.type != JSON_OBJECT) return fieldError("", "Send a JSON object.");
    if (section == "featured") {
        const JsonValue* ids = getArray(b, "featuredProductIds");
        if (!ids || ids->items.size() > 8) return fieldError("featuredProductIds", "Choose up to 8 products.");
        std::set<std::string> want;
        for (size_t i = 0; i < ids->items.size(); i++) {
            std::string id = ids->items[i].type == JSON_STRING ? ids->items[i].stringValue : "";
            if (!findProduct(app, id)) return fieldError("featuredProductIds", "Choose existing products.");
            want.insert(id);
        }
        for (int i = 0; i < app.products.count(); i++) app.products.getAt(i).isFeatured = want.count(app.products.getAt(i).id) > 0;
        return saveProducts(app) ? okStatus() : serverError();
    }
    if (section == "about") return saveSections(app, "about", "About Us", b);
    if (section == "faq") return saveSections(app, "faq", "Frequently Asked Questions", b);
    if (section == "shipping-returns") return saveSections(app, "shipping-returns", "Shipping & Returns", b);
    if (section == "announcement") {
        std::string text = trim(stripControl(getString(b, "text"), false));
        if (text.size() > 100) return fieldError("text", "Keep it under 100 characters.");
        app.content["announcement.text"] = text; app.content["announcement.enabled"] = getBool(b, "enabled", true) ? "true" : "false";
    } else if (section == "hero") s = copyGroup(app, "hero", b, HERO_KEYS, 8);
    else if (section == "promo") s = copyGroup(app, "promo", b, PROMO_KEYS, 5);
    else if (section == "home") {
        for (int i = 0; i < 6; i++) if (isStringMember(b, HOME_KEYS[i]) && trim(getString(b, HOME_KEYS[i])).size() > 80) return fieldError(HOME_KEYS[i], "Keep it under 80 characters.");
        s = copyGroup(app, "home", b, HOME_KEYS, 6);
    }
    else if (section == "contact") {
        if (isStringMember(b, "email") && !getString(b, "email").empty() && !isValidEmail(getString(b, "email"))) return fieldError("email", "Enter a valid email address.");
        s = copyGroup(app, "contact", b, CONTACT_KEYS, 8);
    } else return makeError("NOT_FOUND", "We couldn't find what you were looking for.");
    if (!s.ok) return s;
    return saveContentFile(app) ? okStatus() : serverError();
}

// ---------------- settings ----------------
void writeSettings(AppContext& app, JsonWriter& w) {
    const Settings& s = app.cfg;
    w.beginObject();
    w.key("store"); w.beginObject(); w.kv("name", s.storeName); w.kv("logoPath", s.logoPath); w.kv("email", cget(app, "contact.email")); w.kv("phone", cget(app, "contact.phone")); w.kv("whatsapp", cget(app, "contact.whatsapp"));
    w.kv("address", cget(app, "contact.address")); w.kv("hours", cget(app, "contact.hours")); w.kv("currency", "PKR"); w.endObject();
    w.key("shipping"); w.beginObject(); w.kvNum("shippingFee", s.shippingFee); w.kvNum("freeShippingThreshold", s.freeShippingThreshold); w.kv("estimatedDelivery", s.estimatedDelivery); w.endObject();
    w.key("inventory"); w.beginObject(); w.kvNum("lowStockThreshold", s.lowStockThreshold); w.endObject();
    w.key("payments"); writePaymentMethods(app, w, true);
    w.key("analytics"); w.beginObject();
    w.key("weights"); w.beginObject(); w.kvNum("view", s.weightView); w.kvNum("cartAdd", s.weightCartAdd); w.kvNum("purchase", s.weightPurchase); w.endObject();
    w.kvNum("highViewsMin", s.highViewsMin); w.kvNum("lowConversionPct", s.lowConversionPct); w.kvNum("abandonedMinutes", s.abandonedMinutes);
    w.endObject();
    w.endObject();
}

static bool rangeInt(const JsonValue& o, const char* key, long long lo, long long hi, long long& out) {
    return !has(o, key) || (getInt(o, key, out) && out >= lo && out <= hi);
}

Status saveSettings(AppContext& app, const JsonValue& b) {
    if (b.type != JSON_OBJECT) return fieldError("", "Send a JSON object.");
    Settings n = app.cfg;
    std::map<std::string, std::string> contact;
    const JsonValue* st = getObject(b, "store");
    if (st) {
        if (has(*st, "ownerEmail") || has(*st, "owner_email")) return fieldError("store.ownerEmail", "The owner e-mail can't be changed here.");
        if (has(*st, "name")) { std::string v = trim(stripControl(getString(*st, "name"), false)); if (v.empty() || v.size() > 40) return fieldError("store.name", "Enter the store name."); n.storeName = v; }
        if (has(*st, "logoPath")) { std::string v = trim(getString(*st, "logoPath")); if (!safeLink(v) || contains(v, "..") || contains(v, "\\")) return fieldError("store.logoPath", "Enter a relative logo path."); n.logoPath = v; }
        if (has(*st, "email") && !getString(*st, "email").empty() && !isValidEmail(getString(*st, "email"))) return fieldError("store.email", "Enter a valid email address.");
        const char* keys[5] = {"email", "phone", "address", "hours", "whatsapp"};
        for (int i = 0; i < 5; i++) if (isStringMember(*st, keys[i])) {
            std::string v = trim(stripControl(getString(*st, keys[i]), false));
            if (v.size() > 200) return fieldError(std::string("store.") + keys[i], "This value is too long.");
            if ((std::string(keys[i]) == "phone" || std::string(keys[i]) == "whatsapp") && !normalizePhoneValue(v, true, v)) return fieldError(std::string("store.") + keys[i], "Enter a valid phone number, for example +92 300 1234567.");
            contact[std::string("contact.") + keys[i]] = v;
        }
    }
    const JsonValue* sh = getObject(b, "shipping");
    long long v = 0;
    if (sh) {
        if (!rangeInt(*sh, "shippingFee", 0, 100000, v)) return fieldError("shipping.shippingFee", "Enter 0 to 100000.");
        if (has(*sh, "shippingFee")) n.shippingFee = (int)getIntOr(*sh, "shippingFee", n.shippingFee);
        if (!rangeInt(*sh, "freeShippingThreshold", 0, 10000000, v)) return fieldError("shipping.freeShippingThreshold", "Enter 0 to 10000000.");
        if (has(*sh, "freeShippingThreshold")) n.freeShippingThreshold = (int)getIntOr(*sh, "freeShippingThreshold", n.freeShippingThreshold);
        if (isStringMember(*sh, "estimatedDelivery")) { std::string d = trim(stripControl(getString(*sh, "estimatedDelivery"), false)); if (d.empty() || d.size() > 40) return fieldError("shipping.estimatedDelivery", "Enter the delivery time."); n.estimatedDelivery = d; }
    }
    const JsonValue* inv = getObject(b, "inventory");
    if (inv) {
        if (!rangeInt(*inv, "lowStockThreshold", 0, 1000, v)) return fieldError("inventory.lowStockThreshold", "Enter 0 to 1000.");
        if (has(*inv, "lowStockThreshold")) n.lowStockThreshold = (int)getIntOr(*inv, "lowStockThreshold", n.lowStockThreshold);
    }
    const JsonValue* pay = getArray(b, "payments");
    if (pay) {
        bool cod = false, card = false, wal = false, eas = false, jaz = false, any = false;
        for (size_t i = 0; i < pay->items.size(); i++) {
            bool on = getBool(pay->items[i], "enabled", false); std::string k = getString(pay->items[i], "key");
            if (k == "cod") cod = on; else if (k == "card_demo") card = on; else if (k == "wallet_demo") wal = on; else if (k == "easypaisa") eas = on; else if (k == "jazzcash") jaz = on;
            any = any || on;
        }
        if (!any) return fieldError("payments", "At least one payment method must stay on.");
        std::string miss;
        if ((eas && !providerConfigured("easypaisa", miss)) || (jaz && !providerConfigured("jazzcash", miss))) return fieldError("payments", "This payment method cannot be switched on until its merchant credentials are configured on the server.");
        n.payCod = cod; n.payCard = card; n.payWallet = wal; n.payEasypaisa = eas; n.payJazzcash = jaz;
    }
    const JsonValue* an = getObject(b, "analytics");
    if (an) {
        const JsonValue* wt = getObject(*an, "weights");
        if (wt) {
            if (!rangeInt(*wt, "view", 0, 100, v) || !rangeInt(*wt, "cartAdd", 0, 100, v) || !rangeInt(*wt, "purchase", 0, 100, v)) return fieldError("analytics.weights", "Weights are whole numbers from 0 to 100.");
            n.weightView = (int)getIntOr(*wt, "view", n.weightView); n.weightCartAdd = (int)getIntOr(*wt, "cartAdd", n.weightCartAdd); n.weightPurchase = (int)getIntOr(*wt, "purchase", n.weightPurchase);
        }
        if (!rangeInt(*an, "highViewsMin", 0, 100000, v) || !rangeInt(*an, "lowConversionPct", 0, 100, v) || !rangeInt(*an, "abandonedMinutes", 1, 10080, v)) return fieldError("analytics", "Enter whole numbers in range.");
        n.highViewsMin = (int)getIntOr(*an, "highViewsMin", n.highViewsMin); n.lowConversionPct = (int)getIntOr(*an, "lowConversionPct", n.lowConversionPct);
        n.abandonedMinutes = (int)getIntOr(*an, "abandonedMinutes", n.abandonedMinutes);
    }
    app.cfg = n;
    for (std::map<std::string, std::string>::iterator it = contact.begin(); it != contact.end(); ++it) app.content[it->first] = it->second;
    if (!saveSettingsFile(app) || (!contact.empty() && !saveContentFile(app))) return serverError();
    return okStatus();
}
