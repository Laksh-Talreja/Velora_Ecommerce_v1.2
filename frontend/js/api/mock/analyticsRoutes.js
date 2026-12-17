// MOCK ONLY: dashboard, analytics reports, CSV export and DSA Insight.
import { dayKey } from "./db.js";
import { fail, view, stats, score, finalPrice } from "./helpers.js";
import { orderSummary } from "./accountRoutes.js";
import { cartOf, buildCart } from "./cartRoutes.js";
import { inventoryRows } from "./adminRoutes.js";
import { queue } from "./salesRoutes.js";

function rangeOf(query) {
  const now = new Date(), start = new Date();
  if (query.range === "week") start.setDate(now.getDate() - ((now.getDay() + 6) % 7));
  if (query.range === "month") start.setDate(1);
  if (!query.range && !query.from) start.setDate(now.getDate() - 29);
  const from = query.from || dayKey(start), to = query.to || dayKey(now);
  return { from, to };
}

function seriesIn(db, { from, to }) {
  return db.analytics.series.filter((r) => r.date >= from && r.date <= to).sort((a, b) => a.date.localeCompare(b.date));
}
const total = (rows, key) => rows.reduce((s, r) => s + r[key], 0);
const pct = (a, b) => (b ? Math.round((a / b) * 1000) / 10 : null);

/** Per-product numbers, scaled to the length of the chosen range (the mock stores 30-day totals). */
function productRows(db, range) {
  const share = Math.min(1, seriesIn(db, range).length / 30);
  return db.products.map((p) => {
    const s = stats(db, p.id), v = view(db, p), scale = (n) => Math.round(n * share);
    return { productId: p.id, name: p.name, category: v.categoryName, categoryId: p.category, views: scale(s.views), cartAdds: scale(s.cartAdds), purchases: scale(s.purchases), revenue: scale(s.revenue), stock: v.totalStock, score: Math.round(score(db, p.id) * share) };
  });
}
function categoryRows(db, rows) {
  return db.categories.map((c) => {
    const list = rows.filter((r) => r.categoryId === c.id);
    const row = { category: c.name, views: total(list, "views"), cartAdds: total(list, "cartAdds"), purchases: total(list, "purchases"), sales: total(list, "revenue") };
    return { ...row, interactions: row.views + row.cartAdds + row.purchases };
  });
}
function interest(db, rows) {
  const { highViewsMin: minViews, lowConversionPct: maxConversionPct } = db.settings.analytics;
  const list = rows.filter((r) => r.views >= minViews && pct(r.purchases, r.views) < maxConversionPct).sort((a, b) => b.views - a.views)
    .map((r) => ({ ...r, conversionPct: pct(r.purchases, r.views), hint: r.cartAdds > r.purchases * 3 ? "Added to bags but rarely bought — check price or delivery cost" : "Viewed a lot — improve photos and description" }));
  return { thresholds: { minViews, maxConversionPct }, rows: list };
}
const best = (rows, key, label) => { const r = [...rows].sort((a, b) => b[key] - a[key])[0]; return r && { productId: r.productId, name: r.name, [label]: r[key] }; };

function dashboard({ db, query }) {
  const range = rangeOf(query), series = seriesIn(db, range), rows = productRows(db, range), inventory = inventoryRows(db);
  const count = (status) => db.orders.filter((o) => o.status === status).length;
  return {
    range,
    cards: {
      sales: total(series, "sales"), orders: total(series, "orders"), pending: count("new"), completed: count("delivered"), cancelled: count("cancelled"),
      products: db.products.length, lowStock: inventory.filter((r) => r.stockStatus === "low_stock").length, outOfStock: inventory.filter((r) => r.stockStatus === "out_of_stock").length,
      mostViewed: best(rows, "views", "views"), mostPurchased: best(rows, "purchases", "units")
    },
    salesSeries: series.map((r) => ({ date: r.date, total: r.sales })),
    topProducts: [...rows].sort((a, b) => b.purchases - a.purchases).slice(0, 5).filter((r) => r.purchases).map(({ productId, name, purchases }) => ({ productId, name, purchases })),
    categoryInterest: categoryRows(db, rows).map(({ category, views, cartAdds, purchases }) => ({ category, views, cartAdds, purchases })),
    recentOrders: [...db.orders].sort((a, b) => b.createdAt.localeCompare(a.createdAt)).slice(0, 5).map(orderSummary),
    lowStockItems: inventory.filter((r) => r.stockStatus !== "in_stock").sort((a, b) => a.stock - b.stock).slice(0, 5),
    highInterestLowSales: interest(db, rows).rows.slice(0, 3)
  };
}

