// How each analytics report is displayed. All numbers come from the backend.
import { html, icon, raw, page } from "../core/dom.js";
import { formatPKR, formatDate, formatDateTime, plural } from "../core/format.js";
import { statCard } from "./statCard.js";
import { lineChart, barChart } from "./chart.js";

const shortDate = (d) => formatDate(d).replace(/ \d{4}$/, "");
const pct = (value) => (value === null || value === undefined ? "—" : `${value}%`);
const cards = (list, cls = "") => html`<div class="stat-grid ${cls}">${list}</div>`;
const chartCard = (title, id, tall = false) => html`<section class="card panel-section"><h3>${title}</h3><div class="chart-box ${tall ? "tall" : ""}" data-chart="${id}"></div></section>`;
const chart = (view, id) => view.querySelector(`[data-chart="${id}"]`);

function table(headings, rows, empty = "No data for this period") {
  return rows.length ? html`<div class="table-wrap panel-section"><table class="table"><thead><tr>${headings.map((h) => html`<th>${h}</th>`)}</tr></thead>
    <tbody>${rows.map((cells) => html`<tr>${cells.map((c) => html`<td>${c}</td>`)}</tr>`)}</tbody></table></div>` : html`<p class="muted">${empty}</p>`;
}

const PRODUCT_COLUMNS = [["name", "Product"], ["category", "Category"], ["views", "Views"], ["cartAdds", "Cart adds"], ["purchases", "Purchases"], ["revenue", "Revenue"], ["stock", "Stock"], ["score", "Score"]];

/** Re-orders the rows already on screen. This is display only; the backend sends the data. */
function productTable(rows, sort) {
  const list = sort ? [...rows].sort((a, b) => {
    const result = typeof a[sort.key] === "string" ? a[sort.key].localeCompare(b[sort.key]) : a[sort.key] - b[sort.key];
    return sort.direction === "asc" ? result : -result;
  }) : rows;
  return html`<div class="table-wrap panel-section"><table class="table"><thead><tr>${PRODUCT_COLUMNS.map(([key, label]) => {
    const on = sort?.key === key;
    return html`<th aria-sort="${on ? (sort.direction === "asc" ? "ascending" : "descending") : "none"}"><button type="button" data-column="${key}">${label} ${icon(on ? (sort.direction === "asc" ? "arrow-up" : "arrow-down") : "arrow-up-down", 14)}</button></th>`;
  })}</tr></thead><tbody>${list.map((r) => html`<tr>${PRODUCT_COLUMNS.map(([key]) => html`<td class="nowrap">${key === "revenue" ? formatPKR(r[key]) : r[key]}</td>`)}</tr>`)}</tbody></table></div>`;
}

function rateCard(label, value, formula, top, bottom) {
  const text = value === null ? "Not enough data yet" : `${formula} × 100 = ${top} ÷ ${bottom} × 100 = ${value}%`;
  return statCard({ icon: "trending-up", label, value: pct(value), info: html`<button type="button" class="btn-icon stat-info" data-formula aria-expanded="false" aria-label="Show formula for ${label}" title="${text}">${icon("info", 18)}</button>
    <span class="small muted" data-note hidden>${text}</span>` });
}

