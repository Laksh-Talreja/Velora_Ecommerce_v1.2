// payment_manager.h - Easypaisa and JazzCash online payments. An order is marked paid ONLY after the provider's
// own server-side answer (signed return or inquiry API) says so and the amount matches. Redirects alone never count.
#ifndef VELORA_PAYMENT_MANAGER_H
#define VELORA_PAYMENT_MANAGER_H

#include <map>
#include <string>
#include "../app_context.h"
#include "../infra/http_server.h"
#include "../infra/json.h"
#include "../types.h"

bool isOnlineProvider(const std::string& method);                          // "easypaisa" | "jazzcash"
bool orderNeedsPayment(const Order& o);                                    // online order that is not paid yet
// Is the provider fully configured (credentials + public URL)? missingOut lists the missing variable names.
bool providerConfigured(const std::string& provider, std::string& missingOut);
std::string providerMode(const std::string& provider);                     // "sandbox" | "live"
// config.paymentMethods (public) or admin settings payments list (admin=true).
void writePaymentMethods(const AppContext& app, JsonWriter& w, bool admin);

Payment* findPaymentByRef(AppContext& app, const std::string& txnRef);
const Payment* latestPayment(const AppContext& app, const std::string& orderId);
bool canPayAgain(const Order& o);

// Creates a payment attempt for an unpaid online order; redirectUrl is the one-time local redirect address.
Status startPayment(AppContext& app, Order& order, std::string& redirectUrl);
// GET /api/payments/{ref}/go?t=token -> auto-submitting page to the provider.
void renderPaymentRedirect(AppContext& app, const std::string& ref, const std::string& token, HttpResponse& rs);
// Provider returns. They answer with a 303 to the confirmation page.
void handleJazzCashReturn(AppContext& app, const std::map<std::string, std::string>& fields, HttpResponse& rs);
void handleEasypaisaReturn(AppContext& app, const std::map<std::string, std::string>& params, HttpResponse& rs);
// Asks the provider about the latest attempt of this order (customer "check status" and admin "verify").
Status refreshPayment(AppContext& app, const std::string& orderId, std::string& message);
// Marks the attempt paid (idempotent) and releases the order to the queue.
void applyPaid(AppContext& app, Payment& p, const std::string& note);
// Orders that were cancelled while unpaid get their open payment attempts closed.
void closePaymentsForOrder(AppContext& app, const std::string& orderId);

#endif
