// MOCK ONLY: summary, customer accounts, customer orders, contact and newsletter.
import { daysAgo } from "./db.js";
import { fail, check, notFound, needCustomer, paginate, nextId, stats, today } from "./helpers.js";
import { buildCart, cartOf, compareData } from "./cartRoutes.js";
import { startChallenge, useChallenge, guard } from "./authRoutes.js";

const EMAIL = /^[^\s@]+@[^\s@]+\.[^\s@]{2,}$/;
const PHONE = /^(03\d{9}|\+923\d{9})$/;
const publicCustomer = ({ id, name, email, phone }) => ({ id, name, email, phone });

function startSession(ctx, customer) {
  const { db, headers } = ctx;
  const guest = headers["X-Session-Id"];
  if (guest) { // merge the guest cart, compare list and history into the account
    const from = cartOf(db, guest), to = cartOf(db, customer.id);
    from.items.forEach((line) => {
      const same = to.items.find((i) => i.variantId === line.variantId);
      if (same) same.quantity = Math.min(10, same.quantity + line.quantity); else to.items.push(line);
    });
    to.discount ||= from.discount;
    if (db.compare[guest]?.length) db.compare[customer.id] = db.compare[guest];
    if (db.recent[guest]?.length) db.recent[customer.id] = db.recent[guest];
    delete db.carts[guest]; delete db.compare[guest]; delete db.recent[guest];
  }
  return { token: "mock_c_" + customer.id, expiresAt: daysAgo(-7), customer: publicCustomer(customer), cart: buildCart(db, customer.id) };
}

function register(ctx) {
  const { db, body } = ctx;
  const name = String(body.name || "").trim(), email = String(body.email || "").trim().toLowerCase(), phone = String(body.phone || "").replace(/[\s-]/g, "");
  check(name.length >= 2 && name.length <= 60, "name", "Please enter your full name.");
  check(EMAIL.test(email), "email", "Enter a valid email address.");
  check(PHONE.test(phone), "phone", "Enter a valid mobile number, like 0300 1234567.");
  check(/^(?=.*[A-Za-z])(?=.*\d).{8,}$/.test(body.password || ""), "password", "Use at least 8 characters with a letter and a number.");
  if (db.customers.some((c) => c.email === email)) fail("EMAIL_TAKEN", "An account with this email already exists.", "email", 409);
  // The mock keeps the password only so login can be tested. The real backend stores a hash.
  // The account is created only after the verification code is confirmed.
  return startChallenge(db, { email, phone, newCustomer: { name, email, phone, password: body.password } });
}

function verifyOtp(ctx) {
  const { db, body } = ctx;
  const done = useChallenge(db, body.challengeId, body.code);
  let customer = db.customers.find((c) => c.id === done.customerId);
  if (done.newCustomer) {
    if (db.customers.some((c) => c.email === done.email)) fail("EMAIL_TAKEN", "An account with this email already exists.", null, 409);
    customer = { id: nextId(db.customers, "c"), ...done.newCustomer };
    db.customers.push(customer);
  }
  return startSession(ctx, customer);
}

function login(ctx) {
  const email = String(ctx.body.email || "").trim().toLowerCase();
  const customer = ctx.db.customers.find((c) => c.email === email && c.password === ctx.body.password);
  const attempt = guard(ctx.db, email);
  if (!customer) { attempt.wrong(); fail("INVALID_CREDENTIALS", "Email or password is incorrect.", null, 401); }
  attempt.right();
  return startChallenge(ctx.db, { customerId: customer.id, email: customer.email, phone: customer.phone });
}

export const orderSummary = (o) => ({
  id: o.id, createdAt: o.createdAt, customerName: o.customer.name, itemCount: o.items.reduce((s, i) => s + i.quantity, 0),
  total: o.total, status: o.status, paymentMethod: o.paymentMethod, paymentStatus: o.paymentStatus, canCancel: o.status === "new"
});

const findOwn = (ctx) => {
  const customer = needCustomer(ctx);
  return ctx.db.orders.find((o) => o.id === ctx.params[0] && o.customer.id === customer.id) || notFound("Order not found.");
};