const abandonedList = (db) => db.analytics.abandoned.filter((a) => a.marked);
const REPORTS = {
  sales(db, range) {
    const series = seriesIn(db, range), sales = total(series, "sales"), orders = total(series, "orders");
    return { totals: { sales, orders, avgOrderValue: orders ? Math.round(sales / orders) : 0, cancelled: total(series, "cancelled") }, series: series.map(({ date, orders: n, sales: s }) => ({ date, orders: n, sales: s })) };
  },
  products(db, range) {
    const rows = productRows(db, range).sort((a, b) => b.score - a.score);
    return { mostViewed: best(rows, "views", "views"), mostPurchased: best(rows, "purchases", "units"), rows, lowSales: [...rows].sort((a, b) => a.purchases - b.purchases).slice(0, 5) };
  },
  activity(db, range) {
    const series = seriesIn(db, range);
    return { totals: { views: total(series, "views"), cartAdds: total(series, "cartAdds"), purchases: total(series, "purchases"), abandonedCarts: abandonedList(db).length }, series: series.map(({ date, views, cartAdds, purchases }) => ({ date, views, cartAdds, purchases })), abandoned: abandonedList(db) };
  },
  conversion(db, range) {
    const series = seriesIn(db, range);
    const o = { views: total(series, "views"), cartAdds: total(series, "cartAdds"), purchases: total(series, "purchases"), abandoned: abandonedList(db).length };
    return {
      overall: { ...o, viewToPurchasePct: pct(o.purchases, o.views), cartToPurchasePct: pct(o.purchases, o.cartAdds), abandonmentPct: pct(o.abandoned, o.cartAdds) },
      rows: productRows(db, range).map((r) => ({ productId: r.productId, name: r.name, views: r.views, cartAdds: r.cartAdds, purchases: r.purchases, viewToPurchasePct: pct(r.purchases, r.views), cartToPurchasePct: pct(r.purchases, r.cartAdds) }))
    };
  },
  categories(db, range) {
    const rows = categoryRows(db, productRows(db, range));
    return { trendingCategory: [...rows].sort((a, b) => b.interactions - a.interactions)[0]?.category || null, rows };
  },
  "high-interest-low-sales": (db, range) => interest(db, productRows(db, range))
};

function toCsv(rows) {
  if (!rows.length) return "No data\n";
  const keys = Object.keys(rows[0]).filter((k) => k !== "categoryId");
  const cell = (v) => { let s = String(v ?? ""); if (/^[=+\-@]/.test(s) && isNaN(Number(s))) s = "'" + s; return `"${s.replace(/"/g, '""')}"`; };
  return [keys.join(","), ...rows.map((r) => keys.map((k) => cell(r[k])).join(","))].join("\n") + "\n";
}

function exportReport({ db, query }) {
  const name = query.report === "interest" ? "high-interest-low-sales" : query.report;
  const report = (REPORTS[name] || fail("VALIDATION_ERROR", "Unknown report.", "report", 400))(db, rangeOf(query));
  return { csv: toCsv(report.rows || report.series) };
}

