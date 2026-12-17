// insight_manager.cpp - DSA Insight: shows the REAL contents of every data structure (section 6.3 of the contract).
#include "analytics_manager.h"
#include "cart_manager.h"
#include "order_manager.h"
#include "tracker.h"
#include "../dsa/sorting.h"
#include "../infra/utils.h"
#include <chrono>

static std::string qget(const Query& q, const char* k) { Query::const_iterator it = q.find(k); return it == q.end() ? "" : it->second; }

struct InsightOut {
    std::string section, structure, description;
    std::vector<std::string> steps;
    std::vector<std::pair<std::string, std::string> > items;
    std::vector<std::pair<std::string, std::string> > stats;     // value is already JSON text
    std::vector<std::pair<std::string, std::string> > options;
};

static void stat(InsightOut& o, const std::string& k, long long v) { o.stats.push_back(std::make_pair(k, std::to_string(v))); }
static void statReal(InsightOut& o, const std::string& k, double v) { char b[32]; std::snprintf(b, sizeof b, "%.2f", v); o.stats.push_back(std::make_pair(k, std::string(b))); }
static void statText(InsightOut& o, const std::string& k, const std::string& v) { o.stats.push_back(std::make_pair(k, "\"" + jsonEscape(v) + "\"")); }
static void item(InsightOut& o, const std::string& a, const std::string& b) { o.items.push_back(std::make_pair(a, b)); }

static void ownerOptions(AppContext& app, InsightOut& o, std::string& chosen) {
    for (std::map<std::string, OwnerState>::iterator it = app.owners.begin(); it != app.owners.end(); ++it) {
        if (it->second.cart.isEmpty() && it->second.undo.isEmpty()) continue;
        std::string label = startsWith(it->first, "s_") ? "Guest " + it->first.substr(0, 10) : "Account " + it->first;
        o.options.push_back(std::make_pair(it->first, label));
    }
    if (chosen.empty() && !o.options.empty()) chosen = o.options[0].first;
}

static void doArray(AppContext& app, InsightOut& o) {
    o.structure = "Dynamic Array"; o.description = "Stores every product in one growable block of memory.";
    o.steps.push_back("Start with room for 8 products");
    o.steps.push_back("When the array is full, allocate one twice as large and copy the products across");
    o.steps.push_back("Reading a product by slot number is O(1)");
    for (int i = 0; i < app.products.count() && i < 10; i++) item(o, "Slot " + std::to_string(i), app.products.getAt(i).id + " - " + app.products.getAt(i).name);
    stat(o, "size", app.products.count()); stat(o, "capacity", app.products.capacity()); stat(o, "doublings", app.products.resizes());
}

static void doStack(AppContext& app, InsightOut& o, const std::string& sid) {
    std::string chosen = sid;
    ownerOptions(app, o, chosen);
    o.structure = "Stack"; o.description = "Undo history for the cart: last in, first out (at most 10 snapshots).";
    o.steps.push_back("Before every cart change the whole cart is copied and pushed on the stack");
    o.steps.push_back("Undo pops the top snapshot and restores it");
    int size = 0;
    if (!chosen.empty()) {
        std::vector<std::string> labels = getOwner(app, chosen).undo.labelsTopFirst();
        size = (int)labels.size();
        for (size_t i = 0; i < labels.size(); i++) item(o, labels[i], i == 0 ? "top" : "");
    } else o.steps.push_back("No carts yet: add something to a cart first (defaulted to the first owner with a cart)");
    stat(o, "size", size); stat(o, "limit", UNDO_LIMIT);
}

static void doList(AppContext& app, InsightOut& o, const std::string& sid) {
    std::string chosen = sid;
    ownerOptions(app, o, chosen);
    o.structure = "Linked List"; o.description = "Cart lines: one node per product variant, each pointing to the next.";
    o.steps.push_back("Start at the head node and follow the next pointers");
    o.steps.push_back("Adding the same variant again merges into the existing node");
    o.steps.push_back("Removing a node re-links its neighbours");
    int len = 0;
    if (!chosen.empty()) {
        std::vector<CartLine> lines = getOwner(app, chosen).cart.toVector();
        len = (int)lines.size();
        for (size_t i = 0; i < lines.size(); i++) {
            const Product* p = findProductConst(app, lines[i].productId);
            item(o, p ? p->name : lines[i].productId, lines[i].variantId + " x" + std::to_string(lines[i].quantity) + " @ PKR " + std::to_string(p ? effectivePrice(*p) : 0));
        }
    }
    stat(o, "length", len);
}

static void doQueue(AppContext& app, InsightOut& o) {
    o.structure = "Queue"; o.description = "New orders wait in first-come, first-served order.";
    o.steps.push_back("A new order joins the back");
    o.steps.push_back("Process Next Order peeks at the front, confirms it with a stock check, then removes it");
    std::vector<std::string> ids = app.orderQueue.toVector();
    for (size_t i = 0; i < ids.size(); i++) { Order* ord = findOrder(app, ids[i]); if (ord) item(o, ord->id, ord->customerName + " - PKR " + std::to_string(ord->total)); }
    stat(o, "length", (long long)ids.size());
}

