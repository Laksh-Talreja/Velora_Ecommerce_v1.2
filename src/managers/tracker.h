// tracker.h - counts views, cart adds and purchases (events log + counters on products and categories).
#ifndef VELORA_TRACKER_H
#define VELORA_TRACKER_H

#include "../app_context.h"

OwnerState& getOwner(AppContext& app, const std::string& key);   // creates the owner's cart state on first use
void touchOwner(AppContext& app, OwnerState& o);                 // marks activity (resets the abandoned flag)

void rebuildCounters(AppContext& app);                           // from events and orders (at start and after big changes)
void recordView(AppContext& app, const std::string& ownerKey, Product& p);        // at most one per owner/product per 30 s
void recordCartAdd(AppContext& app, const std::string& ownerKey, Product& p);
void recordCategoryView(AppContext& app, const std::string& ownerKey, const std::string& category);
void recordPurchase(AppContext& app, const std::string& ownerKey, const Product& p, int quantity);   // event only
bool countsAsSale(const std::string& status);                    // confirmed, processing, shipped, delivered
int markAbandonedCarts(AppContext& app);                         // carts idle longer than abandonedMinutes

#endif
