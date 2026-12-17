// product_array.cpp - growable array implementation.
#include "product_array.h"

ProductArray::ProductArray() : data(new Product[8]), size(0), cap(8), resizeCount(0) {}

ProductArray::~ProductArray() { delete[] data; }

// Adds a product at the end. If the array is full, allocate double the space,
// copy every product across, delete the old block, then store the new one.  O(1) average.
void ProductArray::add(const Product& p) {
    if (size == cap) {
        Product* bigger = new Product[cap * 2];
        for (int i = 0; i < size; i++) bigger[i] = data[i];   // copy every product
        delete[] data;
        data = bigger;
        cap *= 2;
        resizeCount++;
    }
    data[size++] = p;
}

// Removes item i and shifts every later item one place to the left.  O(n).
void ProductArray::removeAt(int i) {
    if (i < 0 || i >= size) return;
    for (int k = i; k < size - 1; k++) data[k] = data[k + 1];
    size--;
}

// Direct access by index.  O(1).
Product& ProductArray::getAt(int i) { return data[i]; }
const Product& ProductArray::getAt(int i) const { return data[i]; }

int ProductArray::count() const { return size; }
int ProductArray::capacity() const { return cap; }
int ProductArray::resizes() const { return resizeCount; }

// Forgets every product but keeps the memory.
void ProductArray::clear() { size = 0; }
