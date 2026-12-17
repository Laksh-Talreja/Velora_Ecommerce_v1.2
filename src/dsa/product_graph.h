// product_graph.h - DSA #7: undirected graph (adjacency list) of related products, with BFS.
// "Products are dots, 'goes with' links are lines. From one dot I visit its neighbours,
//  then the neighbours' neighbours."  Nodes are product-array indexes.
#ifndef VELORA_PRODUCT_GRAPH_H
#define VELORA_PRODUCT_GRAPH_H

#include <vector>

struct GraphEdge { int to; GraphEdge* next; };

class ProductGraph {
public:
    ProductGraph();
    ~ProductGraph();
    void reset(int nodeCount);                    // empty graph with n nodes
    bool addEdge(int a, int b);                   // two-way, no duplicates, no self-links; O(degree)
    bool hasEdge(int a, int b) const;
    std::vector<int> neighbors(int a) const;      // O(degree)
    // Breadth-first search. Fills outNodes / outDistances (start itself is excluded).  O(V + E).
    void bfs(int start, int maxDepth, std::vector<int>& outNodes, std::vector<int>& outDistances) const;
    int nodeCount() const;
    int edgeCount() const;
private:
    ProductGraph(const ProductGraph&);
    ProductGraph& operator=(const ProductGraph&);
    void addOneWay(int from, int to);
    void freeAll();
    GraphEdge** heads;
    int nodes, edges;
};

#endif
