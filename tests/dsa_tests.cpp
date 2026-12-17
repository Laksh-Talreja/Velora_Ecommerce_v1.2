// dsa_tests.cpp - unit tests for every data structure, sort and the SHA-256 vectors.
// Build target: dsa_tests. Run it in the viva to show each structure working.
#include <cstdio>
#include "../src/types.h"
#include "../src/dsa/product_array.h"
#include "../src/dsa/cart_list.h"
#include "../src/dsa/action_stack.h"
#include "../src/dsa/order_queue.h"
#include "../src/dsa/hash_table.h"
#include "../src/dsa/price_bst.h"
#include "../src/dsa/product_graph.h"
#include "../src/dsa/sorting.h"
#include "../src/infra/security.h"
#include "../src/infra/crypto.h"
#include "../src/infra/utils.h"

static int passed = 0, failed = 0;

// Records one check.
static void expect(const char* name, bool ok) {
    if (ok) passed++; else failed++;
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", name);
}

static void testArray() {
    std::printf("Array (ProductArray)\n");
    ProductArray a;
    for (int i = 0; i < 9; i++) { Product p; initProduct(p); p.id = "p00" + std::to_string(i); a.add(p); }
    expect("size 9, capacity doubled 8 -> 16, one resize", a.count() == 9 && a.capacity() == 16 && a.resizes() == 1);
    a.removeAt(0);
    expect("removeAt shifts items left", a.count() == 8 && a.getAt(0).id == "p001");
    for (int i = 0; i < 9; i++) { Product p; initProduct(p); a.add(p); }
    expect("grows again to 32", a.capacity() == 32 && a.resizes() == 2);
}

static void testLinkedList() {
    std::printf("Linked list (CartList)\n");
    CartList c;
    c.addOrMerge("p1", "p1-a", 1, "t"); c.addOrMerge("p2", "p2-a", 2, "t"); c.addOrMerge("p3", "p3-a", 1, "t");
    expect("three nodes in order", c.length() == 3 && c.toVector()[1].productId == "p2");
    c.addOrMerge("p2", "p2-a", 3, "t");
    expect("same product+variant merges quantities", c.length() == 3 && c.find("p2", "p2-a")->quantity == 5);
    expect("remove middle node re-links", c.removeNode("p2", "p2-a") && c.length() == 2 && c.toVector()[1].productId == "p3");
    expect("remove first node", c.removeNode("p1", "p1-a") && c.toVector()[0].productId == "p3");
    expect("remove missing node is false", !c.removeNode("zz", "zz"));
    CartList d; d.copyFrom(c); c.clear();
    expect("copyFrom is a deep copy", d.length() == 1 && c.isEmpty());
}

static void testStack() {
    std::printf("Stack (ActionStack)\n");
    ActionStack s; CartList c, back; std::string label;
    // Real usage: push a snapshot BEFORE every change.
    s.push("Added A", c); c.addOrMerge("A", "A-1", 1, "t");
    s.push("Added B", c); c.addOrMerge("B", "B-1", 1, "t");
    s.push("Removed A", c); c.removeNode("A", "A-1");
    expect("peek shows newest label", s.peekLabel(label) && label == "Removed A");
    expect("pop returns newest first (LIFO)", s.pop(back, label) && label == "Removed A" && back.length() == 2);
    expect("second pop", s.pop(back, label) && label == "Added B" && back.length() == 1);
    expect("third pop empties the stack", s.pop(back, label) && back.isEmpty() && s.isEmpty());
    expect("pop on empty is false", !s.pop(back, label));
    for (int i = 0; i < 13; i++) s.push("x" + std::to_string(i), c);
    expect("limit of 10 drops the oldest", s.size() == 10 && s.labelsTopFirst()[9] == "x3");
}

static void testQueue() {
    std::printf("Queue (OrderQueue)\n");
    OrderQueue q; std::string id;
    q.enqueue("ORD-1"); q.enqueue("ORD-2"); q.enqueue("ORD-3");
    expect("peek is the front", q.peek(id) && id == "ORD-1");
    expect("dequeue is FIFO", q.dequeue(id) && id == "ORD-1" && q.length() == 2);
    expect("removeById from the middle", q.removeById("ORD-2") && q.toVector().size() == 1);
    q.enqueue("ORD-4");
    expect("removeById of the back keeps enqueue working", q.removeById("ORD-4") && q.length() == 1);
    q.enqueue("ORD-5");
    expect("order preserved", q.toVector()[0] == "ORD-3" && q.toVector()[1] == "ORD-5");
}

