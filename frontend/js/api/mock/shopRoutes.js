// MOCK ONLY: configuration, catalog, recommendations and reviews.
import { daysAgo } from "./db.js";
import { fail, check, notFound, needCustomer, paginate, matches, finalPrice, view, isLive, liveProducts, findProduct, ratingSummary, stats, today, score, nextId } from "./helpers.js";

function config({ db }) {
  const s = db.settings, c = db.content;
  return {
    storeName: s.store.name, currency: "PKR", announcement: c.announcement,
    freeShippingThreshold: s.shipping.freeShippingThreshold, shippingFee: s.shipping.shippingFee,
    lowStockThreshold: s.inventory.lowStockThreshold, estimatedDelivery: s.shipping.estimatedDelivery,
    contact: c.contact, paymentMethods: s.payments.map((p) => ({ ...p, demo: p.key !== "cod" })), publicDemoMode: false
  };
}

export function categoryList(db, activeOnly) {
  return db.categories.filter((c) => !activeOnly || c.active).sort((a, b) => a.order - b.order)
    .map((c) => ({ ...c, productCount: db.products.filter((p) => p.category === c.id).length }));
}

export const SORTS = {
  featured: (a, b) => b.isFeatured - a.isFeatured || a.id.localeCompare(b.id),
  price_asc: (a, b) => finalPrice(a) - finalPrice(b),
  price_desc: (a, b) => finalPrice(b) - finalPrice(a),
  newest: (a, b) => b.createdAt.localeCompare(a.createdAt),
  name_asc: (a, b) => a.name.localeCompare(b.name)
};

function listProducts({ db, query }) {
  let items = liveProducts(db).map((p) => view(db, p));
  if (query.q) items = items.filter((p) => matches(query.q, p.name, p.id, p.categoryName));
  if (query.category) items = items.filter((p) => p.category === query.category);
  if (String(query.isNew) === "1") items = items.filter((p) => p.isNew);
  if (String(query.isFeatured) === "1") items = items.filter((p) => p.isFeatured);
  const prices = items.map(finalPrice);
  const priceRange = { min: prices.length ? Math.min(...prices) : 0, max: prices.length ? Math.max(...prices) : 0 };
  const variantLabels = [...new Set(items.flatMap((p) => p.variants.map((v) => v.label)))];
  if (query.minPrice) items = items.filter((p) => finalPrice(p) >= Number(query.minPrice));
  if (query.maxPrice) items = items.filter((p) => finalPrice(p) <= Number(query.maxPrice));
  if (query.size) {
    const sizes = String(query.size).split(",");
    items = items.filter((p) => p.variants.some((v) => sizes.includes(v.label) && v.stock > 0));
  }
  if (String(query.inStock) === "1") items = items.filter((p) => p.totalStock > 0);
  if (String(query.sale) === "1") items = items.filter((p) => p.salePrice);
  const sort = query.sort === "popularity" ? (a, b) => score(db, b.id) - score(db, a.id) : SORTS[query.sort] || SORTS.featured;
  items.sort(sort);
  return { ...paginate(items, query, 12), priceRange, variantLabels };
}

function suggest({ db, query }) {
  const items = liveProducts(db).filter((p) => matches(query.q, p.name, p.id)).slice(0, 6).map((p) => view(db, p))
    .map((p) => ({ id: p.id, name: p.name, category: p.category, categoryName: p.categoryName, price: p.price, salePrice: p.salePrice, image: p.images[0] }));
  return { items };
}

function getProduct({ db, params, query, owner }) {
  const p = findProduct(db, params[0]);
  if (!isLive(db, p)) notFound("This product isn't available.");
  if (String(query.track) !== "0") {
    stats(db, p.id).views++;
    today(db).views++;
    db.recent[owner] = [p.id, ...(db.recent[owner] || []).filter((id) => id !== p.id)].slice(0, 12);
  }
  return { product: view(db, p) };
}

