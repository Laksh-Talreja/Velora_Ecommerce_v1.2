// storage.h - loads every CSV/INI file into memory at start and saves one file after each change.
#ifndef VELORA_STORAGE_H
#define VELORA_STORAGE_H

#include "../app_context.h"

Settings defaultSettings();
bool loadSettings(AppContext& app, std::string& error);     // config/settings.ini
bool saveSettingsFile(AppContext& app);                      // admin-editable keys only; other keys and comments stay
bool loadAllData(AppContext& app, std::string& error);       // data/*.csv + content.ini
void ensureDataFiles(AppContext& app);                       // creates missing (empty) CSV files with headers

bool saveProducts(AppContext& app);       // products.csv + variants.csv
bool saveCategories(AppContext& app);
bool saveCustomers(AppContext& app);
bool saveAdmins(AppContext& app);
bool saveOrders(AppContext& app);         // orders.csv + order_items.csv + order_history.csv
bool saveCarts(AppContext& app);          // customer carts only
bool saveWishlists(AppContext& app);
bool saveReviews(AppContext& app);
bool saveMessages(AppContext& app);
bool saveDiscounts(AppContext& app);
bool saveStockLog(AppContext& app);
bool saveNewsletter(AppContext& app);
bool savePayments(AppContext& app);
bool savePages(AppContext& app);
bool saveContentFile(AppContext& app);
bool appendEvent(AppContext& app, const Event& e);

const std::vector<std::string>& eventHeader();
const std::vector<std::string>& auditHeader();

#endif
