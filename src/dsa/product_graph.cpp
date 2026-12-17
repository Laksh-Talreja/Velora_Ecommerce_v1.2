// product_graph.cpp - adjacency list graph and breadth-first search.
#include "product_graph.h"

ProductGraph::ProductGraph() : heads(0), nodes(0), edges(0) {}
ProductGraph::~ProductGraph() { freeAll(); }

// Deletes every edge chain and the head array.
void ProductGraph::freeAll() {
    for (int i = 0; i < nodes; i++) {
        GraphEdge* e = heads[i];
        while (e) { GraphEdge* next = e->next; delete e; e = next; }
    }
    delete[] heads;
    heads = 0; nodes = 0; edges = 0;
}

// Starts again with n empty nodes.
void ProductGraph::reset(int nodeCount) {
    freeAll();
    nodes = nodeCount;
    heads = new GraphEdge*[nodes > 0 ? nodes : 1];
    for (int i = 0; i < nodes; i++) heads[i] = 0;
}

bool ProductGraph::hasEdge(int a, int b) const {
    if (a < 0 || a >= nodes) return false;
    for (GraphEdge* e = heads[a]; e; e = e->next) if (e->to == b) return true;
    return false;
}

// Adds one arrow from -> to at the front of the chain.
void ProductGraph::addOneWay(int from, int to) {
    GraphEdge* e = new GraphEdge;
    e->to = to; e->next = heads[from];
    heads[from] = e;
}

// Adds an undirected link (two arrows). Ignores self-links and duplicates.
bool ProductGraph::addEdge(int a, int b) {
    if (a == b || a < 0 || b < 0 || a >= nodes || b >= nodes) return false;
    if (hasEdge(a, b)) return false;
    addOneWay(a, b);
    addOneWay(b, a);
    edges++;
    return true;
}

std::vector<int> ProductGraph::neighbors(int a) const {
    std::vector<int> out;
    if (a < 0 || a >= nodes) return out;
    for (GraphEdge* e = heads[a]; e; e = e->next) out.push_back(e->to);
    return out;
}

// Breadth-first search with a plain array queue and a visited[] array.
// Products closer to the start are always listed first.  O(V + E).
void ProductGraph::bfs(int start, int maxDepth, std::vector<int>& outNodes, std::vector<int>& outDistances) const {
    if (start < 0 || start >= nodes) return;
    int* queue = new int[nodes];
    int* dist = new int[nodes];
    bool* visited = new bool[nodes];
    for (int i = 0; i < nodes; i++) visited[i] = false;
    int headIdx = 0, tailIdx = 0;
    queue[tailIdx++] = start; visited[start] = true; dist[start] = 0;
    while (headIdx < tailIdx) {
        int cur = queue[headIdx++];
        if (cur != start) { outNodes.push_back(cur); outDistances.push_back(dist[cur]); }
        if (dist[cur] >= maxDepth) continue;
        for (GraphEdge* e = heads[cur]; e; e = e->next) {
            if (visited[e->to]) continue;
            visited[e->to] = true;
            dist[e->to] = dist[cur] + 1;
            queue[tailIdx++] = e->to;
        }
    }
    delete[] queue; delete[] dist; delete[] visited;
}

int ProductGraph::nodeCount() const { return nodes; }
int ProductGraph::edgeCount() const { return edges; }
