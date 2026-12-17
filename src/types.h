// types.h - shared records, constants and small helper functions.
// Plain structs only: no inheritance, no templates.
#ifndef VELORA_TYPES_H
#define VELORA_TYPES_H

#include <string>
#include <vector>

const int MAX_IMAGES = 8;      // general gallery images
const int MAX_COLORS = 8;
const int MAX_COLOR_IMAGES = 5;
const int MAX_SPECS = 10;
const int MAX_VARIANTS = 60;
const int MAX_RELATED = 6;
const int MAX_CATEGORIES = 20;

struct Variant { std::string id, label, sku, color, option; int stock; };
struct ColorOption { std::string name, hex; std::string images[MAX_COLOR_IMAGES]; int imageCount; };
struct Spec { std::string label, value; };

// One product. Images, specs, variants and related IDs are fixed-size arrays.
struct Product {
    std::string id, sku, name, category, shortDescription, description;
    int price;                 // regular price in PKR
    int salePrice;             // 0 means "no sale" (JSON null)
    std::string images[MAX_IMAGES];   int imageCount;
    Spec specs[MAX_SPECS];            int specCount;
    std::string descriptionFormat;    // "paragraph" or "bullets"
    std::vector<std::string> descriptionItems;
    ColorOption colors[MAX_COLORS];   int colorCount;
    int maxPerOrder;                  // 0 = no owner limit (stock only)
    std::string variantType;          // "size", "volume" or "option"
    Variant variants[MAX_VARIANTS];   int variantCount;
    std::string status;               // "draft", "active", "archived"
    bool isNew, isFeatured;
    std::string relatedIds[MAX_RELATED]; int relatedCount;
    std::string createdAt;
    int views, cartAdds, purchases;   // counters rebuilt at startup
    double ratingAvg; int ratingCount;
};

struct Category { std::string id, name, image, link; bool active; int order; };

struct Customer {
    std::string id, name, email, phone, passwordHash, createdAt, passwordChangedAt;
    bool emailVerified;
};

struct AdminAccount {
    std::string id, username, displayName, email, role, passwordHash, createdAt, passwordChangedAt;
    bool emailVerified;
};

struct OrderItem {
    std::string productId, variantId, name, variantLabel, image;
    int unitPrice, quantity;
};
struct StatusEntry { std::string status, at, note; };
struct Order {
    std::string id, createdAt, status, customerId, customerName, phone, email;
    std::string addressLine, city, postalCode, note;
    std::vector<OrderItem> items;
    int subtotal, discountAmount, shipping, total;
    std::string discountCode, paymentMethod, paymentProvider, paymentStatus, cancelReason;
    bool stockDeducted;
    std::vector<StatusEntry> history;
};

// One attempt to pay an online order. txnRef is what the provider sees (<= 20 letters/digits).
struct Payment {
    std::string txnRef, orderId, provider, status;          // status: created | pending | paid | failed | cancelled | expired
    std::string providerRef, responseCode, mode, note;       // mode: sandbox | live
    std::string redirectToken, createdAt, updatedAt;
    long long tokenExpires; int amount, attempt; bool redirectUsed;
};

struct Review {
    std::string id, productId, customerId, name, comment, createdAt;
    int rating; bool verified, visible;
};
struct Message {
    std::string id, name, email, subject, message, createdAt; bool read;
};
struct Discount {
    std::string id, name, code, type, startDate, endDate;
    int value, minOrder, usageLimit, usedCount;   // usageLimit 0 = unlimited
    bool appliesAll, active;
    std::vector<std::string> categories;
};
struct StockEntry {
    std::string id, at, productId, variantId, reason, note, by;
    int change, newStock;
};
struct Event { std::string at, ownerKey, type, productId, category, extra; };

// Who is calling (see section 2.7 of the specification).
struct OwnerInfo { std::string ownerKey; bool isLoggedIn; std::string customerId; };

// Result of a manager call. ok=true means success.
struct Status {
    bool ok;
    int httpStatus;
    std::string code, message, field, detailsJson;
};

Status okStatus();
Status makeError(const std::string& code, const std::string& message, const std::string& field = "");
int statusForCode(const std::string& code);

// Product helper rules (section 6).
int effectivePrice(const Product& p);
int discountPercent(const Product& p);
int totalStock(const Product& p);
std::string stockStatus(const Product& p, int threshold);
std::string variantStockStatus(const Variant& v, int threshold);
std::string makeVariantId(const std::string& productId, const std::string& label);
// Finds the variant an order line / cart line refers to. Exact id first; when the product was edited after the line was
// saved (so the id no longer exists) it falls back to the saved label, so old orders and carts never lose their stock row.
const Variant* resolveVariant(const Product& p, const std::string& variantId, const std::string& label);
Variant* resolveVariant(Product& p, const std::string& variantId, const std::string& label);
bool isActive(const Product& p);
void initProduct(Product& p);

#endif
