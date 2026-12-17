// order_queue.cpp - linked queue implementation.
#include "order_queue.h"

OrderQueue::OrderQueue() : front(0), back(0), count(0) {}
OrderQueue::~OrderQueue() { clear(); }

// Adds an order ID at the back of the line.  O(1).
void OrderQueue::enqueue(const std::string& orderId) {
    QNode* node = new QNode;
    node->orderId = orderId; node->next = 0;
    if (back) back->next = node; else front = node;
    back = node;
    count++;
}

// Removes the order at the front of the line.  O(1).
bool OrderQueue::dequeue(std::string& orderIdOut) {
    if (!front) return false;
    QNode* old = front;
    orderIdOut = old->orderId;
    front = old->next;
    if (!front) back = 0;
    delete old;
    count--;
    return true;
}

// Looks at the front without removing it.  O(1).
bool OrderQueue::peek(std::string& orderIdOut) const {
    if (!front) return false;
    orderIdOut = front->orderId;
    return true;
}

// Removes an order from anywhere in the line (cancelled or confirmed out of turn).  O(n).
bool OrderQueue::removeById(const std::string& orderId) {
    QNode* prev = 0;
    for (QNode* n = front; n; prev = n, n = n->next) {
        if (n->orderId != orderId) continue;
        if (prev) prev->next = n->next; else front = n->next;
        if (n == back) back = prev;
        delete n;
        count--;
        return true;
    }
    return false;
}

bool OrderQueue::contains(const std::string& orderId) const {
    for (QNode* n = front; n; n = n->next) if (n->orderId == orderId) return true;
    return false;
}

bool OrderQueue::isEmpty() const { return count == 0; }
int OrderQueue::length() const { return count; }

// Copies the IDs from front to back.  O(n).
std::vector<std::string> OrderQueue::toVector() const {
    std::vector<std::string> out;
    for (QNode* n = front; n; n = n->next) out.push_back(n->orderId);
    return out;
}

void OrderQueue::clear() {
    std::string ignore;
    while (dequeue(ignore)) {}
}