static void testHash() {
    std::printf("Hash table (ProductHashTable)\n");
    ProductHashTable h; int comps = 0;
    for (int i = 0; i < 200; i++) h.insert("p" + std::to_string(1000 + i), i);
    expect("find returns the index", h.find("p1042", &comps) == 42 && comps >= 1);
    expect("missing key is -1", h.find("nope") == -1);
    expect("rehash kept load factor <= 0.75", h.loadFactor() <= 0.75 && h.bucketCount() > 64);
    expect("remove works", h.remove("p1042") && h.find("p1042") == -1 && h.size() == 199);
    h.insert("p1000", 7);
    expect("insert same key updates the index", h.find("p1000") == 7 && h.size() == 199);
}

static void testBst() {
    std::printf("Binary search tree (PriceBST)\n");
    PriceBST t;
    int prices[] = {500, 300, 800, 300, 100, 900, 600};
    for (int i = 0; i < 7; i++) t.insert(prices[i], "p" + std::to_string(i));
    std::vector<BstEntry> v; t.inorder(v);
    bool sorted = true;
    for (size_t i = 1; i < v.size(); i++) if (v[i - 1].price > v[i].price) sorted = false;
    expect("in-order is ascending, equal prices kept", sorted && t.count() == 7);
    std::vector<BstEntry> r; t.reverseInorder(r);
    expect("reverse in-order is descending", r[0].price == 900 && r[6].price == 100);
    std::vector<BstEntry> range; int visited = 0;
    t.rangeSearch(300, 600, range, &visited);
    expect("range search finds 300,300,500,600", range.size() == 4 && visited < 7 + 1);
    expect("height is small", t.height() >= 3 && t.height() <= 5);
    expect("remove leaf", t.remove(100, "p4") && t.count() == 6);
    expect("remove node with two children", t.remove(500, "p0") && t.count() == 5 && !t.search(500, "p0"));
    std::vector<BstEntry> after; t.inorder(after);
    bool ok = true;
    for (size_t i = 1; i < after.size(); i++) if (after[i - 1].price > after[i].price) ok = false;
    expect("tree still ordered after removals", ok);
}

static void testGraph() {
    std::printf("Graph (ProductGraph + BFS)\n");
    ProductGraph g; g.reset(6);
    g.addEdge(0, 1); g.addEdge(1, 2); g.addEdge(2, 3); g.addEdge(0, 4);
    expect("duplicates and self links are refused", !g.addEdge(1, 0) && !g.addEdge(2, 2) && g.edgeCount() == 4);
    std::vector<int> nodes, dist;
    g.bfs(0, 2, nodes, dist);
    bool ok = nodes.size() == 3;   // 1, 4 at distance 1; 2 at distance 2 (3 is distance 3, node 5 unreachable)
    for (size_t i = 0; i < nodes.size(); i++) if ((nodes[i] == 2) != (dist[i] == 2)) ok = false;
    expect("BFS depth 2 visits 1, 4 (distance 1) and 2 (distance 2)", ok);
    expect("nearer nodes come first", dist[0] == 1 && dist[1] == 1 && dist[2] == 2);
}

// Builds 40 items with a pseudo-random number so every sort has real work.
static std::vector<SortItem> sampleItems() {
    std::vector<SortItem> v;
    unsigned int seed = 12345;
    for (int i = 0; i < 40; i++) {
        seed = seed * 1103515245u + 12345u;
        SortItem s; s.index = i; s.number = (long long)((seed >> 16) % 20); s.text = "n" + std::to_string((seed >> 8) % 15);
        v.push_back(s);
    }
    return v;
}

static bool sameOrder(const std::vector<SortItem>& a, const std::vector<SortItem>& b) {
    for (size_t i = 0; i < a.size(); i++) if (a[i].index != b[i].index) return false;
    return true;
}

