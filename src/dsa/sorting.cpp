// sorting.cpp - four hand-written sorting algorithms.
#include "sorting.h"

// Returns true when a must come before b. Every call counts as one comparison.
static bool before(const SortItem& a, const SortItem& b, SortRule rule, SortStats& stats) {
    stats.comparisons++;
    if (rule.byText) {
        if (a.text != b.text) return rule.ascending ? (a.text < b.text) : (a.text > b.text);
    } else {
        if (a.number != b.number) return rule.ascending ? (a.number < b.number) : (a.number > b.number);
    }
    return a.index < b.index;   // tie-break: always by index, ascending
}

// Bubble Sort: repeatedly swap neighbours that are out of order; stop when a pass makes no swap.
void bubbleSort(SortItem* items, int n, SortRule rule, SortStats& stats) {
    for (int pass = 0; pass < n - 1; pass++) {
        bool swapped = false;
        for (int i = 0; i < n - 1 - pass; i++) {
            if (before(items[i + 1], items[i], rule, stats)) {
                SortItem tmp = items[i]; items[i] = items[i + 1]; items[i + 1] = tmp;
                stats.moves += 3;
                swapped = true;
            }
        }
        if (!swapped) break;
    }
}

// Insertion Sort: take each item and slide it left into its place among the sorted part.
void insertionSort(SortItem* items, int n, SortRule rule, SortStats& stats) {
    for (int i = 1; i < n; i++) {
        SortItem key = items[i];
        int j = i - 1;
        while (j >= 0 && before(key, items[j], rule, stats)) {
            items[j + 1] = items[j];
            stats.moves++;
            j--;
        }
        items[j + 1] = key;
        stats.moves++;
    }
}

// Merges two sorted halves [lo, mid) and [mid, hi) using a temporary array.
static void mergeHalves(SortItem* items, SortItem* temp, int lo, int mid, int hi, SortRule rule, SortStats& stats) {
    int i = lo, j = mid, k = lo;
    while (i < mid && j < hi) {
        if (before(items[j], items[i], rule, stats)) temp[k++] = items[j++];
        else temp[k++] = items[i++];
        stats.moves++;
    }
    while (i < mid) { temp[k++] = items[i++]; stats.moves++; }
    while (j < hi) { temp[k++] = items[j++]; stats.moves++; }
    for (k = lo; k < hi; k++) items[k] = temp[k];
}

// Merge Sort: split in halves, sort each half, merge them.
static void mergeRecurse(SortItem* items, SortItem* temp, int lo, int hi, SortRule rule, SortStats& stats) {
    if (hi - lo < 2) return;
    int mid = lo + (hi - lo) / 2;
    mergeRecurse(items, temp, lo, mid, rule, stats);
    mergeRecurse(items, temp, mid, hi, rule, stats);
    mergeHalves(items, temp, lo, mid, hi, rule, stats);
}

void mergeSort(SortItem* items, int n, SortRule rule, SortStats& stats) {
    if (n < 2) return;
    SortItem* temp = new SortItem[n];
    mergeRecurse(items, temp, 0, n, rule, stats);
    delete[] temp;
}

// Quick Sort: pick the middle item as pivot, partition around it, recurse on both sides.
static void quickRecurse(SortItem* items, int lo, int hi, SortRule rule, SortStats& stats) {
    if (lo >= hi) return;
    SortItem pivot = items[lo + (hi - lo) / 2];
    int i = lo, j = hi;
    while (i <= j) {
        while (before(items[i], pivot, rule, stats)) i++;
        while (before(pivot, items[j], rule, stats)) j--;
        if (i <= j) {
            SortItem tmp = items[i]; items[i] = items[j]; items[j] = tmp;
            stats.moves += 3;
            i++; j--;
        }
    }
    quickRecurse(items, lo, j, rule, stats);
    quickRecurse(items, i, hi, rule, stats);
}

void quickSort(SortItem* items, int n, SortRule rule, SortStats& stats) {
    if (n < 2) return;
    quickRecurse(items, 0, n - 1, rule, stats);
}

static SortStats zeroStats() { SortStats s; s.comparisons = 0; s.moves = 0; return s; }

void mergeSortVector(std::vector<SortItem>& v, SortRule rule) {
    SortStats s = zeroStats();
    if (!v.empty()) mergeSort(&v[0], (int)v.size(), rule, s);
}
void quickSortVector(std::vector<SortItem>& v, SortRule rule) {
    SortStats s = zeroStats();
    if (!v.empty()) quickSort(&v[0], (int)v.size(), rule, s);
}
void insertionSortVector(std::vector<SortItem>& v, SortRule rule) {
    SortStats s = zeroStats();
    if (!v.empty()) insertionSort(&v[0], (int)v.size(), rule, s);
}

// Picks an algorithm by name (used by DSA Insight).
bool runSortByName(const std::string& name, std::vector<SortItem>& v, SortRule rule, SortStats& stats) {
    stats.comparisons = 0; stats.moves = 0;
    if (v.empty()) return name == "bubble" || name == "insertion" || name == "merge" || name == "quick";
    int n = (int)v.size();
    if (name == "bubble") bubbleSort(&v[0], n, rule, stats);
    else if (name == "insertion") insertionSort(&v[0], n, rule, stats);
    else if (name == "merge") mergeSort(&v[0], n, rule, stats);
    else if (name == "quick") quickSort(&v[0], n, rule, stats);
    else return false;
    return true;
}
