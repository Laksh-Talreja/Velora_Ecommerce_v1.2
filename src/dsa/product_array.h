// product_array.h - DSA #1: growable array of Product records.
// "When the shelf is full, I build a shelf twice as big and move everything over."
#ifndef VELORA_PRODUCT_ARRAY_H
#define VELORA_PRODUCT_ARRAY_H

#include "../types.h"

class ProductArray {
public:
    ProductArray();
    ~ProductArray();
    void add(const Product& p);      // O(1) average (O(n) when it doubles)
    void removeAt(int i);            // O(n): shifts later items one place left
    Product& getAt(int i);           // O(1)
    const Product& getAt(int i) const;
    int count() const;
    int capacity() const;
    int resizes() const;             // how many times the array doubled
    void clear();
private:
    ProductArray(const ProductArray&);              // not copyable
    ProductArray& operator=(const ProductArray&);
    Product* data;
    int size, cap, resizeCount;
};

#endif
