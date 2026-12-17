// price_bst.h - DSA #6: binary search tree ordered by (effective price, product ID).
// "Cheaper goes left, dearer goes right. Reading left to right gives sorted prices."
// Known limit: the tree is not self-balancing (AVL trees would be future work).
#ifndef VELORA_PRICE_BST_H
#define VELORA_PRICE_BST_H

#include <string>
#include <vector>

struct BstNode { int price; std::string productId; BstNode* left; BstNode* right; };

struct BstEntry { int price; std::string productId; };

class PriceBST {
public:
    PriceBST();
    ~PriceBST();
    void insert(int price, const std::string& productId);      // O(h)
    bool search(int price, const std::string& productId) const; // O(h)
    bool remove(int price, const std::string& productId);       // O(h)
    void inorder(std::vector<BstEntry>& out) const;             // ascending, O(n)
    void reverseInorder(std::vector<BstEntry>& out) const;      // descending, O(n)
    // Range scan: skips subtrees that cannot contain matches.  O(h + k).
    void rangeSearch(int minPrice, int maxPrice, std::vector<BstEntry>& out, int* nodesVisited = 0) const;
    int height() const;
    int count() const;
    void clear();
private:
    PriceBST(const PriceBST&);
    PriceBST& operator=(const PriceBST&);
    static bool lessKey(int p1, const std::string& id1, int p2, const std::string& id2);
    BstNode* insertAt(BstNode* node, int price, const std::string& id);
    BstNode* removeAt(BstNode* node, int price, const std::string& id, bool& removed);
    void destroy(BstNode* node);
    BstNode* root;
    int total;
};

#endif
