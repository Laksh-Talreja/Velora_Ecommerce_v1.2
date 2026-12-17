// api_routes.cpp - the route table, the mail-failure hook and the periodic tick.
#include "api_common.h"
#include "api_handlers.h"
#include "../infra/file_store.h"
#include "../infra/utils.h"
#include "../managers/auth_manager.h"
#include "../managers/storage.h"
#include "../managers/tracker.h"

// Registers every route. Fixed segments come before {id} patterns so they win.
void registerRoutes(Router& r) {
    r.add("GET", "/config", hConfig); r.add("GET", "/summary", hSummary); r.add("GET", "/categories", hCategories);
    r.add("GET", "/content/home", hHomeContent); r.add("GET", "/pages/{slug}", hPage);
    r.add("GET", "/products", hProducts); r.add("GET", "/products/suggest", hSuggest);
    r.add("GET", "/products/{id}", hProductGet);
    r.add("GET", "/products/{id}/reviews", hReviewsList); r.add("POST", "/products/{id}/reviews", hReviewCreate);
    r.add("GET", "/recommendations", hRecommendations); r.add("POST", "/recently-viewed/clear", hRecentClear); r.add("POST", "/events", hEvents);
    r.add("GET", "/cart", hCartGet); r.add("POST", "/cart/add", hCartAdd); r.add("POST", "/cart/update", hCartUpdate);
    r.add("POST", "/cart/remove", hCartRemove); r.add("POST", "/cart/undo", hCartUndo); r.add("POST", "/cart/clear", hCartClear);
    r.add("POST", "/cart/discount/remove", hCartDiscountRemove); r.add("POST", "/cart/discount", hCartDiscount);
    r.add("GET", "/wishlist", hWishlistGet); r.add("POST", "/wishlist/add", hWishlistAdd); r.add("POST", "/wishlist/remove", hWishlistRemove);
    r.add("POST", "/wishlist/clear", hWishlistClear); r.add("POST", "/wishlist/move-to-cart", hWishlistMove); r.add("POST", "/wishlist/move-all-to-cart", hWishlistMoveAll);
    r.add("GET", "/compare", hCompareGet); r.add("POST", "/compare/add", hCompareAdd); r.add("POST", "/compare/remove", hCompareRemove); r.add("POST", "/compare/clear", hCompareClear);
    r.add("POST", "/orders", hOrderCreate); r.add("GET", "/orders", hOrderMine); r.add("GET", "/orders/{id}", hOrderGet); r.add("POST", "/orders/{id}/cancel", hOrderCancel);
    r.add("POST", "/contact", hContact); r.add("POST", "/newsletter", hNewsletter);
    r.add("POST", "/auth/register", hRegister); r.add("POST", "/auth/login", hLogin); r.add("POST", "/auth/otp/verify", hOtpVerify);
    r.add("POST", "/auth/otp/resend", hOtpResend); r.add("POST", "/auth/forgot", hForgot); r.add("POST", "/auth/reset", hReset);
    r.add("POST", "/auth/logout", hLogout); r.add("GET", "/auth/me", hMe);
    r.add("PUT", "/account/profile", hAccountProfile); r.add("POST", "/account/verify-identity", hVerifyIdentity);
    r.add("PUT", "/account/password", hAccountPassword); r.add("PUT", "/account/email", hAccountEmail);
    // ---- admin ----
    r.add("POST", "/admin/login", hAdminLogin); r.add("GET", "/admin/me", hAdminMe); r.add("POST", "/admin/logout", hAdminLogout);
    r.add("PUT", "/admin/account", hAdminAccount); r.add("POST", "/admin/otp/resend", hAdminOtpResend); r.add("POST", "/admin/otp/verify", hAdminOtpVerify);
    r.add("POST", "/admin/forgot", hAdminForgot); r.add("POST", "/admin/reset", hAdminReset); r.add("GET", "/admin/audit-log", hAdminAuditLog);
    r.add("GET", "/admin/dashboard", hAdminDashboard);
    r.add("GET", "/admin/products", hAdminProducts); r.add("POST", "/admin/products", hAdminProductCreate); r.add("POST", "/admin/products/bulk", hAdminProductBulk);
    r.add("GET", "/admin/products/{id}", hAdminProductGet); r.add("PUT", "/admin/products/{id}", hAdminProductUpdate);
    r.add("DELETE", "/admin/products/{id}", hAdminProductDelete); r.add("POST", "/admin/products/{id}/archive", hAdminProductArchive); r.add("POST", "/admin/products/{id}/unarchive", hAdminProductUnarchive); r.add("POST", "/admin/uploads", hAdminUpload);
    r.add("POST", "/admin/orders/{id}/payment/verify", hAdminPaymentVerify);
    r.add("POST", "/orders/{id}/pay", hOrderPay); r.add("POST", "/orders/{id}/payment/refresh", hOrderPaymentRefresh);
    r.add("GET", "/payments/{ref}/go", hPaymentGo);
    r.add("POST", "/payments/jazzcash/return", hJazzCashReturn);
    r.add("GET", "/payments/easypaisa/return", hEasypaisaReturn); r.add("POST", "/payments/easypaisa/return", hEasypaisaReturn);
    r.add("GET", "/admin/categories", hAdminCategories); r.add("POST", "/admin/categories", hAdminCategoryCreate); r.add("PUT", "/admin/categories/{id}", hAdminCategoryUpdate);
    r.add("GET", "/admin/inventory", hAdminInventory); r.add("POST", "/admin/inventory/adjust", hAdminInventoryAdjust); r.add("GET", "/admin/inventory/history", hAdminInventoryHistory);
    r.add("GET", "/admin/orders", hAdminOrders); r.add("GET", "/admin/orders/queue", hAdminQueue); r.add("POST", "/admin/orders/process-next", hAdminProcessNext);
    r.add("GET", "/admin/orders/{id}", hAdminOrderGet); r.add("POST", "/admin/orders/{id}/status", hAdminOrderStatus); r.add("POST", "/admin/orders/{id}/cancel", hAdminOrderCancel); r.add("POST", "/admin/orders/{id}/relink", hAdminOrderRelink);
    r.add("GET", "/admin/customers", hAdminCustomers); r.add("GET", "/admin/customers/{id}", hAdminCustomerGet);
    r.add("GET", "/admin/discounts", hAdminDiscounts); r.add("POST", "/admin/discounts", hAdminDiscountCreate);
    r.add("PUT", "/admin/discounts/{id}", hAdminDiscountUpdate); r.add("DELETE", "/admin/discounts/{id}", hAdminDiscountDelete); r.add("POST", "/admin/discounts/{id}/toggle", hAdminDiscountToggle);
    r.add("GET", "/admin/reviews", hAdminReviews); r.add("POST", "/admin/reviews/{id}/visibility", hAdminReviewVisibility); r.add("DELETE", "/admin/reviews/{id}", hAdminReviewDelete);
    r.add("GET", "/admin/messages", hAdminMessages); r.add("POST", "/admin/messages/{id}/read", hAdminMessageRead); r.add("DELETE", "/admin/messages/{id}", hAdminMessageDelete);
    r.add("GET", "/admin/content", hAdminContent); r.add("PUT", "/admin/content/{section}", hAdminContentSave);
    r.add("GET", "/admin/settings", hAdminSettings); r.add("PUT", "/admin/settings", hAdminSettingsSave);
    r.add("POST", "/admin/analytics/check-abandoned", hAdminCheckAbandoned); r.add("GET", "/admin/analytics/{report}", hAdminAnalytics);
    r.add("GET", "/admin/reports/export", hAdminExport); r.add("GET", "/admin/dsa/insight", hAdminInsight);
}

