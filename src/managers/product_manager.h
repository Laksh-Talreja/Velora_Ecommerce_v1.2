// product_manager.h - catalog rules: lookup (hash table), price filter/sort (BST), search, sorting, admin editing.
#ifndef VELORA_PRODUCT_MANAGER_H
#define VELORA_PRODUCT_MANAGER_H

#include <map>
#include "../app_context.h"
#include "../infra/json.h"
#include "../infra/utils.h"

typedef std::map<std::string, std::string> Query;

Product* findProduct(AppContext& app, const std::string& id);              // hash table lookup, O(1)
const Product* findProductConst(const AppContext& app, const std::string& id);
const Category* findCategory(const AppContext& app, const std::string& id);
std::string categoryName(const AppContext& app, const std::string& id);
bool isVisible(const AppContext& app, const Product& p);                   // active product in an active category
int productScore(const AppContext& app, const Product& p);                 // views*w1 + cartAdds*w2 + purchases*w3

void rebuildIndexes(AppContext& app);       // array -> hash table, BST, graph; ratings; counters
void refreshRatings(AppContext& app);

void writeProduct(const AppContext& app, const Product& p, JsonWriter& w);
void writeCategory(const AppContext& app, const Category& c, JsonWriter& w);
void writeCategoryList(const AppContext& app, bool activeOnly, JsonWriter& w);
void writePageMeta(JsonWriter& w, const PageInfo& pg);

// Public catalog
void listProductsPublic(AppContext& app, const Query& q, JsonWriter& w);
void suggestProducts(AppContext& app, const std::string& term, JsonWriter& w);
// Admin catalog
void listProductsAdmin(AppContext& app, const Query& q, JsonWriter& w);
Status saveProduct(AppContext& app, const JsonValue& body, const std::string& editId, std::string& outId);
Status deleteProduct(AppContext& app, const std::string& id);
Status bulkProducts(AppContext& app, const JsonValue& body, int& updated);
Status saveCategory(AppContext& app, const JsonValue& body, const std::string& editId, std::string& outId);

Status fieldError(const std::string& field, const std::string& message);   // VALIDATION_ERROR with a field

#endif
