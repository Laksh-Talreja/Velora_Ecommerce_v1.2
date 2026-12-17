// cart_manager.h - cart (linked list), undo (stack), discount codes, wishlist and compare list.
#ifndef VELORA_CART_MANAGER_H
#define VELORA_CART_MANAGER_H

#include "../app_context.h"
#include "../infra/json.h"

struct CartItemView {
    std::string productId, variantId, name, variantLabel, image, category, issue, color, option;
    int unitPrice, quantity, lineTotal, maxQuantity;
};
struct CartView {
    std::vector<CartItemView> items;
    int itemCount, subtotal, discountAmount, shipping, total, freeShippingRemaining;
    std::string discountCode;      // "" when no valid discount
    bool hasIssues, canUndo;
    std::string undoLabel;
};

std::string discountStatus(const AppContext& app, const Discount& d);             // active | paused | expired
CartView buildCartView(AppContext& app, OwnerState& o);                           // prices, issues, discount, shipping, total
void writeCart(const CartView& v, JsonWriter& w);
Status evaluateDiscount(AppContext& app, const std::string& code, const std::vector<CartItemView>& items, int& amount);

Status cartAdd(AppContext& app, const std::string& ownerKey, const std::string& productId, const std::string& variantId, long long quantity, bool quantityGiven);
Status cartUpdate(AppContext& app, const std::string& ownerKey, const std::string& productId, const std::string& variantId, long long quantity);
Status cartRemove(AppContext& app, const std::string& ownerKey, const std::string& productId, const std::string& variantId);
Status cartUndo(AppContext& app, const std::string& ownerKey);
Status cartClear(AppContext& app, const std::string& ownerKey);
Status cartApplyDiscount(AppContext& app, const std::string& ownerKey, const std::string& code);
void cartRemoveDiscount(AppContext& app, const std::string& ownerKey);
void saveCartIfCustomer(AppContext& app, const std::string& ownerKey);
void mergeGuestIntoCustomer(AppContext& app, const std::string& guestKey, const std::string& customerId);

// Wishlist (customers only)
void writeWishlistIds(AppContext& app, const std::string& customerId, JsonWriter& w);
Status wishlistAdd(AppContext& app, const std::string& customerId, const std::string& productId);
void wishlistRemove(AppContext& app, const std::string& customerId, const std::string& productId);
void wishlistClear(AppContext& app, const std::string& customerId);
Status wishlistMoveToCart(AppContext& app, const std::string& customerId, const std::string& productId, const std::string& variantId);
void wishlistMoveAll(AppContext& app, const std::string& customerId, std::vector<std::string>& moved, std::vector<std::pair<std::string, std::string> >& skipped);

// Compare (max 3, same category)
Status compareAdd(AppContext& app, const std::string& ownerKey, const std::string& productId);
void compareRemove(AppContext& app, const std::string& ownerKey, const std::string& productId);
void compareClear(AppContext& app, const std::string& ownerKey);
void writeCompare(AppContext& app, const std::string& ownerKey, JsonWriter& w);

#endif
