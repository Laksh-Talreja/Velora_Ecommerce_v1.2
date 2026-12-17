// MOCK ONLY: admin products, categories and inventory.
import { daysAgo } from "./db.js";
import { fail, check, notFound, paginate, matches, nextId, view, findProduct, finalPrice } from "./helpers.js";
import { categoryList, SORTS } from "./shopRoutes.js";

function listProducts({ db, query }) {
  let items = db.products.map((p) => view(db, p));
  items = items.filter((p) => matches(query.q, p.name, p.sku, p.id) && (!query.category || p.category === query.category)
    && (!query.status || p.status === query.status) && (!query.stockStatus || p.stockStatus === query.stockStatus));
  const [key, direction] = String(query.sort || "newest").split(/_(asc|desc)$/);
  const compare = {
    name: SORTS.name_asc, price: (a, b) => finalPrice(a) - finalPrice(b),
    stock: (a, b) => a.totalStock - b.totalStock, newest: SORTS.newest
  }[key] || SORTS.newest;
  items.sort((a, b) => (direction === "desc" ? -compare(a, b) : compare(a, b)));
  return paginate(items, query);
}

function saveProduct(db, body, existing) {
  const name = String(body.name || "").trim(), sku = String(body.sku || "").trim();
  check(name.length >= 3 && name.length <= 80, "name", "Name must be 3 to 80 characters.");
  check(/^[A-Za-z0-9-]+$/.test(sku), "sku", "Use letters, numbers and dashes only.");
  if (db.products.some((p) => p !== existing && p.sku.toLowerCase() === sku.toLowerCase())) fail("DUPLICATE_SKU", "This SKU is already used.", "sku", 409);
  check(db.categories.some((c) => c.id === body.category), "category", "Choose a category.");
  check(String(body.description || "").trim().length >= 20, "description", "Description must be at least 20 characters.");
  check(Number.isInteger(body.price) && body.price > 0, "price", "Price must be a whole number above 0.");
  check(!body.salePrice || (Number.isInteger(body.salePrice) && body.salePrice < body.price), "salePrice", "Sale price must be lower than the price.");
  check(body.variants?.length, "variants[0].label", "Add at least one variant.");
  check(body.images?.[0], "images[0]", "Enter the main image path.");
  const id = existing?.id || nextId(db.products, "p");
  const labels = new Set();
  const variants = body.variants.map((v, i) => {
    const label = String(v.label || "").trim();
    check(label && !labels.has(label.toLowerCase()), `variants[${i}].label`, "Each variant needs a unique label.");
    check(Number.isInteger(v.stock) && v.stock >= 0, `variants[${i}].stock`, "Stock must be 0 or more.");
    labels.add(label.toLowerCase());
    return { id: `${id}-${label}`, label, sku: v.sku || `${sku}-${label}`, stock: v.stock };
  });
  const product = existing || { id, createdAt: daysAgo(0) };
  Object.assign(product, {
    sku, name, category: body.category, status: body.status, shortDescription: body.shortDescription || "", description: body.description.trim(),
    price: body.price, salePrice: body.salePrice || null, variantType: body.variantType, variants, images: body.images.filter(Boolean),
    specs: (body.specs || []).filter((s) => s.label && s.value), isNew: !!body.isNew, isFeatured: !!body.isFeatured, relatedIds: (body.relatedIds || []).slice(0, 6)
  });
  if (!existing) db.products.push(product);
  db.products.forEach((other) => { // keep the "related" links two-way
    if (other.id === id) return;
    const linked = product.relatedIds.includes(other.id);
    other.relatedIds = other.relatedIds.filter((x) => x !== id);
    if (linked) other.relatedIds.push(id);
  });
  return { product: view(db, product) };
}

function deleteProduct({ db, params }) {
  const p = findProduct(db, params[0]);
  if (db.orders.some((o) => o.items.some((i) => i.productId === p.id))) fail("PRODUCT_IN_ORDERS", "This product appears in past orders. Archive it instead.", null, 409);
  db.products.splice(db.products.indexOf(p), 1);
  db.products.forEach((x) => { x.relatedIds = x.relatedIds.filter((id) => id !== p.id); });
  return { deleted: true };
}

