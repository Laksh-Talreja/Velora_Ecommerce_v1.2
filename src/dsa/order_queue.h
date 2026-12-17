// order_queue.h - DSA #4: linked FIFO queue of waiting order IDs.
// "A shop line: the first customer to arrive is served first."
#ifndef VELORA_ORDER_QUEUE_H
#define VELORA_ORDER_QUEUE_H

#include <string>
#include <vector>

struct QNode { std::string orderId; QNode* next; };

class OrderQueue {
public:
    OrderQueue();
    ~OrderQueue();
    void enqueue(const std::string& orderId);          // O(1): add at the back
    bool dequeue(std::string& orderIdOut);             // O(1): remove from the front
    bool peek(std::string& orderIdOut) const;          // O(1)
    bool removeById(const std::string& orderId);       // O(n): order cancelled out of turn
    bool contains(const std::string& orderId) const;   // O(n)
    bool isEmpty() const;
    int length() const;
    std::vector<std::string> toVector() const;         // front to back
    void clear();
private:
    OrderQueue(const OrderQueue&);
    OrderQueue& operator=(const OrderQueue&);
    QNode* front;
    QNode* back;
    int count;
};

#endif
