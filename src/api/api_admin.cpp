// api_admin.cpp - /api/admin/* routes (all need an admin token; every change is audited).
#include <fstream>
#include <filesystem>
#include "api_common.h"
#include "api_handlers.h"
#include "../infra/utils.h"
#include "../infra/security.h"
#include "../infra/file_store.h"
#include "../managers/analytics_manager.h"
#include "../managers/auth_manager.h"
#include "../managers/content_manager.h"
#include "../managers/inventory_manager.h"
#include "../managers/order_manager.h"
#include "../managers/payment_manager.h"
#include "../managers/storage.h"
#include "../managers/tracker.h"

static std::string pget(const PathParams& pp, const char* k) { PathParams::const_iterator it = pp.find(k); return it == pp.end() ? "" : it->second; }

// Admin gate used by every handler: answers 401 and returns false when not an admin.
static bool gate(AppContext& app, const HttpRequest& rq, HttpResponse& rs, AdminAccount*& a) { std::string t; return requireAdmin(app, rq, rs, a, t); }
static void audit(AppContext& app, const AdminAccount& a, const HttpRequest& rq, const std::string& type, const std::string& target, const std::string& summary) {
    auditLog(app, a.username, type, target, summary, rq.clientIp, true);
}

void hAdminDashboard(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a) || failed(writeDashboard(app, rq.query, w), rs)) return;
    sendData(rs, w);
}

// ---------------- products ----------------
void hAdminProducts(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listProductsAdmin(app, rq.query, w); sendData(rs, w);
}

void hAdminProductGet(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a)) return;
    Product* p = findProduct(app, pget(pp, "id"));
    if (!p) { sendJsonError(rs, 404, "NOT_FOUND", "Product not found."); return; }
    JsonWriter w; w.beginObject(); w.key("product"); writeProduct(app, *p, w); w.endObject(); sendData(rs, w);
}

static void answerSavedProduct(AppContext& app, const std::string& id, HttpResponse& rs, int status) {
    JsonWriter w; w.beginObject(); w.key("product"); writeProduct(app, *findProduct(app, id), w); w.endObject(); sendData(rs, w, status);
}

void hAdminProductCreate(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; std::string id;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(saveProduct(app, b, "", id), rs)) return;
    audit(app, *a, rq, "product.create", id, "Created product");
    answerSavedProduct(app, id, rs, 201);
}

void hAdminProductUpdate(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; std::string id;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(saveProduct(app, b, pget(pp, "id"), id), rs)) return;
    audit(app, *a, rq, "product.update", id, "Updated product");
    answerSavedProduct(app, id, rs, 200);
}

void hAdminProductArchive(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a)) return;
    Product* p = findProduct(app, pget(pp, "id"));
    if (!p) { sendJsonError(rs, 404, "NOT_FOUND", "Product not found."); return; }
    p->status = "archived"; rebuildIndexes(app); saveProducts(app);
    audit(app, *a, rq, "product.archive", pget(pp, "id"), "Archived product");
    answerSavedProduct(app, pget(pp, "id"), rs, 200);
}

void hAdminProductUnarchive(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a)) return;
    Product* p = findProduct(app, pget(pp, "id"));
    if (!p) { sendJsonError(rs, 404, "NOT_FOUND", "Product not found."); return; }
    p->status = "active"; rebuildIndexes(app);
    if (!saveProducts(app)) { sendJsonError(rs, 500, "SERVER_ERROR", "Something went wrong. Please try again."); return; }
    audit(app, *a, rq, "product.unarchive", pget(pp, "id"), "Restored product");
    answerSavedProduct(app, pget(pp, "id"), rs, 200);
}

void hAdminProductDelete(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a) || failed(deleteProduct(app, pget(pp, "id")), rs)) return;
    audit(app, *a, rq, "product.delete", pget(pp, "id"), "Deleted product");
    sendEmptyOk(rs, "{\"deleted\":true}");
}

void hAdminProductBulk(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; int n = 0;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(bulkProducts(app, b, n), rs)) return;
    audit(app, *a, rq, "product.bulk", "", "Bulk update of " + std::to_string(n) + " products");
    sendEmptyOk(rs, "{\"updated\":" + std::to_string(n) + "}");
}

// ---------------- categories ----------------
void hAdminCategories(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    writeCategoryList(app, false, w); sendData(rs, w);
}

