// inventory_manager.h - stock rows, manual adjustments and the stock history log.
#ifndef VELORA_INVENTORY_MANAGER_H
#define VELORA_INVENTORY_MANAGER_H

#include "product_manager.h"

struct InventoryRow {
    std::string productId, name, image, category, variantId, variantLabel, sku, stockStatus;
    int stock;
};

std::vector<InventoryRow> inventoryRows(const AppContext& app);            // all non-archived products, one row per variant
void writeInventoryRow(const InventoryRow& r, JsonWriter& w);
void writeStockEntry(const AppContext& app, const StockEntry& e, JsonWriter& w);
void listInventory(AppContext& app, const Query& q, JsonWriter& w);
void listStockHistory(AppContext& app, const Query& q, JsonWriter& w);
Status adjustStock(AppContext& app, const JsonValue& body, const std::string& by, JsonWriter& w);
// Adds one line to the stock log (the caller saves the log).
void addStockEntry(AppContext& app, const Product& p, const Variant& v, int change, const std::string& reason, const std::string& note, const std::string& by);
// At start: variant stock must equal the newStock of its last log line; repairs and reports differences.
int repairStockFromLog(AppContext& app);

#endif
