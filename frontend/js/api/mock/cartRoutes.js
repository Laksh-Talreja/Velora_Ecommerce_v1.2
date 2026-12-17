// MOCK ONLY: cart (with undo), discount codes, wishlist and compare.
import { fail, check, needCustomer, view, isLive, findProduct, finalPrice, stats, today } from "./helpers.js";
import { dayKey } from "./db.js";

export const cartOf = (db, owner) => (db.carts[owner] ||= { items: [], undo: [], discount: null });

export function discountStatus(d) {
  if (d.endDate < dayKey()) return "expired";
  return d.active ? "active" : "paused";
}

function discountAmount(db, code, items) {
  const d = db.discounts.find((x) => x.code === code);
  if (!d || discountStatus(d) === "paused" || d.startDate > dayKey()) fail("INVALID_DISCOUNT", "This code isn't valid.", "code");
  if (discountStatus(d) === "expired") fail("DISCOUNT_EXPIRED", "This code has expired.", "code");
  if (d.usageLimit && d.usedCount >= d.usageLimit) fail("DISCOUNT_USED_UP", "This code is no longer available.", "code");
  const subtotal = items.reduce((s, i) => s + i.lineTotal, 0);
  if (subtotal < d.minOrder) fail("DISCOUNT_MIN_ORDER", `Minimum order PKR ${d.minOrder.toLocaleString("en-PK")} required.`, "code");
  const eligible = items.filter((i) => d.appliesTo.all || d.appliesTo.categories.includes(i.category)).reduce((s, i) => s + i.lineTotal, 0);
  if (!eligible) fail("INVALID_DISCOUNT", "This code doesn't apply to the items in your bag.", "code");
  return Math.min(eligible, d.type === "percent" ? Math.round((eligible * d.value) / 100) : d.value);
}

export function buildCart(db, owner) {
  const cart = cartOf(db, owner);
  const items = cart.items.map((line) => {
    const p = db.products.find((x) => x.id === line.productId);
    const v = p?.variants.find((x) => x.id === line.variantId);
    if (!p || !v) return null;
    const unitPrice = finalPrice(p);
    let issue = null;
    if (!isLive(db, p)) issue = "This product is no longer available — please remove it";
    else if (v.stock === 0) issue = "Out of stock — please remove this item";
    else if (line.quantity > v.stock) issue = `Only ${v.stock} left — please reduce the quantity`;
    return { productId: p.id, variantId: v.id, name: p.name, variantLabel: v.label, image: p.images[0], category: p.category, unitPrice, quantity: line.quantity, lineTotal: unitPrice * line.quantity, maxQuantity: Math.min(v.stock, 10), issue };
  }).filter(Boolean);
  const subtotal = items.reduce((s, i) => s + i.lineTotal, 0);
  let discount = null;
  if (cart.discount && items.length) {
    try { discount = { code: cart.discount, amount: discountAmount(db, cart.discount, items) }; }
    catch { cart.discount = null; }
  }
  const { freeShippingThreshold: threshold, shippingFee } = db.settings.shipping;
  const after = subtotal - (discount?.amount || 0);
  const shipping = !items.length || after >= threshold ? 0 : shippingFee;
  const last = cart.undo[cart.undo.length - 1];
  return {
    items, itemCount: items.reduce((s, i) => s + i.quantity, 0), subtotal, discount, shipping, total: after + shipping,
    freeShippingRemaining: Math.max(0, threshold - after), hasIssues: items.some((i) => i.issue), canUndo: !!last, undoLabel: last?.label || null
  };
}

function remember(cart, label) {
  cart.undo.push({ label, items: structuredClone(cart.items) });
  cart.undo = cart.undo.slice(-20);
}

function variantFor(db, body) {
  const p = findProduct(db, body.productId);
  if (!isLive(db, p)) fail("NOT_FOUND", "This product isn't available.", null, 404);
  if (!body.variantId) fail("VARIANT_REQUIRED", "Please select a size or option.", "variantId");
  const v = p.variants.find((x) => x.id === body.variantId) || fail("VARIANT_REQUIRED", "Please select a size or option.", "variantId");
  return [p, v];
}

