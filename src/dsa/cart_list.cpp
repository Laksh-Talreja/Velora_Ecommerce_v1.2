// cart_list.cpp - linked list implementation.
#include "cart_list.h"

CartList::CartList() : head(0), count(0) {}

CartList::~CartList() { clear(); }

// Walks the list; if the same product+variant exists, adds to its quantity,
// otherwise appends a new node at the tail.  O(n).
CartNode* CartList::addOrMerge(const std::string& productId, const std::string& variantId, int quantity, const std::string& addedAt) {
    CartNode* found = find(productId, variantId);
    if (found) { found->quantity += quantity; return found; }
    CartNode* node = new CartNode;
    node->productId = productId; node->variantId = variantId;
    node->addedAt = addedAt; node->quantity = quantity; node->next = 0;
    if (!head) head = node;
    else {
        CartNode* tail = head;
        while (tail->next) tail = tail->next;   // walk to the last node
        tail->next = node;
    }
    count++;
    return node;
}

// Finds a node by product and variant.  O(n).
CartNode* CartList::find(const std::string& productId, const std::string& variantId) const {
    for (CartNode* n = head; n; n = n->next)
        if (n->productId == productId && n->variantId == variantId) return n;
    return 0;
}

// Changes the quantity of one line.  O(n).
bool CartList::setQuantity(const std::string& productId, const std::string& variantId, int quantity) {
    CartNode* n = find(productId, variantId);
    if (!n) return false;
    n->quantity = quantity;
    return true;
}

// Unlinks one node. Two cases: the first node (move head) or a middle/last node
// (make the previous node's arrow skip it).  O(n).
bool CartList::removeNode(const std::string& productId, const std::string& variantId) {
    CartNode* prev = 0;
    for (CartNode* n = head; n; prev = n, n = n->next) {
        if (n->productId != productId || n->variantId != variantId) continue;
        if (!prev) head = n->next;          // first node
        else prev->next = n->next;          // middle or last node: re-link
        delete n;
        count--;
        return true;
    }
    return false;
}

// Deletes every node.  O(n).
void CartList::clear() {
    while (head) {
        CartNode* next = head->next;
        delete head;
        head = next;
    }
    count = 0;
}

// Replaces this list with a deep copy of another list (used by the Undo stack).  O(n).
void CartList::copyFrom(const CartList& other) {
    if (&other == this) return;
    clear();
    CartNode* tail = 0;
    for (CartNode* n = other.head; n; n = n->next) {
        CartNode* copy = new CartNode;
        copy->productId = n->productId; copy->variantId = n->variantId;
        copy->addedAt = n->addedAt; copy->quantity = n->quantity; copy->next = 0;
        if (!tail) head = copy; else tail->next = copy;
        tail = copy;
        count++;
    }
}

// Copies the nodes into a vector, in list order.  O(n).
std::vector<CartLine> CartList::toVector() const {
    std::vector<CartLine> out;
    for (CartNode* n = head; n; n = n->next) {
        CartLine line;
        line.productId = n->productId; line.variantId = n->variantId;
        line.addedAt = n->addedAt; line.quantity = n->quantity;
        out.push_back(line);
    }
    return out;
}

int CartList::length() const { return count; }
bool CartList::isEmpty() const { return count == 0; }
