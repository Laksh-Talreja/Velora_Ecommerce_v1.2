// action_stack.cpp - stack implementation (array of up to 10 snapshots).
#include "action_stack.h"

ActionStack::ActionStack() : top(0) {
    for (int i = 0; i < UNDO_LIMIT; i++) items[i].items = 0;
}

ActionStack::~ActionStack() { clear(); }

// Saves a deep copy of the cart BEFORE a change. When the stack is full, the
// oldest snapshot is dropped and the others shift down.  O(1) plus the copy.
void ActionStack::push(const std::string& label, const CartList& cart) {
    if (top == UNDO_LIMIT) {
        delete items[0].items;                       // drop the oldest
        for (int i = 1; i < UNDO_LIMIT; i++) items[i - 1] = items[i];
        top--;
        items[top].items = 0;
    }
    items[top].label = label;
    items[top].items = new CartList();
    items[top].items->copyFrom(cart);
    top++;
}

// Removes the newest snapshot and copies it back into the cart.  O(1) plus the copy.
bool ActionStack::pop(CartList& restoreInto, std::string& labelOut) {
    if (top == 0) return false;
    top--;
    restoreInto.copyFrom(*items[top].items);
    labelOut = items[top].label;
    delete items[top].items;
    items[top].items = 0;
    return true;
}

// Reads the label of the newest snapshot without removing it.  O(1).
bool ActionStack::peekLabel(std::string& labelOut) const {
    if (top == 0) return false;
    labelOut = items[top - 1].label;
    return true;
}

bool ActionStack::isEmpty() const { return top == 0; }
int ActionStack::size() const { return top; }

// Deletes every snapshot.
void ActionStack::clear() {
    for (int i = 0; i < top; i++) { delete items[i].items; items[i].items = 0; }
    top = 0;
}

// Labels from the top of the pile to the bottom (for DSA Insight).
std::vector<std::string> ActionStack::labelsTopFirst() const {
    std::vector<std::string> out;
    for (int i = top - 1; i >= 0; i--) out.push_back(items[i].label);
    return out;
}
