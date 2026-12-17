// app_context.h - the one object that holds all application state (the only "global" idea in the program).
// Managers and API handlers receive it as a parameter. DSA structures live inside it.
#ifndef VELORA_APP_CONTEXT_H
#define VELORA_APP_CONTEXT_H

#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "types.h"
#include "dsa/product_array.h"
#include "dsa/cart_list.h"
#include "dsa/action_stack.h"
#include "dsa/order_queue.h"
#include "dsa/hash_table.h"
#include "dsa/price_bst.h"
#include "dsa/product_graph.h"
#include "infra/rate_limiter.h"
#include "infra/mail_sender.h"

// Values read from config/settings.ini (some can be changed by the admin Settings page).
struct Settings {
    std::string appMode;               // development | presentation | production
    int port;
    std::string bindAddress;           // 127.0.0.1 = this computer only
    bool publicDemoMode;
    std::string allowedOrigin;         // "" = no CORS
    bool adminLoginOtp;
    bool adminAccountOtp;
    std::string mailMode;              // console | smtp | brevo_api
    int backupEveryHours, backupKeep;
    int pbkdf2Iterations;
    int timezoneOffsetMinutes;
    int maxConnections;
    // admin-editable groups
    std::string storeName, logoPath;
    int shippingFee, freeShippingThreshold, lowStockThreshold;
    std::string estimatedDelivery;
    bool payCod, payCard, payWallet, payEasypaisa, payJazzcash;
    int weightView, weightCartAdd, weightPurchase;
    int highViewsMin, lowConversionPct, abandonedMinutes;
};

struct Page { std::string slug, title, sectionsJson; };

// Everything one visitor (guest session or customer) owns: cart, undo history, compare list, recent views.
struct OwnerState {
    CartList cart;                     // linked list
    ActionStack undo;                  // stack of snapshots
    std::string discountCode;
    std::vector<std::string> compare;
    std::vector<std::string> recent;
    long long lastActivity;
    bool abandonedMarked;
    OwnerState() : lastActivity(0), abandonedMarked(false) {}
};

struct Session { std::string ownerId; bool isAdmin; long long createdAt, lastSeen, expiresAt; };

// One pending e-mail verification (register, login, reset, account change).
struct Challenge {
    std::string id, purpose, email, codeSalt, codeHash, ownerId, ip;
    std::string name, phone, passwordHash, newEmail;      // data for a registration or an e-mail change
    long long expiresAt, lastSentAt;
    int attempts, sends;
    bool isAdmin;
};

struct CategoryCounter { std::string category; int views, cartAdds, purchases; };

struct AppContext {
    std::mutex* apiLock = 0;      // the server's global lock; released around slow outbound calls (payment inquiry)
    std::string rootDir, dataDir, configDir, frontendDir, backupDir;
    Settings cfg;
    std::map<std::string, std::string> content;   // content.ini
    std::vector<Page> pages;

    // --- DSA structures used by the application ---
    ProductArray products;             // dynamic array: the catalog
    ProductHashTable productIndex;     // hash table: product id -> array index
    PriceBST priceTree;                // BST: visible products by price
    ProductGraph relatedGraph;         // graph: related products
    OrderQueue orderQueue;             // queue: orders waiting for confirmation
    CategoryCounter categoryCounters[MAX_CATEGORIES];

    std::vector<Category> categories;
    std::vector<Customer> customers;
    std::vector<AdminAccount> admins;
    std::vector<Order> orders;
    std::vector<Payment> payments;
    std::vector<Review> reviews;
    std::vector<Message> messages;
    std::vector<Discount> discounts;
    std::vector<StockEntry> stockLog;
    std::vector<Event> events;
    std::vector<std::string> newsletter;

    std::map<std::string, OwnerState> owners;
    std::map<std::string, std::vector<std::string> > wishlists;
    std::map<std::string, Session> sessions;          // key = SHA-256 of the token
    std::map<std::string, Challenge> challenges;
    std::map<std::string, long long> viewSeen;        // owner|product -> last counted view
    RateLimiter limiter;
    std::string dummyHash;                            // used to equalise login timing for unknown e-mails
    long long lastBackup;
};

#endif
