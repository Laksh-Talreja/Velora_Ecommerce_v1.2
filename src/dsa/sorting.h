// sorting.h - DSA #8: Bubble, Insertion, Merge and Quick Sort with comparison counters.
// All four sort an array of SortItem. Ties are broken by index so results are always identical.
#ifndef VELORA_SORTING_H
#define VELORA_SORTING_H

#include <string>
#include <vector>

struct SortItem { int index; long long number; std::string text; };
struct SortStats { long long comparisons; long long moves; };

// Which field to compare and in which direction.
struct SortRule { bool byText; bool ascending; };

void bubbleSort(SortItem* items, int n, SortRule rule, SortStats& stats);     // O(n^2), stops early
void insertionSort(SortItem* items, int n, SortRule rule, SortStats& stats);  // O(n^2), good for tiny lists
void mergeSort(SortItem* items, int n, SortRule rule, SortStats& stats);      // O(n log n), stable
void quickSort(SortItem* items, int n, SortRule rule, SortStats& stats);      // O(n log n) average

// Convenience wrappers on vectors. Merge Sort: catalog and admin tables. Quick Sort: rankings.
void mergeSortVector(std::vector<SortItem>& v, SortRule rule);
void quickSortVector(std::vector<SortItem>& v, SortRule rule);
void insertionSortVector(std::vector<SortItem>& v, SortRule rule);
// Runs the named algorithm ("bubble", "insertion", "merge", "quick"); returns false if unknown.
bool runSortByName(const std::string& name, std::vector<SortItem>& v, SortRule rule, SortStats& stats);

#endif
