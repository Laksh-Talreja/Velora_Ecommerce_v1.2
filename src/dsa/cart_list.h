// cart_list.h - DSA #2: singly linked list of cart lines.
// "Each item holds an arrow to the next item. Removing one means making the previous arrow skip it."
#ifndef VELORA_CART_LIST_H
#define VELORA_CART_LIST_H

#include <string>
#include <vector>

struct CartNode {
    std::string productId, variantId, addedAt;
    int quantity;
    CartNode* next;
};

// A plain copy of one line (used for JSON and saving).
struct CartLine { std::string productId, variantId, addedAt; int quantity; };

class CartList {
public:
    CartList();
    ~CartList();
    CartNode* addOrMerge(const std::string& productId, const std::string& variantId, int quantity, const std::string& addedAt); // O(n)
    CartNode* find(const std::string& productId, const std::string& variantId) const;   // O(n)
    bool setQuantity(const std::string& productId, const std::string& variantId, int quantity); // O(n)
    bool removeNode(const std::string& productId, const std::string& variantId);        // O(n)
    void clear();                                    // O(n)
    void copyFrom(const CartList& other);            // deep copy, O(n)
    std::vector<CartLine> toVector() const;          // O(n)
    int length() const;
    bool isEmpty() const;
private:
    CartList(const CartList&);
    CartList& operator=(const CartList&);
    CartNode* head;
    int count;
};

#endif