static void doBst(AppContext& app, InsightOut& o, const Query& q) {
    long long mn = 0, mx = 2147483647LL;
    bool ranged = parseIntSafe(qget(q, "min"), mn) | parseIntSafe(qget(q, "max"), mx);
    if (qget(q, "min").empty()) mn = 0;
    if (qget(q, "max").empty()) mx = 2147483647LL;
    o.structure = "Binary Search Tree"; o.description = "Visible products ordered by price; left = cheaper, right = dearer.";
    o.steps.push_back("Each product is inserted by (price, id)");
    o.steps.push_back("In-order traversal lists prices from cheapest to dearest");
    o.steps.push_back("Range search skips whole branches outside min and max");
    std::vector<BstEntry> all, hits; int visited = 0;
    app.priceTree.inorder(all);
    app.priceTree.rangeSearch((int)mn, (int)mx, hits, &visited);
    for (size_t i = 0; i < all.size() && i < 15; i++) { const Product* p = findProductConst(app, all[i].productId); item(o, "PKR " + std::to_string(all[i].price), p ? p->name : all[i].productId); }
    for (size_t i = 0; i < hits.size() && i < 15; i++) { const Product* p = findProductConst(app, hits[i].productId); item(o, "Range match: PKR " + std::to_string(hits[i].price), p ? p->name : hits[i].productId); }
    o.steps.push_back("Range search visited " + std::to_string(visited) + " of " + std::to_string(app.priceTree.count()) + " nodes");
    (void)ranged;
    stat(o, "nodes", app.priceTree.count()); stat(o, "height", app.priceTree.height()); stat(o, "rangeMatches", (long long)hits.size());
    stat(o, "minPrice", all.empty() ? 0 : all[0].price); stat(o, "maxPrice", all.empty() ? 0 : all[all.size() - 1].price);
}

static void doHash(AppContext& app, InsightOut& o, const std::string& pid) {
    std::string id = pid.empty() && app.products.count() ? app.products.getAt(0).id : pid;
    int comps = 0, idx = app.productIndex.find(id, &comps), bucket = app.productIndex.bucketOf(id);
    o.structure = "Hash Table"; o.description = "Finds a product by its ID without scanning the whole array.";
    o.steps.push_back("hash = (hash * 31 + character) % buckets, over every character of \"" + id + "\" -> bucket " + std::to_string(bucket));
    o.steps.push_back("Walk the chain stored in that bucket and compare keys");
    o.steps.push_back(idx >= 0 ? "Match found at array slot " + std::to_string(idx) : "No match in this bucket");
    std::vector<std::string> chain = app.productIndex.chainAt(bucket);
    for (size_t i = 0; i < chain.size(); i++) { const Product* p = findProductConst(app, chain[i]); item(o, "Bucket " + std::to_string(bucket) + " #" + std::to_string(i + 1), chain[i] + (p ? " - " + p->name : "")); }
    stat(o, "bucket", bucket); stat(o, "comparisons", comps); stat(o, "buckets", app.productIndex.bucketCount()); stat(o, "size", app.productIndex.size());
    statReal(o, "loadFactor", app.productIndex.loadFactor());
}

static void doGraph(AppContext& app, InsightOut& o, const std::string& pid) {
    std::string id = pid.empty() && app.products.count() ? app.products.getAt(0).id : pid;
    int src = app.productIndex.find(id);
    o.structure = "Graph"; o.description = "Related products are connected; breadth-first search finds the nearest ones.";
    o.steps.push_back("Start at " + id + " and visit direct neighbours first (distance 1)");
    o.steps.push_back("Then visit their neighbours (distance 2)");
    int d1 = 0, d2 = 0;
    if (src >= 0) {
        std::vector<int> nodes, dist;
        app.relatedGraph.bfs(src, 2, nodes, dist);
        for (size_t i = 0; i < nodes.size(); i++) {
            const Product& p = app.products.getAt(nodes[i]);
            std::string path = id + " -> " + p.id;
            if (dist[i] == 2) for (size_t k = 0; k < nodes.size(); k++) if (dist[k] == 1 && app.relatedGraph.hasEdge(nodes[k], nodes[i])) { path = id + " -> " + app.products.getAt(nodes[k]).id + " -> " + p.id; break; }
            item(o, p.name, "distance " + std::to_string(dist[i]) + ": " + path);
            if (dist[i] == 1) d1++; else d2++;
        }
    }
    stat(o, "distance1", d1); stat(o, "distance2", d2);
}