function checkStock(v, quantity) {
  check(Number.isInteger(quantity) && quantity >= 1, "quantity", "Quantity must be at least 1.");
  if (v.stock === 0) fail("OUT_OF_STOCK", "This item is out of stock.", "quantity");
  if (quantity > v.stock) fail("INSUFFICIENT_STOCK", `Only ${v.stock} left in stock.`, "quantity");
  check(quantity <= 10, "quantity", "You can buy up to 10 of each item.");
}

const describe = (p, v) => (p.variants.length > 1 ? `${p.name} (${v.label})` : p.name);

export function addToCart(db, owner, body) {
  const [p, v] = variantFor(db, body);
  const cart = cartOf(db, owner);
  const line = cart.items.find((i) => i.variantId === v.id);
  const quantity = (line?.quantity || 0) + Number(body.quantity || 1);
  checkStock(v, quantity);
  remember(cart, `Added ${describe(p, v)}`);
  if (line) line.quantity = quantity;
  else cart.items.push({ productId: p.id, variantId: v.id, quantity });
  stats(db, p.id).cartAdds++;
  today(db).cartAdds++;
}

function changeLine(db, owner, body, quantity) {
  const cart = cartOf(db, owner);
  const index = cart.items.findIndex((i) => i.variantId === body.variantId);
  if (index < 0) fail("NOT_FOUND", "That item is no longer in your bag.", null, 404);
  const [p, v] = [findProduct(db, body.productId), db.products.find((x) => x.id === body.productId).variants.find((x) => x.id === body.variantId)];
  if (quantity === 0) { remember(cart, `Removed ${describe(p, v)}`); cart.items.splice(index, 1); }
  else { checkStock(v, quantity); remember(cart, `Changed ${describe(p, v)}`); cart.items[index].quantity = quantity; }
}

/** Runs a change, then returns the new cart. */
const cartRoute = (change) => (ctx) => { change?.(ctx); return buildCart(ctx.db, ctx.owner); };

const wishIds = (db, customer) => (db.wishlists[customer.id] ||= []);
const dropWish = (db, customer, id) => { db.wishlists[customer.id] = wishIds(db, customer).filter((x) => x !== id); };

const wishlistRoutes = [
  ["GET", /^\/wishlist$/, (ctx) => {
    const ids = wishIds(ctx.db, needCustomer(ctx));
    return { items: ids.map((id) => ctx.db.products.find((p) => p.id === id)).filter((p) => p && isLive(ctx.db, p)).map((p) => view(ctx.db, p)), wishlistIds: ids };
  }],
  ["POST", /^\/wishlist\/add$/, (ctx) => {
    const customer = needCustomer(ctx), p = findProduct(ctx.db, ctx.body.productId);
    if (!wishIds(ctx.db, customer).includes(p.id)) wishIds(ctx.db, customer).unshift(p.id);
    return { wishlistIds: wishIds(ctx.db, customer) };
  }],
  ["POST", /^\/wishlist\/remove$/, (ctx) => {
    const customer = needCustomer(ctx);
    dropWish(ctx.db, customer, ctx.body.productId);
    return { wishlistIds: wishIds(ctx.db, customer) };
  }],
  ["POST", /^\/wishlist\/clear$/, (ctx) => { ctx.db.wishlists[needCustomer(ctx).id] = []; return { wishlistIds: [] }; }],
  ["POST", /^\/wishlist\/move-to-cart$/, (ctx) => {
    const customer = needCustomer(ctx);
    addToCart(ctx.db, ctx.owner, { ...ctx.body, quantity: 1 });
    dropWish(ctx.db, customer, ctx.body.productId);
    return { cart: buildCart(ctx.db, ctx.owner), wishlistIds: wishIds(ctx.db, customer) };
  }],
  ["POST", /^\/wishlist\/move-all-to-cart$/, (ctx) => {
    const customer = needCustomer(ctx), moved = [], skipped = [];
    for (const id of [...wishIds(ctx.db, customer)]) {
      const p = ctx.db.products.find((x) => x.id === id);
      const inStock = p.variants.filter((v) => v.stock > 0);
      if (!inStock.length) skipped.push({ productId: id, reason: "Out of stock" });
      else if (p.variants.length > 1) skipped.push({ productId: id, reason: "Choose a size or option" });
      else {
        try { addToCart(ctx.db, ctx.owner, { productId: id, variantId: inStock[0].id, quantity: 1 }); moved.push(id); dropWish(ctx.db, customer, id); }
        catch (error) { skipped.push({ productId: id, reason: error.message }); }
      }
    }
    return { moved, skipped, cart: buildCart(ctx.db, ctx.owner), wishlistIds: wishIds(ctx.db, customer) };
  }]
];