function insight({ db, query }) {
  const owners = Object.keys(db.carts).filter((k) => db.carts[k].items.length || db.carts[k].undo.length);
  const options = owners.map((o) => ({ value: o, label: o.startsWith("s_") ? `Guest ${o.slice(0, 10)}…` : `Account ${o}` }));
  const owner = query.sessionId || owners[0];
  const products = db.products;
  const product = products.find((p) => p.id === (query.productId || "p002"));
  const name = (id) => products.find((p) => p.id === id)?.name || id;
  const base = (structure, description, steps, items, statsMap, extra = {}) => ({ section: query.section, structure, description, steps, items, stats: statsMap, ...extra });
  const pick = (list) => list.map((p) => ({ label: p.name, detail: `PKR ${finalPrice(p).toLocaleString("en-PK")}` }));
  switch (query.section) {
    case "array": {
      let capacity = 4, doubled = 0;
      while (capacity < products.length) { capacity *= 2; doubled++; }
      return base("Dynamic Array", "Stores every product in one growable block.", ["Allocate a small array", "When full, create one twice as large", "Copy the products across"], products.slice(0, 10).map((p, i) => ({ label: `[${i}] ${p.id}`, detail: p.name })), { size: products.length, capacity, timesDoubled: doubled });
    }
    case "stack": {
      const undo = owner ? [...cartOf(db, owner).undo].reverse() : [];
      return base("Stack", "Undo history for the cart (last in, first out).", ["Each cart change is pushed", "Undo pops the top entry", "The saved cart state is restored"], undo.map((u, i) => ({ label: u.label, detail: i === 0 ? "top" : "" })), { depth: undo.length }, { options });
    }
    case "linkedlist": {
      const items = owner ? buildCart(db, owner).items : [];
      return base("Linked List", "Cart items, one node per product variant.", ["Start at the head node", "Follow next pointers", "Add or unlink nodes as the cart changes"], items.map((i) => ({ label: i.name, detail: `${i.variantLabel} × ${i.quantity}` })), { nodes: items.length }, { options });
    }
    case "queue": {
      const list = queue(db);
      return base("Queue", "New orders are processed first-come, first-served.", ["New orders join the back", "Process Next Order removes the front", "That order becomes Confirmed"], list.map((o) => ({ label: o.id, detail: o.customer.name })), { waiting: list.length });
    }
    case "bst": {
      const sorted = [...products].sort((a, b) => finalPrice(a) - finalPrice(b));
      const min = Number(query.min) || 0, max = Number(query.max) || Infinity;
      const found = sorted.filter((p) => finalPrice(p) >= min && finalPrice(p) <= max);
      return base("Binary Search Tree", "Keeps products ordered by price for range searches.", ["Insert each product by price", "In-order traversal gives sorted prices", "Range search skips branches outside the limits"], pick(found), { nodes: sorted.length, height: Math.ceil(Math.log2(sorted.length + 1)) + 2, matches: found.length });
    }
    case "hash": {
      const hash = (id) => [...id].reduce((h, c) => (h * 31 + c.charCodeAt(0)) % 53, 0);
      const id = query.productId || "p002", bucket = hash(id);
      const chain = products.filter((p) => hash(p.id) === bucket);
      const at = chain.findIndex((p) => p.id === id);
      return base("Hash Table", "Finds a product by its ID almost instantly.", [`Hash "${id}" to bucket ${bucket}`, "Walk the chain in that bucket", at >= 0 ? "Match found" : "No match"], chain.map((p) => ({ label: p.id, detail: p.name })), { bucket, comparisons: at >= 0 ? at + 1 : chain.length, loadFactor: (products.length / 53).toFixed(2) });
    }
    case "graph": {
      const first = product?.relatedIds || [];
      const second = [...new Set(first.flatMap((id) => products.find((p) => p.id === id)?.relatedIds || []))].filter((id) => id !== product.id && !first.includes(id));
      const items = [...first.map((id) => ({ label: name(id), detail: `distance 1 · ${product.id} — ${id}` })), ...second.map((id) => ({ label: name(id), detail: `distance 2 · via ${first.find((f) => products.find((p) => p.id === f).relatedIds.includes(id))}` }))];
      return base("Graph", "Related products power Complete the Look.", ["Start at the chosen product", "Visit direct neighbours (breadth-first)", "Then visit their neighbours"], items, { distance1: first.length, distance2: second.length });
    }
    case "sorting": {
      const field = query.sortBy || "price";
      const value = (p) => (field === "name" ? p.name : field === "score" ? score(db, p.id) : finalPrice(p));
      const sorted = [...products].sort((a, b) => (value(a) > value(b) ? 1 : -1));
      const n = products.length, nlog = Math.round(n * Math.log2(n));
      const figures = { bubble: [(n * (n - 1)) / 2, 130, 42], insertion: [150, 140, 21], merge: [nlog - 20, 112, 15], quick: [nlog, 70, 11] };
      const chosen = query.algorithm || "merge";
      const names = chosen === "all" ? Object.keys(figures) : [chosen];
      const info = {};
      names.forEach((a) => { info[`${a} comparisons`] = figures[a][0]; info[`${a} moves`] = figures[a][1]; info[`${a} time (µs)`] = figures[a][2]; });
      return base(chosen === "all" ? "All algorithms" : `${chosen[0].toUpperCase()}${chosen.slice(1)} sort`, `Orders products by ${field}.`, ["Copy the product list", "Sort the copy", "Count comparisons and moves", "Demo figures: the C++ backend reports real ones"], sorted.slice(0, 10).map((p) => ({ label: p.name, detail: String(value(p)) })), info);
    }
    default: {
      const s = stats(db, product.id);
      const cats = categoryRows(db, productRows(db, rangeOf({})));
      return base("Counters", "Running totals updated on every event.", ["A view, cart add or purchase happens", "The matching counter increases", "Category totals are updated"], cats.map((c) => ({ label: c.category, detail: `${c.interactions} interactions` })), { product: product.name, views: s.views, cartAdds: s.cartAdds, purchases: s.purchases });
    }
  }
}

export const analyticsRoutes = [
  ["GET", /^\/admin\/dashboard$/, dashboard],
  ["GET", /^\/admin\/analytics\/([\w-]+)$/, ({ db, params, query }) => (REPORTS[params[0]] || fail("NOT_FOUND", "Unknown report.", null, 404))(db, rangeOf(query))],
  ["POST", /^\/admin\/analytics\/check-abandoned$/, ({ db }) => {
    const limit = Date.now() - db.settings.analytics.abandonedMinutes * 60000;
    const fresh = db.analytics.abandoned.filter((a) => !a.marked && new Date(a.lastActivityAt) < limit);
    fresh.forEach((a) => { a.marked = true; });
    return { marked: fresh.length };
  }],
  ["GET", /^\/admin\/reports\/export$/, exportReport],
  ["GET", /^\/admin\/dsa\/insight$/, insight]
];