function createOrder(ctx) {
  const { db, body, owner } = ctx;
  const account = needCustomer(ctx);
  const c = body.customer || {}, a = body.address || {};
  check(String(c.name || "").trim().length >= 2, "customer.name", "Please enter your full name.");
  check(PHONE.test(String(c.phone || "").replace(/[\s-]/g, "")), "customer.phone", "Enter a valid mobile number, like 0300 1234567.");
  check(EMAIL.test(c.email || ""), "customer.email", "Enter a valid email address.");
  check(String(a.city || "").trim(), "address.city", "Please enter your city.");
  check(String(a.line || "").trim().length >= 10, "address.line", "Please enter your full delivery address.");
  check(db.settings.payments.some((p) => p.key === body.paymentMethod && p.enabled), "paymentMethod", "Choose an available payment method.");
  const cart = buildCart(db, owner);
  if (!cart.items.length) fail("CART_EMPTY", "Your bag is empty.");
  if (cart.hasIssues) fail("INSUFFICIENT_STOCK", "Some items are no longer available.");
  const now = daysAgo(0);
  const order = {
    id: "ORD-" + (db.orders.reduce((m, o) => Math.max(m, Number(o.id.slice(4))), 1000) + 1),
    createdAt: now, status: "new",
    customer: { id: account.id, name: c.name.trim(), phone: c.phone, email: account.email },
    address: { line: a.line.trim(), city: a.city.trim(), postalCode: a.postalCode || "", note: a.note || "" },
    items: cart.items.map(({ productId, variantId, name, variantLabel, image, unitPrice, quantity, lineTotal }) => ({ productId, variantId, name, variantLabel, image, unitPrice, quantity, lineTotal })),
    subtotal: cart.subtotal, discountAmount: cart.discount?.amount || 0, discountCode: cart.discount?.code || null, shipping: cart.shipping, total: cart.total,
    paymentMethod: body.paymentMethod, paymentProvider: body.paymentMethod === "wallet_demo" ? body.paymentProvider || "easypaisa" : null,
    paymentStatus: body.paymentMethod === "cod" ? "pay_on_delivery" : "paid_demo",
    statusHistory: [{ status: "new", at: now, note: "Order placed" }], cancelReason: null, estimatedDelivery: db.settings.shipping.estimatedDelivery
  };
  db.orders.push(order);
  const used = db.discounts.find((d) => d.code === order.discountCode);
  if (used) used.usedCount++;
  order.items.forEach((i) => { const s = stats(db, i.productId); s.purchases += i.quantity; s.revenue += i.lineTotal; });
  const day = today(db);
  day.orders++; day.sales += order.total; day.purchases += cart.itemCount;
  db.carts[owner] = { items: [], undo: [], discount: null };
  return { order: { ...order, canCancel: true } };
}

export const accountRoutes = [
  ["GET", /^\/summary$/, ({ db, owner, customer }) => ({
    cartCount: buildCart(db, owner).itemCount, wishlistIds: customer ? db.wishlists[customer.id] || [] : [],
    compareIds: compareData(db, owner).compareIds, customer: customer ? { id: customer.id, name: customer.name } : null
  })],
  ["POST", /^\/auth\/register$/, register],
  ["POST", /^\/auth\/login$/, login],
  ["POST", /^\/auth\/otp\/verify$/, verifyOtp],
  ["POST", /^\/auth\/logout$/, () => ({ loggedOut: true })],
  ["GET", /^\/auth\/me$/, (ctx) => ({ customer: publicCustomer(needCustomer(ctx)) })],
  ["POST", /^\/orders$/, createOrder],
  ["GET", /^\/orders$/, (ctx) => {
    const customer = needCustomer(ctx);
    const list = ctx.db.orders.filter((o) => o.customer.id === customer.id).sort((a, b) => b.createdAt.localeCompare(a.createdAt));
    return paginate(list.map(orderSummary), ctx.query);
  }],
  ["GET", /^\/orders\/([\w-]+)$/, (ctx) => { const o = findOwn(ctx); return { order: { ...o, canCancel: o.status === "new" } }; }],
  ["POST", /^\/orders\/([\w-]+)\/cancel$/, (ctx) => {
    const order = findOwn(ctx);
    if (order.status !== "new") fail("INVALID_STATUS_TRANSITION", "This order can no longer be cancelled.", null, 409);
    order.status = "cancelled"; order.cancelReason = ctx.body.reason || "Cancelled by customer";
    order.statusHistory.push({ status: "cancelled", at: daysAgo(0), note: order.cancelReason });
    today(ctx.db).cancelled++;
    return { order, message: "Order cancelled" };
  }],
  ["POST", /^\/contact$/, ({ db, body }) => {
    check(String(body.name || "").trim().length >= 2, "name", "Please enter your name.");
    check(EMAIL.test(body.email || ""), "email", "Enter a valid email address.");
    check(String(body.message || "").trim().length >= 10, "message", "Your message must be at least 10 characters.");
    db.messages.push({ id: nextId(db.messages, "m"), name: body.name.trim(), email: body.email, subject: body.subject || "Other", message: body.message.trim(), createdAt: daysAgo(0), read: false });
    return { sent: true };
  }],
  ["POST", /^\/newsletter$/, ({ db, body }) => {
    check(EMAIL.test(body.email || ""), "email", "Enter a valid email address.");
    db.newsletter.push(body.email);
    return { subscribed: true };
  }]
];
