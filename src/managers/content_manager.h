// content_manager.h - reviews, contact, newsletter, messages, discounts, customers (admin view), content and settings.
#ifndef VELORA_CONTENT_MANAGER_H
#define VELORA_CONTENT_MANAGER_H

#include "product_manager.h"

// ---- reviews ----
Status listReviewsPublic(AppContext& app, const std::string& productId, const Query& q, JsonWriter& w);
Status createReview(AppContext& app, const std::string& customerId, const std::string& productId, const JsonValue& body, const std::string& ip, JsonWriter& w);
void listReviewsAdmin(AppContext& app, const Query& q, JsonWriter& w);
Status setReviewVisible(AppContext& app, const std::string& id, bool visible, JsonWriter& w);
Status deleteReview(AppContext& app, const std::string& id);

// ---- contact, newsletter, messages ----
Status sendContact(AppContext& app, const JsonValue& body, const std::string& ip);
Status subscribeNewsletter(AppContext& app, const JsonValue& body, const std::string& ip);
void listMessages(AppContext& app, const Query& q, JsonWriter& w);
Status setMessageRead(AppContext& app, const std::string& id, bool read, JsonWriter& w);
Status deleteMessage(AppContext& app, const std::string& id);

// ---- discounts ----
void writeDiscount(const AppContext& app, const Discount& d, JsonWriter& w);
void listDiscounts(AppContext& app, JsonWriter& w);
Status saveDiscount(AppContext& app, const JsonValue& body, const std::string& editId, JsonWriter& w);
Status toggleDiscount(AppContext& app, const std::string& id, JsonWriter& w);
Status deleteDiscount(AppContext& app, const std::string& id);

// ---- customers (read-only for the admin) ----
void listCustomers(AppContext& app, const Query& q, JsonWriter& w);
Status getCustomerDetail(AppContext& app, const std::string& id, JsonWriter& w);

// ---- public content ----
void writeConfig(AppContext& app, JsonWriter& w);
void writeHomeContent(AppContext& app, JsonWriter& w);
Status writePage(AppContext& app, const std::string& slug, JsonWriter& w);

// ---- admin content and settings ----
void writeAdminContent(AppContext& app, JsonWriter& w);
Status saveContentSection(AppContext& app, const std::string& section, const JsonValue& body);
void writeSettings(AppContext& app, JsonWriter& w);
Status saveSettings(AppContext& app, const JsonValue& body);

#endif
