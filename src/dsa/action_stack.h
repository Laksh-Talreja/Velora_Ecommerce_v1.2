// action_stack.h - DSA #3: stack of cart snapshots (Undo).
// "Like a pile of plates: Undo always takes the top plate, the last thing you did."
#ifndef VELORA_ACTION_STACK_H
#define VELORA_ACTION_STACK_H

#include <string>
#include <vector>
#include "cart_list.h"

const int UNDO_LIMIT = 10;

struct CartSnapshot { std::string label; CartList* items; };

class ActionStack {
public:
    ActionStack();
    ~ActionStack();
    void push(const std::string& label, const CartList& cart);  // O(1) (O(n) copy of the cart)
    bool pop(CartList& restoreInto, std::string& labelOut);     // O(1)
    bool peekLabel(std::string& labelOut) const;                // O(1)
    bool isEmpty() const;
    int size() const;
    void clear();
    std::vector<std::string> labelsTopFirst() const;
private:
    ActionStack(const ActionStack&);
    ActionStack& operator=(const ActionStack&);
    CartSnapshot items[UNDO_LIMIT];
    int top;   // number of snapshots stored; the newest is items[top-1]
};

#endif
