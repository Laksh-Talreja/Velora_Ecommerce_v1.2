// price_bst.cpp - binary search tree implementation (recursive, beginner style).
#include "price_bst.h"

PriceBST::PriceBST() : root(0), total(0) {}
PriceBST::~PriceBST() { clear(); }

// Orders two keys: by price first, then by product ID so equal prices stay unique.
bool PriceBST::lessKey(int p1, const std::string& id1, int p2, const std::string& id2) {
    if (p1 != p2) return p1 < p2;
    return id1 < id2;
}

// Inserts a node: smaller keys go left, larger keys go right.  O(h).
BstNode* PriceBST::insertAt(BstNode* node, int price, const std::string& id) {
    if (!node) {
        BstNode* fresh = new BstNode;
        fresh->price = price; fresh->productId = id; fresh->left = 0; fresh->right = 0;
        total++;
        return fresh;
    }
    if (lessKey(price, id, node->price, node->productId)) node->left = insertAt(node->left, price, id);
    else if (lessKey(node->price, node->productId, price, id)) node->right = insertAt(node->right, price, id);
    return node;   // identical key: nothing to do
}

void PriceBST::insert(int price, const std::string& productId) { root = insertAt(root, price, productId); }

// Walks down one branch comparing keys.  O(h).
bool PriceBST::search(int price, const std::string& productId) const {
    BstNode* n = root;
    while (n) {
        if (lessKey(price, productId, n->price, n->productId)) n = n->left;
        else if (lessKey(n->price, n->productId, price, productId)) n = n->right;
        else return true;
    }
    return false;
}

// Removes a node. Three cases: leaf, one child, two children (use the in-order successor).  O(h).
BstNode* PriceBST::removeAt(BstNode* node, int price, const std::string& id, bool& removed) {
    if (!node) return 0;
    if (lessKey(price, id, node->price, node->productId)) { node->left = removeAt(node->left, price, id, removed); return node; }
    if (lessKey(node->price, node->productId, price, id)) { node->right = removeAt(node->right, price, id, removed); return node; }
    removed = true;
    if (!node->left) { BstNode* r = node->right; delete node; return r; }    // leaf or only right child
    if (!node->right) { BstNode* l = node->left; delete node; return l; }    // only left child
    BstNode* succ = node->right;                                             // two children
    while (succ->left) succ = succ->left;                                    // smallest key on the right
    node->price = succ->price; node->productId = succ->productId;
    bool again = false;
    node->right = removeAt(node->right, succ->price, succ->productId, again);
    return node;
}

bool PriceBST::remove(int price, const std::string& productId) {
    bool removed = false;
    root = removeAt(root, price, productId, removed);
    if (removed) total--;
    return removed;
}

// Left, node, right = ascending order.  O(n).
static void inorderWalk(const BstNode* n, std::vector<BstEntry>& out) {
    if (!n) return;
    inorderWalk(n->left, out);
    BstEntry e; e.price = n->price; e.productId = n->productId;
    out.push_back(e);
    inorderWalk(n->right, out);
}
void PriceBST::inorder(std::vector<BstEntry>& out) const { inorderWalk(root, out); }

// Right, node, left = descending order.  O(n).
static void reverseWalk(const BstNode* n, std::vector<BstEntry>& out) {
    if (!n) return;
    reverseWalk(n->right, out);
    BstEntry e; e.price = n->price; e.productId = n->productId;
    out.push_back(e);
    reverseWalk(n->left, out);
}
void PriceBST::reverseInorder(std::vector<BstEntry>& out) const { reverseWalk(root, out); }

// Visits only the subtrees that can hold prices in [lo, hi].
static void rangeWalk(const BstNode* n, int lo, int hi, std::vector<BstEntry>& out, int& visited) {
    if (!n) return;
    visited++;
    if (n->price >= lo) rangeWalk(n->left, lo, hi, out, visited);     // left may still hold matches
    if (n->price >= lo && n->price <= hi) {
        BstEntry e; e.price = n->price; e.productId = n->productId;
        out.push_back(e);
    }
    if (n->price <= hi) rangeWalk(n->right, lo, hi, out, visited);    // right may still hold matches
}
void PriceBST::rangeSearch(int minPrice, int maxPrice, std::vector<BstEntry>& out, int* nodesVisited) const {
    int visited = 0;
    rangeWalk(root, minPrice, maxPrice, out, visited);
    if (nodesVisited) *nodesVisited = visited;
}

static int heightOf(const BstNode* n) {
    if (!n) return 0;
    int l = heightOf(n->left), r = heightOf(n->right);
    return 1 + (l > r ? l : r);
}
int PriceBST::height() const { return heightOf(root); }
int PriceBST::count() const { return total; }

void PriceBST::destroy(BstNode* node) {
    if (!node) return;
    destroy(node->left);
    destroy(node->right);
    delete node;
}
void PriceBST::clear() { destroy(root); root = 0; total = 0; }
