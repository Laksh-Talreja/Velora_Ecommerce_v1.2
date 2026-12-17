// hash_table.h - DSA #5: chained hash table, product ID -> array index.
// "The ID is turned into a drawer number. I open that one drawer instead of searching the room."
#ifndef VELORA_HASH_TABLE_H
#define VELORA_HASH_TABLE_H

#include <string>
#include <vector>

struct HashNode { std::string key; int index; HashNode* next; };

class ProductHashTable {
public:
    ProductHashTable();
    ~ProductHashTable();
    void insert(const std::string& key, int index);                  // O(1) average
    int find(const std::string& key, int* comparisons = 0) const;    // index or -1, O(1) average
    bool remove(const std::string& key);                             // O(1) average
    void clear();
    int bucketOf(const std::string& key) const;
    std::vector<std::string> chainAt(int bucket) const;              // keys stored in one bucket
    int bucketCount() const;
    int size() const;
    double loadFactor() const;
    int longestChain() const;
private:
    ProductHashTable(const ProductHashTable&);
    ProductHashTable& operator=(const ProductHashTable&);
    int hashKey(const std::string& key, int buckets) const;
    void rehash(int newBuckets);
    HashNode** buckets;
    int bucketTotal, items;
};

#endif