// A mail could not be sent: the code is useless, so the challenge is discarded and the client is told.
void mailFailedHook(AppContext& app, const MailJob& job, HttpResponse& rs) {
    if (!job.challengeId.empty()) discardChallenge(app, job.challengeId);
    rs.headers.clear(); rs.mail.clear();
    sendJsonError(rs, 502, "EMAIL_SEND_FAILED", "We couldn't send the email. Please try again.");
}

// Runs about once a second under the lock: expiry sweeps, abandoned carts, periodic backup.
void tickHook(AppContext& app) {
    static long long lastSlow = 0;
    long long now = nowEpoch();
    if (now - lastSlow < 60) return;
    lastSlow = now;
    sweepExpired(app, now);
    app.limiter.sweep(now);
    markAbandonedCarts(app);
    if (app.cfg.backupEveryHours > 0 && now - app.lastBackup >= (long long)app.cfg.backupEveryHours * 3600) {
        std::string stamp = epochToIso(now), clean;
        for (size_t i = 0; i < stamp.size(); i++) if (stamp[i] != ':' && stamp[i] != '-') clean += (stamp[i] == 'T' ? '_' : stamp[i]);
        makeBackup(app.dataDir, app.backupDir, clean, app.cfg.backupKeep);
        app.lastBackup = now;
    }
}