function saveCategory(db, body, existing) {
  const name = String(body.name ?? existing?.name ?? "").trim();
  check(name.length >= 2 && name.length <= 30, "name", "Name must be 2 to 30 characters.");
  const slug = existing?.id || name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
  check(slug, "name", "Use letters or numbers in the name.");
  check(!db.categories.some((c) => c !== existing && (c.id === slug || c.name.toLowerCase() === name.toLowerCase())), "name", "This category already exists.");
  const category = existing || { id: slug, active: true, order: db.categories.length + 1 };
  Object.assign(category, { name, image: body.image ?? category.image ?? "", active: body.active ?? category.active, order: body.order ?? category.order });
  if (!existing) db.categories.push(category);
  return { category };
}

export function inventoryRows(db) {
  const low = db.settings.inventory.lowStockThreshold;
  return db.products.filter((p) => p.status !== "archived").flatMap((p) => p.variants.map((v) => ({
    productId: p.id, name: p.name, image: p.images[0], category: p.category, variantId: v.id, variantLabel: v.label, sku: v.sku, stock: v.stock,
    stockStatus: v.stock === 0 ? "out_of_stock" : v.stock <= low ? "low_stock" : "in_stock"
  })));
}

function listInventory({ db, query }) {
  const all = inventoryRows(db);
  const summary = { totalUnits: all.reduce((s, r) => s + r.stock, 0), lowStock: all.filter((r) => r.stockStatus === "low_stock").length, outOfStock: all.filter((r) => r.stockStatus === "out_of_stock").length };
  const wanted = String(query.stockStatus || "").split(",").filter(Boolean);
  const rows = all.filter((r) => matches(query.q, r.name, r.sku, r.productId) && (!query.category || r.category === query.category) && (!wanted.length || wanted.includes(r.stockStatus)));
  if (wanted.length > 1) rows.sort((a, b) => a.stock - b.stock);
  return { ...paginate(rows, query), summary };
}

export function logStock(db, product, variant, change, reason, note = "", by = "Store Owner") {
  const entry = { id: nextId(db.stockHistory, "h"), at: daysAgo(0), productId: product.id, productName: product.name, variantId: variant.id, variantLabel: variant.label, change, reason, note, newStock: variant.stock, by };
  db.stockHistory.unshift(entry);
  return entry;
}

function adjust({ db, body }) {
  const p = findProduct(db, body.productId);
  const v = p.variants.find((x) => x.id === body.variantId) || notFound("Variant not found.");
  check(Number.isInteger(body.quantity) && body.quantity > 0, "quantity", "Enter a whole number above 0.");
  check(body.reason, "reason", "Choose a reason.");
  const change = body.type === "reduce" ? -body.quantity : body.quantity;
  check(v.stock + change >= 0, "quantity", "You can't reduce stock below 0.");
  v.stock += change;
  const history = logStock(db, p, v, change, body.reason, body.note);
  return { row: inventoryRows(db).find((r) => r.variantId === v.id), history };
}

export const adminRoutes = [
  ["GET", /^\/admin\/products$/, listProducts],
  ["POST", /^\/admin\/products$/, ({ db, body }) => saveProduct(db, body)],
  ["POST", /^\/admin\/products\/bulk$/, ({ db, body }) => {
    const list = db.products.filter((p) => body.ids?.includes(p.id));
    list.forEach((p) => { if (body.action === "set_status") p.status = body.value; if (body.action === "set_category") p.category = body.value; });
    return { updated: list.length };
  }],
  ["GET", /^\/admin\/products\/([\w-]+)$/, ({ db, params }) => ({ product: view(db, findProduct(db, params[0])) })],
  ["PUT", /^\/admin\/products\/([\w-]+)$/, ({ db, params, body }) => saveProduct(db, body, findProduct(db, params[0]))],
  ["POST", /^\/admin\/products\/([\w-]+)\/archive$/, ({ db, params }) => { const p = findProduct(db, params[0]); p.status = "archived"; return { product: view(db, p) }; }],
  ["DELETE", /^\/admin\/products\/([\w-]+)$/, deleteProduct],
  ["GET", /^\/admin\/categories$/, ({ db }) => ({ items: categoryList(db, false) })],
  ["POST", /^\/admin\/categories$/, ({ db, body }) => saveCategory(db, body)],
  ["PUT", /^\/admin\/categories\/([\w-]+)$/, ({ db, params, body }) => saveCategory(db, body, db.categories.find((c) => c.id === params[0]) || notFound())],
  ["GET", /^\/admin\/inventory$/, listInventory],
  ["POST", /^\/admin\/inventory\/adjust$/, adjust],
  ["GET", /^\/admin\/inventory\/history$/, ({ db, query }) => paginate(db.stockHistory.filter((h) => !query.productId || h.productId === query.productId), query)]
];