static void saveCat(AppContext& app, const HttpRequest& rq, HttpResponse& rs, const std::string& editId, int status) {
    AdminAccount* a; JsonValue b; std::string id;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(saveCategory(app, b, editId, id), rs)) return;
    audit(app, *a, rq, editId.empty() ? "category.create" : "category.update", id, "Saved category");
    JsonWriter w; w.beginObject(); w.key("category"); writeCategory(app, *findCategory(app, id), w); w.endObject(); sendData(rs, w, status);
}
void hAdminCategoryCreate(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) { saveCat(app, rq, rs, "", 201); }
void hAdminCategoryUpdate(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) { saveCat(app, rq, rs, pget(pp, "id"), 200); }

// ---------------- inventory ----------------
void hAdminInventory(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listInventory(app, rq.query, w); sendData(rs, w);
}
void hAdminInventoryHistory(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listStockHistory(app, rq.query, w); sendData(rs, w);
}
void hAdminInventoryAdjust(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; JsonWriter w;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(adjustStock(app, b, a->username, w), rs)) return;
    audit(app, *a, rq, "inventory.adjust", getString(b, "productId"), "Stock adjusted");
    sendData(rs, w);
}

// ---------------- orders ----------------
void hAdminOrders(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listOrdersAdmin(app, rq.query, w); sendData(rs, w);
}
void hAdminQueue(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    writeQueue(app, w); sendData(rs, w);
}
void hAdminOrderGet(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a)) return;
    Order* o = findOrder(app, pget(pp, "id"));
    if (!o) { sendJsonError(rs, 404, "NOT_FOUND", "Order not found."); return; }
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *o, w, true); w.endObject(); sendData(rs, w);
}

static void answerOrder(AppContext& app, const std::string& id, const std::string& message, HttpResponse& rs) {
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *findOrder(app, id), w, true); w.kv("message", message); w.endObject(); sendData(rs, w);
}

void hAdminProcessNext(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; std::string id, msg;
    if (!gate(app, rq, rs, a) || failed(processNextOrder(app, id, msg), rs)) return;
    audit(app, *a, rq, "order.process_next", id, msg);
    answerOrder(app, id, msg, rs);
}
void hAdminOrderStatus(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; std::string msg;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b)) return;
    if (failed(changeOrderStatus(app, pget(pp, "id"), getString(b, "status"), getString(b, "note"), msg), rs)) return;
    audit(app, *a, rq, "order.status", pget(pp, "id"), "Status set to " + getString(b, "status"));
    answerOrder(app, pget(pp, "id"), msg, rs);
}
void hAdminOrderRelink(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; std::string msg;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b)) return;
    long long idx = -1; getInt(b, "index", idx);
    if (failed(relinkOrderItem(app, pget(pp, "id"), idx, getString(b, "variantId"), msg), rs)) return;
    audit(app, *a, rq, "order.relink", pget(pp, "id"), "Order line re-linked to a current variant");
    answerOrder(app, pget(pp, "id"), msg, rs);
}
void hAdminOrderCancel(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; std::string msg;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b)) return;
    if (failed(cancelOrderAsAdmin(app, pget(pp, "id"), getString(b, "reason"), getString(b, "note"), msg), rs)) return;
    audit(app, *a, rq, "order.cancel", pget(pp, "id"), "Order cancelled");
    answerOrder(app, pget(pp, "id"), msg, rs);
}

// ---------------- customers ----------------
void hAdminCustomers(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listCustomers(app, rq.query, w); sendData(rs, w);
}
void hAdminCustomerGet(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a) || failed(getCustomerDetail(app, pget(pp, "id"), w), rs)) return;
    sendData(rs, w);
}

// ---------------- discounts ----------------
void hAdminDiscounts(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listDiscounts(app, w); sendData(rs, w);
}
void hAdminDiscountCreate(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; JsonWriter w;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(saveDiscount(app, b, "", w), rs)) return;
    audit(app, *a, rq, "discount.create", getString(b, "code"), "Created discount");
    sendData(rs, w, 201);
}
void hAdminDiscountUpdate(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; JsonWriter w;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(saveDiscount(app, b, pget(pp, "id"), w), rs)) return;
    audit(app, *a, rq, "discount.update", pget(pp, "id"), "Updated discount");
    sendData(rs, w);
}
void hAdminDiscountToggle(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a) || failed(toggleDiscount(app, pget(pp, "id"), w), rs)) return;
    audit(app, *a, rq, "discount.toggle", pget(pp, "id"), "Toggled discount");
    sendData(rs, w);
}
void hAdminDiscountDelete(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a) || failed(deleteDiscount(app, pget(pp, "id")), rs)) return;
    audit(app, *a, rq, "discount.delete", pget(pp, "id"), "Deleted discount");
    sendEmptyOk(rs, "{\"deleted\":true}");
}

