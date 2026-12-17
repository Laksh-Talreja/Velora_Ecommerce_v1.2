// analytics_manager.h - dashboard, analytics tabs, CSV export and the DSA Insight cards.
#ifndef VELORA_ANALYTICS_MANAGER_H
#define VELORA_ANALYTICS_MANAGER_H

#include "product_manager.h"

struct DateRange { std::string from, to; };

Status writeDashboard(AppContext& app, const Query& q, JsonWriter& w);
Status writeAnalytics(AppContext& app, const std::string& report, const Query& q, JsonWriter& w);   // sales|products|activity|conversion|categories|high-interest-low-sales
Status exportReportCsv(AppContext& app, const std::string& report, const Query& q, std::string& csv, std::string& filename);
Status writeInsight(AppContext& app, const Query& q, JsonWriter& w);

#endif
