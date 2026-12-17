// types.cpp - helper rules shared by every layer.
#include "types.h"

// Builds a success status.
Status okStatus() {
    Status s;
    s.ok = true; s.httpStatus = 200;
    return s;
}

// Maps an error code to its HTTP status (Integration Contract section 7).
int statusForCode(const std::string& c) {
    if (c == "VALIDATION_ERROR" || c == "BAD_JSON" || c == "OTP_INVALID" || c == "OTP_EXPIRED") return 400;
    if (c == "UNAUTHORIZED" || c == "LOGIN_REQUIRED" || c == "INVALID_CREDENTIALS") return 401;
    if (c == "ADMIN_DISABLED_PUBLIC") return 403;
    if (c == "NOT_FOUND") return 404;
    if (c == "METHOD_NOT_ALLOWED") return 405;
    if (c == "EMAIL_TAKEN" || c == "DUPLICATE_SKU" || c == "DUPLICATE_CODE" || c == "PRODUCT_IN_ORDERS" ||
        c == "INVALID_STATUS_TRANSITION" || c == "REVIEW_ALREADY_SUBMITTED") return 409;
    if (c == "PAYLOAD_TOO_LARGE") return 413;
    if (c == "OTP_WAIT" || c == "TOO_MANY_ATTEMPTS" || c == "RATE_LIMITED") return 429;
    if (c == "EMAIL_SEND_FAILED") return 502;
    if (c == "ADMIN_NOT_CONFIGURED" || c == "SERVER_BUSY") return 503;
    if (c == "SERVER_ERROR") return 500;
    return 422;   // OUT_OF_STOCK, INSUFFICIENT_STOCK, CART_EMPTY, discounts, compare, queue...
}

// Builds an error status with the right HTTP code.
Status makeError(const std::string& code, const std::string& message, const std::string& field) {
    Status s;
    s.ok = false; s.httpStatus = statusForCode(code);
    s.code = code; s.message = message; s.field = field;
    return s;
}

// salePrice if it is above 0, otherwise price.
int effectivePrice(const Product& p) { return p.salePrice > 0 ? p.salePrice : p.price; }

// 0 without a sale, otherwise (price - salePrice) * 100 / price rounded.
int discountPercent(const Product& p) {
    if (p.salePrice <= 0 || p.price <= 0) return 0;
    return (int)(((long long)(p.price - p.salePrice) * 100 + p.price / 2) / p.price);
}

// Sum of the variants' stock.
int totalStock(const Product& p) {
    int sum = 0;
    for (int i = 0; i < p.variantCount; i++) sum += p.variants[i].stock;
    return sum;
}

// Stock label for a number of units.
static std::string labelForStock(int units, int threshold) {
    if (units <= 0) return "out_of_stock";
    if (units <= threshold) return "low_stock";
    return "in_stock";
}

std::string stockStatus(const Product& p, int threshold) { return labelForStock(totalStock(p), threshold); }
std::string variantStockStatus(const Variant& v, int threshold) { return labelForStock(v.stock, threshold); }

// Product ID, a dash, and the label with spaces turned into underscores.
std::string makeVariantId(const std::string& productId, const std::string& label) {
    std::string out = productId + "-";
    for (size_t i = 0; i < label.size(); i++) out += isalnum((unsigned char)label[i]) ? label[i] : '_';
    return out;
}

static bool sameText(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}
static const std::string& optionOrLabel(const Variant& v) { return v.option.empty() ? v.label : v.option; }

const Variant* resolveVariant(const Product& p, const std::string& variantId, const std::string& label) {
    for (int k = 0; k < p.variantCount; k++) if (!variantId.empty() && p.variants[k].id == variantId) return &p.variants[k];       // 1. exact id
    for (int k = 0; k < p.variantCount; k++) if (!variantId.empty() && sameText(p.variants[k].id, variantId)) return &p.variants[k];
    std::string want = label;
    if (want.empty() && variantId.size() > p.id.size() + 1 && variantId.compare(0, p.id.size() + 1, p.id + "-") == 0) want = variantId.substr(p.id.size() + 1);   // "p002-M" -> "M"
    if (!want.empty()) {
        const Variant* hit = 0; int n = 0;
        for (int k = 0; k < p.variantCount; k++) if (sameText(p.variants[k].label, want) || sameText(makeVariantId(p.id, p.variants[k].label), makeVariantId(p.id, want))) { hit = &p.variants[k]; n++; }
        if (n == 1) return hit;                                                                                                   // 2. same label
        hit = 0; n = 0;
        for (int k = 0; k < p.variantCount; k++) if (sameText(optionOrLabel(p.variants[k]), want) || (!p.variants[k].color.empty() && sameText(p.variants[k].color, want))) { hit = &p.variants[k]; n++; }
        if (n == 1) return hit;                                                                                                   // 3. same option / colour, unambiguous
    }
    if (p.variantCount == 1) return &p.variants[0];                                                                              // 4. only one variant exists
    return 0;
}
Variant* resolveVariant(Product& p, const std::string& variantId, const std::string& label) {
    return const_cast<Variant*>(resolveVariant(static_cast<const Product&>(p), variantId, label));
}

bool isActive(const Product& p) { return p.status == "active"; }

// Puts a Product into a clean empty state.
void initProduct(Product& p) {
    p.price = 0; p.salePrice = 0; p.imageCount = 0; p.specCount = 0; p.variantCount = 0;
    p.relatedCount = 0; p.isNew = false; p.isFeatured = false;
    p.views = 0; p.cartAdds = 0; p.purchases = 0; p.ratingAvg = 0; p.ratingCount = 0;
    p.status = "draft"; p.variantType = "option";
    p.descriptionFormat = "paragraph"; p.descriptionItems.clear(); p.colorCount = 0; p.maxPerOrder = 0;
}
