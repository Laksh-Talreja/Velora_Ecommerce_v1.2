// recommendation_manager.cpp - rankings use Quick Sort; "related" uses breadth-first search on the product graph.
#include "recommendation_manager.h"
#include "tracker.h"
#include "../dsa/sorting.h"
#include "../infra/utils.h"
#include <algorithm>

struct Pick { int index; std::string reason; };

static std::string qget(const Query& q, const char* k) { Query::const_iterator it = q.find(k); return it == q.end() ? "" : it->second; }

// Visible products ranked by a number, best first (Quick Sort, O(n log n) average).
static std::vector<int> rankedBy(AppContext& app, int mode, const std::string& onlyCategory) {
    std::vector<SortItem> v;
    for (int i = 0; i < app.products.count(); i++) {
        const Product& p = app.products.getAt(i);
        if (!isVisible(app, p) || (!onlyCategory.empty() && p.category != onlyCategory)) continue;
        SortItem s; s.index = i; s.number = mode == 0 ? p.purchases * 1000000LL + p.views : productScore(app, p);
        v.push_back(s);
    }
    SortRule rule; rule.byText = false; rule.ascending = false;
    quickSortVector(v, rule);
    std::vector<int> out;
    for (size_t i = 0; i < v.size(); i++) out.push_back(v[i].index);
    return out;
}

static void addPick(std::vector<Pick>& picks, int index, const std::string& reason, size_t limit) {
    if (picks.size() >= limit) return;
    for (size_t i = 0; i < picks.size(); i++) if (picks[i].index == index) return;
    Pick p; p.index = index; p.reason = reason;
    picks.push_back(p);
}

// Neighbours of a product through BFS (distance 1 first, then 2).
static void addRelated(AppContext& app, int start, const std::string& reason, std::vector<Pick>& picks, size_t limit) {
    std::vector<int> nodes, dist;
    app.relatedGraph.bfs(start, 2, nodes, dist);
    for (size_t i = 0; i < nodes.size(); i++) if (isVisible(app, app.products.getAt(nodes[i]))) addPick(picks, nodes[i], reason, limit);
}

static void writePicks(AppContext& app, const std::vector<Pick>& picks, bool fallback, JsonWriter& w) {
    w.beginObject(); w.key("items"); w.beginArray();
    for (size_t i = 0; i < picks.size(); i++) {
        const Product& p = app.products.getAt(picks[i].index);
        w.beginObject(); w.key("product"); writeProduct(app, p, w); w.kv("reason", picks[i].reason); w.kvNum("score", productScore(app, p)); w.endObject();
    }
    w.endArray(); w.kvBool("fallback", fallback); w.endObject();
}

static void popularPicks(AppContext& app, const std::string& reason, std::vector<Pick>& picks, size_t limit) {
    std::vector<int> r = rankedBy(app, 0, "");
    for (size_t i = 0; i < r.size(); i++) addPick(picks, r[i], reason, limit);
}

Status writeRecommendations(AppContext& app, const std::string& ownerKey, const Query& q, JsonWriter& w) {
    std::string type = qget(q, "type").empty() ? "personalized" : qget(q, "type"), pid = qget(q, "productId");
    long long limit = 4;
    if (!qget(q, "limit").empty() && parseIntSafe(qget(q, "limit"), limit)) limit = std::max<long long>(1, std::min<long long>(12, limit));
    else limit = 4;
    std::vector<Pick> picks;
    bool fallback = false;
    int src = -1;
    if (type == "complete_the_look" || type == "also_like") {
        if (pid.empty() || !isValidIdFormat(pid)) return fieldError("productId", "productId is required for this type.");
        src = app.productIndex.find(pid);
        if (src < 0) return makeError("NOT_FOUND", "This product isn't available.");
    }
    OwnerState& owner = getOwner(app, ownerKey);
    if (type == "popular") popularPicks(app, "Best seller", picks, (size_t)limit);
    else if (type == "trending") { std::vector<int> r = rankedBy(app, 1, ""); for (size_t i = 0; i < r.size(); i++) addPick(picks, r[i], "Trending now", (size_t)limit); }
    else if (type == "recently_viewed") {
        for (size_t i = 0; i < owner.recent.size(); i++) {
            int j = app.productIndex.find(owner.recent[i]);
            if (j >= 0 && isVisible(app, app.products.getAt(j)) && owner.recent[i] != pid) addPick(picks, j, "Recently viewed", (size_t)limit);
        }
    } else if (type == "complete_the_look") addRelated(app, src, "Pairs well with this", picks, (size_t)limit);
    else if (type == "also_like") {
        addRelated(app, src, "Customers also view this", picks, (size_t)limit);
        std::vector<int> same = rankedBy(app, 1, app.products.getAt(src).category);
        for (size_t i = 0; i < same.size(); i++) if (same[i] != src) addPick(picks, same[i], "Similar style", (size_t)limit);
    } else if (type == "personalized") {
        std::vector<std::string> cats;
        for (size_t i = 0; i < owner.recent.size(); i++) {
            const Product* p = findProductConst(app, owner.recent[i]);
            if (p && std::find(cats.begin(), cats.end(), p->category) == cats.end()) cats.push_back(p->category);
        }
        for (size_t c = 0; c < cats.size(); c++) {
            std::vector<int> r = rankedBy(app, 1, cats[c]);
            for (size_t i = 0; i < r.size(); i++) {
                bool seen = false;
                for (size_t k = 0; k < owner.recent.size() && k < 2; k++) if (owner.recent[k] == app.products.getAt(r[i]).id) seen = true;
                if (!seen) addPick(picks, r[i], "Because you viewed " + categoryName(app, cats[c]), (size_t)limit);
            }
        }
        if (picks.empty()) { fallback = true; popularPicks(app, "Popular right now", picks, (size_t)limit); }
    } else return fieldError("type", "Unknown recommendation type.");
    writePicks(app, picks, fallback, w);
    return okStatus();
}