export const REPORTS = {
  sales: {
    title: "Sales", endpoint: "sales",
    html: ({ totals: t, series }) => html`${cards([statCard({ icon: "banknote", label: "Total sales", value: formatPKR(t.sales) }), statCard({ icon: "clipboard-list", label: "Orders", value: t.orders }),
      statCard({ icon: "trending-up", label: "Average order value", value: formatPKR(t.avgOrderValue) }), statCard({ icon: "circle-x", label: "Cancelled orders", value: t.cancelled })])}
      ${chartCard("Daily sales", "sales")}${table(["Date", "Orders", "Sales"], [...series].reverse().map((s) => [formatDate(s.date), s.orders, formatPKR(s.sales)]))}`,
    charts: (view, { series }) => lineChart(chart(view, "sales"), { labels: series.map((s) => shortDate(s.date)), series: [{ label: "Sales", data: series.map((s) => s.sales), color: "--gold" }], format: formatPKR, summary: "Daily sales" })
  },
  products: {
    title: "Products", endpoint: "products",
    html: (d, sort) => html`${cards([statCard({ icon: "eye", label: "Most Viewed", value: d.mostViewed?.name || "—", sub: d.mostViewed ? plural(d.mostViewed.views, "view") : "" }),
      statCard({ icon: "shopping-bag", label: "Most Purchased", value: d.mostPurchased?.name || "—", sub: d.mostPurchased ? plural(d.mostPurchased.units, "unit") : "" })])}
      ${chartCard("Top 10 by score", "score", true)}${productTable(d.rows, sort)}<h3>Low sales</h3>${table(["Product", "Purchases", "Views"], d.lowSales.map((r) => [r.name, r.purchases, r.views]))}`,
    charts: (view, { rows }) => {
      // The backend already sends the rows ordered by score.
      const top = rows.slice(0, 10);
      barChart(chart(view, "score"), { labels: top.map((r) => r.name), series: [{ label: "Score", data: top.map((r) => r.score), color: "--text" }], summary: "Top 10 products by score" });
    }
  },
  activity: {
    title: "Customer Activity", endpoint: "activity",
    html: ({ totals: t, abandoned }) => html`${cards([statCard({ icon: "eye", label: "Product views", value: t.views }), statCard({ icon: "shopping-cart", label: "Add-to-cart events", value: t.cartAdds }),
      statCard({ icon: "check", label: "Purchases", value: t.purchases }), statCard({ icon: "shopping-bag", label: "Abandoned carts", value: t.abandonedCarts })])}
      ${chartCard("Events per day", "events")}<div class="row-between panel-section"><h3 style="margin:0">Abandoned carts</h3><button type="button" class="btn btn-primary" data-check-abandoned>Check Abandoned Carts Now</button></div>
      ${table(["Session", "Items", "Value", "Last activity"], abandoned.map((a) => [`${a.sessionId.slice(0, 10)}…`, a.itemCount, formatPKR(a.value), formatDateTime(a.lastActivityAt)]), "No abandoned carts.")}`,
    charts: (view, { series }) => lineChart(chart(view, "events"), { labels: series.map((s) => shortDate(s.date)), summary: "Views, cart adds and purchases per day",
      series: [["Views", "views", "--gold"], ["Cart adds", "cartAdds", "--text-muted"], ["Purchases", "purchases", "--text"]].map(([label, key, color]) => ({ label, data: series.map((s) => s[key]), color })) })
  },
  conversion: {
    title: "Conversion", endpoint: "conversion",
    html: ({ overall: o, rows }) => html`${cards([rateCard("View-to-Purchase", o.viewToPurchasePct, "Purchases ÷ Views", o.purchases, o.views),
      rateCard("Cart-to-Purchase", o.cartToPurchasePct, "Purchases ÷ Cart adds", o.purchases, o.cartAdds),
      rateCard("Cart Abandonment", o.abandonmentPct, "Abandoned carts ÷ Cart adds", o.abandoned, o.cartAdds)], "cols-3")}
      ${table(["Product", "Views", "Cart adds", "Purchases", "View-to-Purchase", "Cart-to-Purchase"], rows.map((r) => [r.name, r.views, r.cartAdds, r.purchases, pct(r.viewToPurchasePct), pct(r.cartToPurchasePct)]))}`
  },
  categories: {
    title: "Categories", endpoint: "categories",
    html: ({ trendingCategory, rows }) => html`${chartCard("Interest by category", "categories", true)}${table(["Category", "Views", "Cart adds", "Purchases", "Interactions", "Sales"],
      rows.map((r) => [html`<strong>${r.category}</strong> ${r.category === trendingCategory ? raw('<span class="badge badge-gold">Trending category</span>') : ""}`, r.views, r.cartAdds, r.purchases, r.interactions, formatPKR(r.sales)]))}`,
    charts: (view, { rows }) => barChart(chart(view, "categories"), { labels: rows.map((r) => r.category), summary: "Views, cart adds and purchases per category",
      series: [["Views", "views", "--gold"], ["Cart adds", "cartAdds", "--text-muted"], ["Purchases", "purchases", "--text"]].map(([label, key, color]) => ({ label, data: rows.map((r) => r[key]), color })) })
  },
  interest: {
    title: "High Views, Low Purchases", endpoint: "high-interest-low-sales",
    html: ({ thresholds: t, rows }) => html`<p class="banner banner-gold">Products with at least ${t.minViews} views and a conversion below ${t.maxConversionPct}%. These may have a price, photo or description problem.</p>
      ${table(["Product", "Views", "Cart adds", "Purchases", "Conversion", "Hint", ""], rows.map((r) => [r.name, r.views, r.cartAdds, r.purchases, pct(r.conversionPct), r.hint,
        html`<a class="btn btn-outline btn-sm" href="${page(`admin/products.html?edit=${r.productId}`)}">Edit Product</a>`]), "No products match these limits for this period.")}`
  }
};
