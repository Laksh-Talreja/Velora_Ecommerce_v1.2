// MOCK ONLY: admin orders, customers, discounts, reviews, messages, content and settings.
import { daysAgo, dayKey } from "./db.js";
import { fail, check, notFound, paginate, matches, nextId, today } from "./helpers.js";
import { orderSummary } from "./accountRoutes.js";
import { discountStatus } from "./cartRoutes.js";
import { logStock } from "./adminRoutes.js";

const FLOW = { new: ["confirmed", "cancelled"], confirmed: ["processing", "cancelled"], processing: ["shipped", "cancelled"], shipped: ["delivered"], delivered: ["returned"], cancelled: [], returned: [] };
const newest = (a, b) => b.createdAt.localeCompare(a.createdAt);
const find = (list, id) => list.find((x) => x.id === id) || notFound();
const withAllowed = (o) => ({ ...o, allowedStatuses: FLOW[o.status] });
export const queue = (db) => db.orders.filter((o) => o.status === "new").sort((a, b) => a.createdAt.localeCompare(b.createdAt));

function moveStock(db, order, direction, reason) {
  const lines = order.items.map((item) => {
    const p = db.products.find((x) => x.id === item.productId);
    return { item, p, v: p?.variants.find((x) => x.id === item.variantId) };
  });
  if (direction < 0) {
    const short = lines.find((l) => !l.v || l.v.stock < l.item.quantity);
    if (short) fail("INSUFFICIENT_STOCK", `Can't confirm: only ${short.v?.stock || 0} unit of ${short.item.name} (${short.item.variantLabel}) is left.`);
  }
  lines.filter((l) => l.v).forEach((l) => { l.v.stock += direction * l.item.quantity; logStock(db, l.p, l.v, direction * l.item.quantity, reason, order.id, "System"); });
}

function setStatus(db, order, status, note = "") {
  if (!FLOW[order.status].includes(status)) fail("INVALID_STATUS_TRANSITION", "This status change isn't allowed.", null, 409);
  let message = `Order ${status}.`;
  if (status === "confirmed") { moveStock(db, order, -1, "Order confirmed"); message = "Order confirmed. Stock updated."; }
  if (status === "cancelled") {
    if (["confirmed", "processing"].includes(order.status)) { moveStock(db, order, 1, "Order cancelled"); message = "Order cancelled. Stock restored."; }
    today(db).cancelled++;
  }
  order.status = status;
  order.statusHistory.push({ status, at: daysAgo(0), note });
  return { order: withAllowed(order), message };
}

function listOrders({ db, query }) {
  const list = db.orders.filter((o) => matches(query.q, o.id, o.customer.name, o.customer.phone)
    && (!query.status || o.status === query.status)
    && (!query.from || dayKey(o.createdAt) >= query.from) && (!query.to || dayKey(o.createdAt) <= query.to)).sort(newest);
  return paginate(list.map(orderSummary), query);
}

function customerView(db, c) {
  const orders = db.orders.filter((o) => o.customer.id === c.id).sort(newest);
  const spent = orders.filter((o) => !["cancelled", "returned"].includes(o.status)).reduce((s, o) => s + o.total, 0);
  return { customer: { id: c.id, name: c.name, phone: c.phone, email: c.email, orderCount: orders.length, totalSpent: spent, lastOrderAt: orders[0]?.createdAt || null }, orders: orders.map(orderSummary) };
}

const publicDiscount = ({ active, ...d }) => ({ ...d, status: discountStatus({ ...d, active }) });

function saveDiscount(db, body, existing) {
  const name = String(body.name || "").trim(), code = String(body.code || "").trim();
  check(name.length >= 3 && name.length <= 40, "name", "Name must be 3 to 40 characters.");
  check(/^[A-Z0-9]{4,20}$/.test(code), "code", "Use 4 to 20 capital letters or numbers.");
  if (db.discounts.some((d) => d !== existing && d.code === code)) fail("DUPLICATE_CODE", "This code already exists.", "code", 409);
  check(["percent", "fixed"].includes(body.type), "type", "Choose a type.");
  check(Number.isInteger(body.value) && body.value >= 1 && (body.type !== "percent" || body.value <= 90), "value", body.type === "percent" ? "Percentage must be 1 to 90." : "Amount must be at least PKR 1.");
  check(body.startDate, "startDate", "Choose a start date.");
  check(body.endDate && body.endDate >= body.startDate, "endDate", "End date can't be before the start date.");
  const discount = existing || { id: nextId(db.discounts, "d"), usedCount: 0, active: true };
  Object.assign(discount, { name, code, type: body.type, value: body.value, minOrder: body.minOrder || 0, startDate: body.startDate, endDate: body.endDate, usageLimit: body.usageLimit || null, appliesTo: body.appliesTo || { all: true, categories: [] }, active: body.active ?? discount.active });
  if (!existing) db.discounts.push(discount);
  return { discount: publicDiscount(discount) };
}

const adminReview = (db, { customerId, ...r }) => ({ ...r, productName: db.products.find((p) => p.id === r.productId)?.name || "Deleted product" });

function getContent({ db }) {
  const c = db.content;
  return { ...c, featuredProductIds: db.products.filter((p) => p.isFeatured).map((p) => p.id) };
}

