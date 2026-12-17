# Where each DSA is used (for the viva)

| DSA | File | Used for | Complexity |
|---|---|---|---|
| Dynamic array (vector-style, doubles when full) | `dsa/product_array.*` | the product catalog | access O(1), add O(1) amortized, insert/remove O(n) |
| Singly linked list | `dsa/cart_list.*` | each owner's cart lines | add/find/remove O(n), n <= ~20 |
| Stack (LIFO) | `dsa/action_stack.*` | cart **Undo** (snapshot pushed *before* each change, limit 10) | push/pop O(1) |
| Queue (FIFO) | `dsa/order_queue.*` | new orders processed oldest-first (`peek -> confirm -> dequeue`) | enqueue/dequeue O(1) |
| Hash table (chaining) | `dsa/hash_table.*` | product id -> array index | average O(1) |
| Binary search tree | `dsa/price_bst.*` | price-range filter and price sorts | O(log n) search, O(log n + k) range |
| Graph + BFS | `dsa/product_graph.*` | related products, "Complete the Look", "You may also like" | O(V+E) |
| Sorting | `dsa/sorting.*` | Merge (catalog, lists) O(n log n); Quick (rankings) avg O(n log n); Insertion (tiny lists) O(n^2); Bubble (demo) | |
| Linear search with ranking | `managers/product_manager.cpp` | product search/suggest | O(n) |

Admin -> **DSA Insight** shows each structure's real contents and runs the sorting algorithms with comparison counts and timings.
Flow of one request: `http_server -> api handler -> manager -> DSA -> file_store (CSV)`.