static void testSorting() {
    std::printf("Sorting (Bubble, Insertion, Merge, Quick)\n");
    const char* names[4] = {"bubble", "insertion", "merge", "quick"};
    SortRule rules[4] = {{false, true}, {false, false}, {true, true}, {true, false}};
    for (int r = 0; r < 4; r++) {
        std::vector<SortItem> results[4]; SortStats st[4];
        for (int k = 0; k < 4; k++) { results[k] = sampleItems(); runSortByName(names[k], results[k], rules[r], st[k]); }
        bool agree = sameOrder(results[0], results[1]) && sameOrder(results[1], results[2]) && sameOrder(results[2], results[3]);
        char label[80];
        std::snprintf(label, sizeof label, "all four sorts agree (%s, %s)", rules[r].byText ? "text" : "number", rules[r].ascending ? "asc" : "desc");
        expect(label, agree);
        if (r == 0) expect("Bubble makes more comparisons than Merge and Quick", st[0].comparisons > st[2].comparisons && st[0].comparisons > st[3].comparisons);
    }
    std::vector<SortItem> v = sampleItems(); SortStats s;
    runSortByName("merge", v, rules[0], s);
    bool asc = true;
    for (size_t i = 1; i < v.size(); i++) if (v[i - 1].number > v[i].number) asc = false;
    expect("result is actually ascending", asc);
    std::vector<SortItem> empty; SortStats z;
    expect("empty list is fine, unknown name is rejected", runSortByName("quick", empty, rules[0], z) && !runSortByName("zzz", v, rules[0], z));
}

static void testSecurityVectors() {
    std::printf("SHA-256 test vectors and passwords\n");
    expect("sha256(\"\")", sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    expect("sha256(\"abc\")", sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    expect("full crypto self test (HMAC, PBKDF2, random)", runCryptoSelfTest());
    {   // AES-128 (FIPS-197 appendix C.1) and base64 (RFC 4648) known answers, used by the Easypaisa request hash
        unsigned char k[16], in[16], out[16]; size_t n = 0;
        hexToBytes("000102030405060708090a0b0c0d0e0f", k, 16, n); hexToBytes("00112233445566778899aabbccddeeff", in, 16, n);
        aes128EncryptBlock(k, in, out);
        expect("AES-128 FIPS-197 known answer", bytesToHex(out, 16) == "69c4e0d86a7b0430d8cdb78070b4c55a");
        std::string c; aes128EcbEncrypt("0123456789abcdef", "hello", c);
        expect("AES-128-ECB pads to one 16-byte block", c.size() == 16);
        expect("base64 known answers", base64Encode("foobar") == "Zm9vYmFy" && base64Encode("fooba") == "Zm9vYmE=" && base64Encode("fo") == "Zm8=");
        expect("variant ids are filename-safe", makeVariantId("p1", "Black / M").find('/') == std::string::npos && makeVariantId("p1", "Black / M").find(' ') == std::string::npos);
    }
}

static void testTimeHelpers() {
    std::printf("Time and validators\n");
    long long e = 0;
    expect("ISO round trip", isoToEpoch("2026-12-02T10:30:00Z", e) && epochToIso(e) == "2026-12-02T10:30:00Z");
    expect("local date uses the offset (UTC+5)", isoToLocalDate("2026-12-02T20:30:00Z", 300) == "2026-12-03");
    expect("addDays crosses a month", addDays("2026-12-30", 3) == "2027-01-02");
    expect("makeNextId", makeNextId("p", std::vector<std::string>(1, "p024"), 3) == "p025");
    std::string phone;
    expect("phone +92 converts to 03", normalisePkPhone("+92 300-1234567", phone) && phone == "03001234567");
    expect("email rules", isValidEmail("a@b.co") && !isValidEmail("a@b") && !isValidEmail("a b@c.com"));
    expect("password rules", isStrongPassword("velora123") && !isStrongPassword("short1") && !isStrongPassword("allletters"));
}

int main() {
    testArray(); testLinkedList(); testStack(); testQueue(); testHash(); testBst(); testGraph(); testSorting();
    testSecurityVectors(); testTimeHelpers();
    std::printf("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