// ---------------- reviews and messages ----------------
void hAdminReviews(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listReviewsAdmin(app, rq.query, w); sendData(rs, w);
}
void hAdminReviewVisibility(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; JsonWriter w;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b)) return;
    const JsonValue* v = member(b, "visible");
    if (!v || v->type != JSON_BOOL) { sendJsonError(rs, 400, "VALIDATION_ERROR", "visible must be true or false.", "visible"); return; }
    if (failed(setReviewVisible(app, pget(pp, "id"), v->boolValue, w), rs)) return;
    audit(app, *a, rq, "review.visibility", pget(pp, "id"), v->boolValue ? "Review shown" : "Review hidden");
    sendData(rs, w);
}
void hAdminReviewDelete(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a) || failed(deleteReview(app, pget(pp, "id")), rs)) return;
    audit(app, *a, rq, "review.delete", pget(pp, "id"), "Deleted review");
    sendEmptyOk(rs, "{\"deleted\":true}");
}
void hAdminMessages(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    listMessages(app, rq.query, w); sendData(rs, w);
}
void hAdminMessageRead(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; JsonWriter w;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b)) return;
    if (failed(setMessageRead(app, pget(pp, "id"), getBool(b, "read", true), w), rs)) return;
    sendData(rs, w);
}
void hAdminMessageDelete(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a) || failed(deleteMessage(app, pget(pp, "id")), rs)) return;
    audit(app, *a, rq, "message.delete", pget(pp, "id"), "Deleted message");
    sendEmptyOk(rs, "{\"deleted\":true}");
}

// ---------------- content and settings ----------------
void hAdminContent(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    writeAdminContent(app, w); sendData(rs, w);
}
void hAdminContentSave(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonValue b;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(saveContentSection(app, pget(pp, "section"), b), rs)) return;
    audit(app, *a, rq, "content.save", pget(pp, "section"), "Saved content section");
    sendEmptyOk(rs, "{\"saved\":true}");
}
void hAdminSettings(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a)) return;
    writeSettings(app, w); sendData(rs, w);
}
void hAdminSettingsSave(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonValue b; JsonWriter w;
    if (!gate(app, rq, rs, a) || !readJsonBody(rq, rs, b) || failed(saveSettings(app, b), rs)) return;
    audit(app, *a, rq, "settings.save", "", "Saved settings");
    writeSettings(app, w); sendData(rs, w);
}

// ---------------- analytics, export, DSA insight, audit ----------------
void hAdminAnalytics(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a) || failed(writeAnalytics(app, pget(pp, "report"), rq.query, w), rs)) return;
    sendData(rs, w);
}
void hAdminCheckAbandoned(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a)) return;
    sendEmptyOk(rs, "{\"marked\":" + std::to_string(markAbandonedCarts(app)) + "}");
}
void hAdminExport(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; std::string csv, name;
    if (!gate(app, rq, rs, a)) return;
    Query::const_iterator r = rq.query.find("report");
    if (failed(exportReportCsv(app, r == rq.query.end() ? "" : r->second, rq.query, csv, name), rs)) return;
    audit(app, *a, rq, "report.export", name, "Exported report");
    rs.status = 200; rs.contentType = "text/csv; charset=utf-8"; rs.body = csv;
    rs.headers.push_back(std::make_pair(std::string("Content-Disposition"), "attachment; filename=\"" + name + "\""));
}
void hAdminInsight(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; JsonWriter w;
    if (!gate(app, rq, rs, a) || failed(writeInsight(app, rq.query, w), rs)) return;
    sendData(rs, w);
}

void hAdminAuditLog(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a)) return;
    std::vector<CsvRow> rows; readCsv(app.dataDir + "/audit_log.csv", rows);
    Query::const_iterator t = rq.query.find("type"), f = rq.query.find("from"), to = rq.query.find("to");
    std::vector<size_t> hit;
    for (size_t i = rows.size(); i-- > 0;) {                       // newest first
        const CsvRow& r = rows[i];
        if (r.size() < 8) continue;
        if (t != rq.query.end() && !t->second.empty() && r[3] != t->second) continue;
        if (f != rq.query.end() && !f->second.empty() && r[1].substr(0, 10) < f->second) continue;
        if (to != rq.query.end() && !to->second.empty() && r[1].substr(0, 10) > to->second) continue;
        hit.push_back(i);
    }
    std::map<std::string, std::string>::const_iterator pg = rq.query.find("page"), ps = rq.query.find("pageSize");
    PageInfo p = makePage(pg == rq.query.end() ? "" : pg->second, ps == rq.query.end() ? "" : ps->second, (int)hit.size(), 20, 100);
    JsonWriter w; w.beginObject(); w.key("items"); w.beginArray();
    for (int i = p.start; i < p.end; i++) {
        const CsvRow& r = rows[hit[(size_t)i]];
        w.beginObject(); w.kv("id", r[0]); w.kv("at", r[1]); w.kv("actor", r[2]); w.kv("type", r[3]); w.kv("target", r[4]); w.kv("summary", r[5]); w.kv("ip", r[6]); w.kv("result", r[7]); w.endObject();
    }
    w.endArray(); writePageMeta(w, p); w.endObject(); sendData(rs, w);
}


