// order_manager.h - creating orders, the processing queue (FIFO), status rules, stock moves, cancel.
#ifndef VELORA_ORDER_MANAGER_H
#define VELORA_ORDER_MANAGER_H

#include "product_manager.h"

Order* findOrder(AppContext& app, const std::string& id);
std::vector<std::string> allowedStatuses(const std::string& status);
void buildOrderQueue(AppContext& app);                                   // at start: all "new" orders, oldest first

void writeOrder(const AppContext& app, const Order& o, JsonWriter& w, bool admin);
void writeOrderSummary(const Order& o, JsonWriter& w);
void listOrdersForCustomer(AppContext& app, const std::string& customerId, const Query& q, JsonWriter& w);
void listOrdersAdmin(AppContext& app, const Query& q, JsonWriter& w);
void writeQueue(AppContext& app, JsonWriter& w);

Status createOrder(AppContext& app, const std::string& customerId, const JsonValue& body, std::string& orderId);
// Admin or customer status change. 'message' is the text shown to the user.
Status changeOrderStatus(AppContext& app, const std::string& orderId, const std::string& status, const std::string& note, std::string& message);
Status cancelOrderAsCustomer(AppContext& app, const std::string& customerId, const std::string& orderId, const std::string& reason, std::string& message);
Status relinkOrderItem(AppContext& app, const std::string& orderId, long long index, const std::string& variantId, std::string& message);
Status cancelOrderAsAdmin(AppContext& app, const std::string& orderId, const std::string& reason, const std::string& note, std::string& message);
Status processNextOrder(AppContext& app, std::string& orderId, std::string& message);   // peek, confirm, then dequeue

#endif