function saveContent({ db, params, body }) {
  const section = params[0];
  const c = db.content;
  if (section === "featured") {
    const ids = body.featuredProductIds || [];
    check(ids.length <= 8, "featuredProductIds", "Choose up to 8 products.");
    db.products.forEach((p) => { p.isFeatured = ids.includes(p.id); });
  } else if (["about", "faq", "shipping-returns"].includes(section)) {
    const rows = body.sections || [];
    check(rows.every((r) => r.heading?.trim() && r.text?.trim()), "sections", "Fill in both fields on every row.");
    c[section === "shipping-returns" ? "shippingReturns" : section] = rows;
  } else if (["announcement", "hero", "promo", "contact"].includes(section)) {
    if (section === "announcement") check(String(body.text || "").length <= 100, "text", "Keep it under 100 characters.");
    c[section] = { ...c[section], ...body };
  } else notFound();
  return { saved: true };
}

function settingsView(db) {
  return structuredClone(db.settings);
}

function saveSettings({ db, body }) {
  if (body.payments) check(body.payments.some((p) => p.enabled), "payments", "At least one payment method must stay on.");
  if (body.store) check(String(body.store.name || "").trim(), "store.name", "Enter the store name.");
  for (const key of ["store", "shipping", "inventory", "analytics"]) if (body[key]) Object.assign(db.settings[key], body[key]);
  if (body.payments) db.settings.payments = db.settings.payments.map((p) => ({ ...p, enabled: !!body.payments.find((x) => x.key === p.key)?.enabled }));
  if (body.store) Object.assign(db.content.contact, { address: body.store.address, phone: body.store.phone, email: body.store.email, hours: body.store.hours });
  return settingsView(db);
}

export const salesRoutes = [
  ["GET", /^\/admin\/orders$/, listOrders],
  ["GET", /^\/admin\/orders\/queue$/, ({ db }) => ({ count: queue(db).length, items: queue(db).map(orderSummary) })],
  ["POST", /^\/admin\/orders\/process-next$/, ({ db }) => {
    const order = queue(db)[0] || fail("QUEUE_EMPTY", "No orders waiting.");
    const result = setStatus(db, order, "confirmed", "Processed from the queue");
    return { order: result.order, message: `Order ${order.id} confirmed` };
  }],
  ["GET", /^\/admin\/orders\/([\w-]+)$/, ({ db, params }) => ({ order: withAllowed(find(db.orders, params[0])) })],
  ["POST", /^\/admin\/orders\/([\w-]+)\/status$/, ({ db, params, body }) => {
    const order = find(db.orders, params[0]);
    if (body.status === "returned") { check(body.note, "note", "Enter a reason."); }
    return setStatus(db, order, body.status, body.note);
  }],
  ["POST", /^\/admin\/orders\/([\w-]+)\/cancel$/, ({ db, params, body }) => {
    check(body.reason, "reason", "Choose a reason.");
    const order = find(db.orders, params[0]);
    const result = setStatus(db, order, "cancelled", [body.reason, body.note].filter(Boolean).join(" — "));
    order.cancelReason = body.reason;
    return result;
  }],
  ["GET", /^\/admin\/customers$/, ({ db, query }) => paginate(db.customers.filter((c) => matches(query.q, c.name, c.email, c.phone)).map((c) => customerView(db, c).customer), query)],
  ["GET", /^\/admin\/customers\/([\w-]+)$/, ({ db, params }) => customerView(db, find(db.customers, params[0]))],
  ["GET", /^\/admin\/discounts$/, ({ db }) => ({ items: db.discounts.map(publicDiscount) })],
  ["POST", /^\/admin\/discounts$/, ({ db, body }) => saveDiscount(db, body)],
  ["PUT", /^\/admin\/discounts\/([\w-]+)$/, ({ db, params, body }) => saveDiscount(db, body, find(db.discounts, params[0]))],
  ["POST", /^\/admin\/discounts\/([\w-]+)\/toggle$/, ({ db, params }) => { const d = find(db.discounts, params[0]); d.active = !d.active; return { discount: publicDiscount(d) }; }],
  ["DELETE", /^\/admin\/discounts\/([\w-]+)$/, ({ db, params }) => { db.discounts.splice(db.discounts.indexOf(find(db.discounts, params[0])), 1); return { deleted: true }; }],
  ["GET", /^\/admin\/reviews$/, ({ db, query }) => {
    const list = db.reviews.map((r) => adminReview(db, r)).filter((r) => matches(query.q, r.productName) && (!query.status || r.visible === (query.status === "visible")) && (!query.rating || r.rating === Number(query.rating))).sort(newest);
    return paginate(list, query);
  }],
  ["POST", /^\/admin\/reviews\/([\w-]+)\/visibility$/, ({ db, params, body }) => { const r = find(db.reviews, params[0]); r.visible = !!body.visible; return { review: adminReview(db, r) }; }],
  ["DELETE", /^\/admin\/reviews\/([\w-]+)$/, ({ db, params }) => { db.reviews.splice(db.reviews.indexOf(find(db.reviews, params[0])), 1); return { deleted: true }; }],
  ["GET", /^\/admin\/messages$/, ({ db, query }) => ({ ...paginate(db.messages.filter((m) => query.status !== "unread" || !m.read).sort(newest), query), unread: db.messages.filter((m) => !m.read).length })],
  ["POST", /^\/admin\/messages\/([\w-]+)\/read$/, ({ db, params, body }) => { const m = find(db.messages, params[0]); m.read = !!body.read; return { message: m }; }],
  ["DELETE", /^\/admin\/messages\/([\w-]+)$/, ({ db, params }) => { db.messages.splice(db.messages.indexOf(find(db.messages, params[0])), 1); return { deleted: true }; }],
  ["GET", /^\/admin\/content$/, getContent],
  ["PUT", /^\/admin\/content\/([\w-]+)$/, saveContent],
  ["GET", /^\/admin\/settings$/, ({ db }) => settingsView(db)],
  ["PUT", /^\/admin\/settings$/, saveSettings]
];