function recommendations({ db, query, owner }) {
  const limit = Number(query.limit) || 4;
  const live = liveProducts(db);
  const byId = (id) => live.find((p) => p.id === id);
  const ranked = (list, fn) => [...list].sort((a, b) => fn(b) - fn(a));
  const pack = (list, reason, fallback = false) => ({
    items: list.slice(0, limit).map((p) => ({ product: view(db, p), reason: typeof reason === "function" ? reason(p) : reason, score: score(db, p.id) })),
    fallback
  });
  const popular = () => ranked(live, (p) => stats(db, p.id).purchases);
  const recent = (db.recent[owner] || []).map(byId).filter(Boolean);
  const source = query.productId ? findProduct(db, query.productId) : null;
  switch (query.type) {
    case "trending": return pack(ranked(live, (p) => score(db, p.id)), "Trending now");
    case "popular": return pack(popular(), "Best seller");
    case "recently_viewed": return pack(recent.filter((p) => p.id !== query.productId), "Recently viewed");
    case "complete_the_look": return pack((source?.relatedIds || []).map(byId).filter(Boolean), "Pairs well with this");
    case "also_like": return pack(ranked(live.filter((p) => p.category === source?.category && p.id !== source.id), (p) => score(db, p.id)), "Similar style");
    default: {
      if (!recent.length) return pack(popular(), "Popular right now", true);
      const categories = recent.map((p) => p.category);
      const picks = ranked(live.filter((p) => categories.includes(p.category) && !recent.slice(0, 2).includes(p)), (p) => score(db, p.id));
      return pack(picks, (p) => `Because you viewed ${view(db, p).categoryName}`);
    }
  }
}

const publicReview = ({ customerId, ...r }, db) => ({ ...r, productName: db.products.find((p) => p.id === r.productId)?.name || "Deleted product" });

function listReviews({ db, params, query }) {
  const list = db.reviews.filter((r) => r.productId === params[0] && r.visible).sort((a, b) => b.createdAt.localeCompare(a.createdAt));
  const result = paginate(list, query, 5);
  return { ...result, items: result.items.map((r) => publicReview(r, db)), summary: ratingSummary(db, params[0]) };
}

function createReview(ctx) {
  const { db, params, body } = ctx;
  const customer = needCustomer(ctx);
  const product = findProduct(db, params[0]);
  check(Number.isInteger(body.rating) && body.rating >= 1 && body.rating <= 5, "rating", "Please choose a rating.");
  const comment = String(body.comment || "").trim();
  check(comment.length >= 10 && comment.length <= 500, "comment", "Your comment must be 10 to 500 characters.");
  if (db.reviews.some((r) => r.productId === product.id && r.customerId === customer.id)) fail("REVIEW_ALREADY_SUBMITTED", "You've already reviewed this product.", null, 409);
  const verified = db.orders.some((o) => o.customer.id === customer.id && !["cancelled", "returned"].includes(o.status) && o.items.some((i) => i.productId === product.id));
  const review = { id: nextId(db.reviews, "r"), productId: product.id, name: customer.name, customerId: customer.id, rating: body.rating, comment, verified, visible: true, createdAt: daysAgo(0) };
  db.reviews.push(review);
  return { review: publicReview(review, db), summary: ratingSummary(db, product.id) };
}

export const shopRoutes = [
  ["GET", /^\/config$/, config],
  ["GET", /^\/categories$/, ({ db }) => ({ items: categoryList(db, true) })],
  ["GET", /^\/content\/home$/, ({ db }) => ({ hero: db.content.hero, promo: db.content.promo })],
  ["GET", /^\/pages\/([\w-]+)$/, ({ db, params }) => {
    const titles = { about: ["About Us", "about"], faq: ["Frequently Asked Questions", "faq"], "shipping-returns": ["Shipping & Returns", "shippingReturns"] };
    const entry = titles[params[0]] || notFound();
    return { slug: params[0], title: entry[0], sections: db.content[entry[1]] };
  }],
  ["GET", /^\/products\/suggest$/, suggest],
  ["GET", /^\/products$/, listProducts],
  ["GET", /^\/products\/([\w-]+)\/reviews$/, listReviews],
  ["POST", /^\/products\/([\w-]+)\/reviews$/, createReview],
  ["GET", /^\/products\/([\w-]+)$/, getProduct],
  ["GET", /^\/recommendations$/, recommendations],
  ["POST", /^\/recently-viewed\/clear$/, ({ db, owner }) => { delete db.recent[owner]; return { cleared: true }; }],
  ["POST", /^\/events$/, () => ({ recorded: true })]
];
