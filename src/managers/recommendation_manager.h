// recommendation_manager.h - popular, trending, personalized, recently viewed, complete the look, also like.
#ifndef VELORA_RECOMMENDATION_MANAGER_H
#define VELORA_RECOMMENDATION_MANAGER_H

#include "product_manager.h"

// Writes {items:[{product,reason,score}], fallback}. Returns an error for a bad type or product.
Status writeRecommendations(AppContext& app, const std::string& ownerKey, const Query& q, JsonWriter& w);

#endif
