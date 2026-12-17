// hash_table.cpp - separate chaining hash table.
#include "hash_table.h"

ProductHashTable::ProductHashTable() : buckets(new HashNode*[64]), bucketTotal(64), items(0) {
    for (int i = 0; i < bucketTotal; i++) buckets[i] = 0;
}

ProductHashTable::~ProductHashTable() { clear(); delete[] buckets; }

// Hash function: h = (h * 31 + character) % bucketCount for every character.
int ProductHashTable::hashKey(const std::string& key, int count) const {
    long long h = 0;
    for (size_t i = 0; i < key.size(); i++) h = (h * 31 + (unsigned char)key[i]) % count;
    return (int)h;
}

// Adds (key -> index). A key already present just gets its index updated.
// When items / buckets > 0.75 the bucket count doubles and everything is re-inserted.
void ProductHashTable::insert(const std::string& key, int index) {
    int b = hashKey(key, bucketTotal);
    for (HashNode* n = buckets[b]; n; n = n->next)
        if (n->key == key) { n->index = index; return; }
    HashNode* node = new HashNode;
    node->key = key; node->index = index; node->next = buckets[b];
    buckets[b] = node;
    items++;
    if ((double)items / bucketTotal > 0.75) rehash(bucketTotal * 2);
}

// Looks in ONE bucket only and counts the comparisons made.  O(1) average.
int ProductHashTable::find(const std::string& key, int* comparisons) const {
    int steps = 0;
    int b = hashKey(key, bucketTotal);
    for (HashNode* n = buckets[b]; n; n = n->next) {
        steps++;
        if (n->key == key) { if (comparisons) *comparisons = steps; return n->index; }
    }
    if (comparisons) *comparisons = steps;
    return -1;
}

// Removes a key from its chain.  O(1) average.
bool ProductHashTable::remove(const std::string& key) {
    int b = hashKey(key, bucketTotal);
    HashNode* prev = 0;
    for (HashNode* n = buckets[b]; n; prev = n, n = n->next) {
        if (n->key != key) continue;
        if (prev) prev->next = n->next; else buckets[b] = n->next;
        delete n;
        items--;
        return true;
    }
    return false;
}

// Builds a bigger bucket array and moves every node into it.  O(n).
void ProductHashTable::rehash(int newBuckets) {
    HashNode** fresh = new HashNode*[newBuckets];
    for (int i = 0; i < newBuckets; i++) fresh[i] = 0;
    for (int i = 0; i < bucketTotal; i++) {
        HashNode* n = buckets[i];
        while (n) {
            HashNode* next = n->next;
            int b = hashKey(n->key, newBuckets);
            n->next = fresh[b];
            fresh[b] = n;
            n = next;
        }
    }
    delete[] buckets;
    buckets = fresh;
    bucketTotal = newBuckets;
}

// Deletes every node (the bucket array stays).
void ProductHashTable::clear() {
    for (int i = 0; i < bucketTotal; i++) {
        HashNode* n = buckets[i];
        while (n) { HashNode* next = n->next; delete n; n = next; }
        buckets[i] = 0;
    }
    items = 0;
}

int ProductHashTable::bucketOf(const std::string& key) const { return hashKey(key, bucketTotal); }

std::vector<std::string> ProductHashTable::chainAt(int bucket) const {
    std::vector<std::string> out;
    if (bucket < 0 || bucket >= bucketTotal) return out;
    for (HashNode* n = buckets[bucket]; n; n = n->next) out.push_back(n->key);
    return out;
}

int ProductHashTable::bucketCount() const { return bucketTotal; }
int ProductHashTable::size() const { return items; }
double ProductHashTable::loadFactor() const { return (double)items / bucketTotal; }

int ProductHashTable::longestChain() const {
    int longest = 0;
    for (int i = 0; i < bucketTotal; i++) {
        int len = 0;
        for (HashNode* n = buckets[i]; n; n = n->next) len++;
        if (len > longest) longest = len;
    }
    return longest;
}