export function compareData(db, owner) {
  const items = (db.compare[owner] || []).map((id) => db.products.find((p) => p.id === id)).filter((p) => p && isLive(db, p));
  db.compare[owner] = items.map((p) => p.id);
  return { category: items[0]?.category || null, items: items.map((p) => view(db, p)), compareIds: db.compare[owner] };
}

const compareRoutes = [
  ["GET", /^\/compare$/, ({ db, owner }) => compareData(db, owner)],
  ["POST", /^\/compare\/add$/, ({ db, owner, body }) => {
    const p = findProduct(db, body.productId), current = compareData(db, owner);
    if (!current.compareIds.includes(p.id)) {
      if (current.category && current.category !== p.category) fail("COMPARE_CATEGORY_MISMATCH", "You can only compare products from the same category.");
      if (current.compareIds.length >= 3) fail("COMPARE_LIMIT", "You can compare up to 3 products.");
      db.compare[owner].push(p.id);
    }
    return compareData(db, owner);
  }],
  ["POST", /^\/compare\/remove$/, ({ db, owner, body }) => { db.compare[owner] = (db.compare[owner] || []).filter((id) => id !== body.productId); return compareData(db, owner); }],
  ["POST", /^\/compare\/clear$/, ({ db, owner }) => { db.compare[owner] = []; return compareData(db, owner); }]
];

export const cartRoutes = [
  ["GET", /^\/cart$/, cartRoute()],
  ["POST", /^\/cart\/add$/, cartRoute(({ db, owner, body }) => addToCart(db, owner, body))],
  ["POST", /^\/cart\/update$/, cartRoute(({ db, owner, body }) => changeLine(db, owner, body, Number(body.quantity)))],
  ["POST", /^\/cart\/remove$/, cartRoute(({ db, owner, body }) => changeLine(db, owner, body, 0))],
  ["POST", /^\/cart\/undo$/, cartRoute(({ db, owner }) => {
    const cart = cartOf(db, owner), step = cart.undo.pop() || fail("NOTHING_TO_UNDO", "Nothing to undo.");
    cart.items = step.items;
  })],
  ["POST", /^\/cart\/clear$/, cartRoute(({ db, owner }) => { const cart = cartOf(db, owner); if (cart.items.length) remember(cart, "Cleared bag"); cart.items = []; cart.discount = null; })],
  ["POST", /^\/cart\/discount$/, cartRoute(({ db, owner, body }) => {
    const code = String(body.code || "").trim().toUpperCase();
    const items = buildCart(db, owner).items;
    if (!items.length) fail("CART_EMPTY", "Your bag is empty.");
    discountAmount(db, code, items);
    cartOf(db, owner).discount = code;
  })],
  ["POST", /^\/cart\/discount\/remove$/, cartRoute(({ db, owner }) => { cartOf(db, owner).discount = null; })],
  ...wishlistRoutes,
  ...compareRoutes
];