// POST /admin/orders/{id}/payment/verify - ask the provider about the order's payment.
void hAdminPaymentVerify(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    AdminAccount* a;
    if (!gate(app, rq, rs, a)) return;
    Order* o = findOrder(app, pget(pp, "id"));
    if (!o) { sendJsonError(rs, 404, "NOT_FOUND", "Order not found."); return; }
    std::string message, verifyId = o->id, adminId = a->id;
    if (failed(refreshPayment(app, verifyId, message), rs)) return;
    o = findOrder(app, verifyId);
    a = findAdminById(app, adminId);
    if (!o || !a) { sendJsonError(rs, 404, "NOT_FOUND", "Order not found."); return; }
    audit(app, *a, rq, "payment.verify", o->id, message);
    JsonWriter w; w.beginObject(); w.key("order"); writeOrder(app, *o, w, true); w.kv("message", message); w.endObject();
    sendData(rs, w);
}

// ---------------- image upload ----------------
// Called before a large body is read: only a logged-in admin may send an upload.
bool uploadGate(AppContext& app, const HttpRequest& rq, HttpResponse& rs) {
    AdminAccount* a = 0; std::string token;
    return requireAdmin(app, rq, rs, a, token);
}

// Detects the real image type from the first bytes; "" when it is not JPEG, PNG or WebP.
static std::string sniffImage(const std::string& d) {
    if (d.size() >= 3 && (unsigned char)d[0] == 0xFF && (unsigned char)d[1] == 0xD8 && (unsigned char)d[2] == 0xFF) return "jpg";
    if (d.size() >= 8 && d.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0) return "png";
    if (d.size() >= 12 && d.compare(0, 4, "RIFF") == 0 && d.compare(8, 4, "WEBP") == 0) return "webp";
    return "";
}

void hAdminUpload(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    AdminAccount* a; 
    if (!gate(app, rq, rs, a)) return;
    int retry = 0;
    if (!app.limiter.consume("upload:" + a->id, 60, 3600, nowEpoch(), retry)) {
        rs.headers.push_back(std::make_pair("Retry-After", std::to_string(retry)));
        sendJsonError(rs, 429, "RATE_LIMITED", "Too many uploads. Please try again later.", "", "{\"retryAfterSeconds\":" + std::to_string(retry) + "}"); return;
    }
    if (rq.body.empty()) { sendJsonError(rs, 400, "VALIDATION_ERROR", "Choose an image file.", "file"); return; }
    if (rq.body.size() > 5u * 1024 * 1024) { sendJsonError(rs, 413, "PAYLOAD_TOO_LARGE", "The image is larger than 5 MB.", "file"); return; }
    std::map<std::string, std::string>::const_iterator ct = rq.headers.find("content-type");
    std::string type = ct == rq.headers.end() ? "" : toLower(trim(ct->second.substr(0, ct->second.find(';'))));
    if (type != "image/jpeg" && type != "image/png" && type != "image/webp") { sendJsonError(rs, 400, "VALIDATION_ERROR", "Only JPG, PNG or WebP images are allowed.", "file"); return; }
    std::string ext = sniffImage(rq.body);
    std::string want = type == "image/jpeg" ? "jpg" : type == "image/png" ? "png" : "webp";
    if (ext.empty() || ext != want) { sendJsonError(rs, 400, "VALIDATION_ERROR", "This file is not a real JPG, PNG or WebP image.", "file"); return; }
    std::string dir = app.frontendDir + "/assets/uploads";
    std::error_code ec; std::filesystem::create_directories(dir, ec);
    std::string name = "u-" + randomHex(16) + "." + ext;
    std::ofstream out((dir + "/" + name).c_str(), std::ios::binary);
    if (!out) { sendJsonError(rs, 500, "SERVER_ERROR", "Could not save the image."); return; }
    out.write(rq.body.data(), (std::streamsize)rq.body.size()); out.close();
    if (!out) { sendJsonError(rs, 500, "SERVER_ERROR", "Could not save the image."); return; }
    audit(app, *a, rq, "upload.image", name, "Uploaded product image");
    JsonWriter w; w.beginObject(); w.kv("path", "assets/uploads/" + name); w.kvNum("size", (long long)rq.body.size()); w.kv("type", type); w.endObject();
    sendData(rs, w, 201);
}
