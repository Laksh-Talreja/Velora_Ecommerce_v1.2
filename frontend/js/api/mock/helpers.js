// MOCK ONLY: shared helpers for the mock route handlers.
export class MockError extends Error {
  constructor(code, message, field = null, status = 422) { super(message); Object.assign(this, { code, field, status }); }
}
export const fail = (...args) => { throw new MockError(...args); };
export const invalid = (field, message) => fail("VALIDATION_ERROR", message, field, 400);
export const notFound = (message = "We couldn't find what you were looking for.") => fail("NOT_FOUND", message, null, 404);

export function check(condition, field, message) { if (!condition) invalid(field, message); }
export function needCustomer(ctx) { if (!ctx.customer) fail("LOGIN_REQUIRED", "Please log in to continue.", null, 401); return ctx.customer; }

export function nextId(list, prefix, width = 3) {
  const max = list.reduce((m, item) => Math.max(m, Number(String(item.id).replace(/\D/g, "")) || 0), 0);
  return prefix + String(max + 1).padStart(width, "0");
}

export function paginate(items, query, size = 10) {
  const pageSize = Number(query.pageSize) || size;
  const total = items.length;
  const totalPages = Math.max(1, Math.ceil(total / pageSize));
  const page = Math.min(Math.max(1, Number(query.page) || 1), totalPages);
  return { items: items.slice((page - 1) * pageSize, page * pageSize), page, pageSize, total, totalPages };
}

export const matches = (q, ...values) => !q || values.some((v) => String(v).toLowerCase().includes(String(q).toLowerCase().trim()));
export const finalPrice = (p) => p.salePrice || p.price;

export function ratingSummary(db, productId) {
  const list = db.reviews.filter((r) => r.productId === productId && r.visible);
  const distribution = { 1: 0, 2: 0, 3: 0, 4: 0, 5: 0 };
  list.forEach((r) => distribution[r.rating]++);
  const average = list.length ? Math.round((list.reduce((s, r) => s + r.rating, 0) / list.length) * 10) / 10 : 0;
  return { average, count: list.length, distribution };
}

/** Adds the computed fields to a stored product. */
export function view(db, p) {
  const low = db.settings.inventory.lowStockThreshold;
  const totalStock = p.variants.reduce((sum, v) => sum + v.stock, 0);
  const rating = ratingSummary(db, p.id);
  return {
    ...p,
    categoryName: db.categories.find((c) => c.id === p.category)?.name || p.category,
    discountPercent: p.salePrice ? Math.round((1 - p.salePrice / p.price) * 100) : 0,
    totalStock,
    stockStatus: totalStock === 0 ? "out_of_stock" : totalStock <= low ? "low_stock" : "in_stock",
    ratingAvg: rating.average,
    ratingCount: rating.count
  };
}

export const isLive = (db, p) => p.status === "active" && db.categories.some((c) => c.id === p.category && c.active);
export const liveProducts = (db) => db.products.filter((p) => isLive(db, p));
export const findProduct = (db, id) => db.products.find((p) => p.id === id) || notFound("This product isn't available.");

export function stats(db, id) {
  return (db.analytics.products[id] ||= { views: 0, cartAdds: 0, purchases: 0, revenue: 0 });
}
export function today(db) {
  const key = new Date().toLocaleDateString("en-CA");
  let row = db.analytics.series.find((r) => r.date === key);
  if (!row) db.analytics.series.push((row = { date: key, orders: 0, cancelled: 0, sales: 0, views: 0, cartAdds: 0, purchases: 0 }));
  return row;
}
export function score(db, id) {
  const w = db.settings.analytics.weights, s = stats(db, id);
  return s.views * w.view + s.cartAdds * w.cartAdd + s.purchases * w.purchase;
}