static void doSorting(AppContext& app, InsightOut& o, const Query& q) {
    std::string by = qget(q, "sortBy").empty() ? "price" : qget(q, "sortBy"), algo = qget(q, "algorithm").empty() ? "merge" : qget(q, "algorithm");
    SortRule rule; rule.byText = by == "name"; rule.ascending = by != "score";
    std::vector<SortItem> base;
    for (int i = 0; i < app.products.count(); i++) {
        const Product& p = app.products.getAt(i);
        SortItem s; s.index = i; s.number = by == "price" ? effectivePrice(p) : productScore(app, p); s.text = toLower(p.name);
        base.push_back(s);
    }
    o.structure = algo == "all" ? "All four sorting algorithms" : algo + " sort";
    o.description = "Orders the product list by " + by + " and counts the work done.";
    o.steps.push_back("Copy the product list, then sort the copy");
    o.steps.push_back("Count comparisons and moves; measure the time in microseconds");
    const char* names[4] = {"bubble", "insertion", "merge", "quick"};
    std::vector<SortItem> shown;
    for (int k = 0; k < 4; k++) {
        if (algo != "all" && algo != names[k]) continue;
        std::vector<SortItem> v = base; SortStats st = {0, 0};
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        runSortByName(names[k], v, rule, st);
        long long us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
        std::string pre = algo == "all" ? std::string(names[k]) + "." : "";
        if (algo != "all") statText(o, "algorithm", names[k]);
        stat(o, pre + "comparisons", st.comparisons); stat(o, pre + "moves", st.moves); stat(o, pre + "timeMicros", us);
        shown = v;
    }
    if (algo != "all" && shown.empty()) { o.steps.push_back("Unknown algorithm; use bubble, insertion, merge, quick or all"); }
    for (size_t i = 0; i < shown.size() && i < 10; i++) {
        const Product& p = app.products.getAt(shown[i].index);
        item(o, "#" + std::to_string(i + 1) + " " + p.name, by == "name" ? p.name : std::to_string(shown[i].number));
    }
}

static void doCounters(AppContext& app, InsightOut& o, const std::string& pid) {
    std::string id = pid.empty() && app.products.count() ? app.products.getAt(0).id : pid;
    const Product* p = findProductConst(app, id);
    o.structure = "Counters"; o.description = "Running totals that go up by one on every event (O(1) per update).";
    o.steps.push_back("A view, cart add or purchase happens");
    o.steps.push_back("The product counter and its category counter are increased");
    for (size_t i = 0; i < app.categories.size() && i < (size_t)MAX_CATEGORIES; i++) {
        const CategoryCounter& c = app.categoryCounters[i];
        item(o, app.categories[i].name, std::to_string(c.views) + " views, " + std::to_string(c.cartAdds) + " cart adds, " + std::to_string(c.purchases) + " purchases");
    }
    stat(o, "views", p ? p->views : 0); stat(o, "cartAdds", p ? p->cartAdds : 0); stat(o, "purchases", p ? p->purchases : 0);
}

Status writeInsight(AppContext& app, const Query& q, JsonWriter& w) {
    InsightOut o; o.section = qget(q, "section");
    std::string pid = qget(q, "productId"), sid = qget(q, "sessionId");
    if (!pid.empty() && !isValidIdFormat(pid)) return makeError("VALIDATION_ERROR", "Invalid productId.", "productId");
    if (o.section == "array") doArray(app, o);
    else if (o.section == "stack") doStack(app, o, sid);
    else if (o.section == "linkedlist") doList(app, o, sid);
    else if (o.section == "queue") doQueue(app, o);
    else if (o.section == "bst") doBst(app, o, q);
    else if (o.section == "hash") doHash(app, o, pid);
    else if (o.section == "graph") doGraph(app, o, pid);
    else if (o.section == "sorting") doSorting(app, o, q);
    else if (o.section == "counters") doCounters(app, o, pid);
    else return makeError("VALIDATION_ERROR", "Unknown section.", "section");
    w.beginObject(); w.kv("section", o.section); w.kv("structure", o.structure); w.kv("description", o.description);
    w.key("steps"); w.beginArray(); for (size_t i = 0; i < o.steps.size(); i++) w.str(o.steps[i]); w.endArray();
    w.key("items"); w.beginArray();
    for (size_t i = 0; i < o.items.size(); i++) { w.beginObject(); w.kv("label", o.items[i].first); w.kv("detail", o.items[i].second); w.endObject(); }
    w.endArray();
    w.key("stats"); w.beginObject(); for (size_t i = 0; i < o.stats.size(); i++) { w.key(o.stats[i].first); w.raw(o.stats[i].second); } w.endObject();
    w.key("options"); w.beginArray();
    for (size_t i = 0; i < o.options.size(); i++) { w.beginObject(); w.kv("value", o.options[i].first); w.kv("label", o.options[i].second); w.endObject(); }
    w.endArray();
    w.endObject();
    return okStatus();
}
