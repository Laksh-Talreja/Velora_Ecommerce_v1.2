// MOCK ONLY (throw-away code): a tiny database kept in localStorage.
import { storage } from "../../core/session.js";

const KEY = "velora_mock_db";
const FILES = ["products", "categories", "orders", "reviews", "messages", "discounts", "customers", "content", "settings", "analytics"];
let db = null;

export const daysAgo = (n) => new Date(Date.now() - n * 86400000).toISOString();
export const dayKey = (date = new Date()) => new Date(date).toLocaleDateString("en-CA"); // YYYY-MM-DD

async function seed() {
  const loaded = await Promise.all(FILES.map(async (name) => {
    const response = await fetch(new URL(`./data/${name}.json`, import.meta.url));
    if (!response.ok) throw new Error("Missing seed file " + name);
    return [name, await response.json()];
  }));
  const s = Object.fromEntries(loaded);

  s.products.forEach((p) => { p.createdAt = daysAgo(p.createdDaysAgo); delete p.createdDaysAgo; });
  s.orders.forEach((o) => {
    o.createdAt = daysAgo(o.daysAgo + 0.05);
    o.statusHistory = o.historyStatuses.map((status, i, all) => ({
      status, at: daysAgo(o.daysAgo * (1 - i / all.length) + 0.04 - i * 0.005), note: status === "new" ? "Order placed" : ""
    }));
    delete o.daysAgo; delete o.historyStatuses;
  });
  s.reviews.forEach((r) => { r.createdAt = daysAgo(r.daysAgo); delete r.daysAgo; });
  s.messages.forEach((m) => { m.createdAt = daysAgo(m.daysAgo + 0.02); delete m.daysAgo; });
  s.discounts.forEach((d) => {
    d.startDate = dayKey(daysAgo(d.startDaysAgo)); d.endDate = dayKey(daysAgo(-d.endInDays));
    delete d.startDaysAgo; delete d.endInDays;
  });
  s.analytics.series.forEach((row) => { row.date = dayKey(daysAgo(row.daysAgo)); delete row.daysAgo; });
  s.analytics.abandoned.forEach((a) => { a.lastActivityAt = daysAgo(a.minutesAgo / 1440); delete a.minutesAgo; });
  s.analytics.products.p024 = { views: 0, cartAdds: 0, purchases: 0, revenue: 0 }; // draft: tests "—" rates

  s.stockHistory = [{
    id: "h001", at: daysAgo(3), productId: "p017", productName: "Santal Musk Extrait", variantId: "p017-50ml",
    variantLabel: "50ml", change: -2, reason: "Damaged", note: "", newStock: 3, by: "Store Owner"
  }];
  s.carts = {}; s.wishlists = {}; s.compare = {}; s.recent = {}; s.newsletter = [];
  return s;
}

let seeding = null;

export async function loadDb() {
  if (db) return db;
  try { db = JSON.parse(storage.get(KEY)); } catch { db = null; }
  if (db) return db;
  // Several requests can arrive at once on the first visit, so they share one seeding job.
  seeding ||= seed().finally(() => { seeding = null; });
  const fresh = await seeding;
  if (!db) { db = fresh; saveDb(); }
  return db;
}

export function saveDb() {
  storage.set(KEY, JSON.stringify(db));
}

window.resetMockData = () => { db = null; storage.remove(KEY); console.info("Mock data cleared. Reload the page."); };
// Another tab (for example the admin) may have changed the data.
window.addEventListener("storage", (event) => { if (event.key === KEY) db = null; });
window.addEventListener("pageshow", (event) => { if (event.persisted) db = null; });
