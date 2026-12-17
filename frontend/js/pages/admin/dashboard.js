// Dashboard (Section 6.3).
import { $, html, icon, render, delegate } from "../../core/dom.js";
import { formatPKR, formatDate, plural } from "../../core/format.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin, adminPage, refreshBadges } from "../../components/adminSidebar.js";
import { createDateRange } from "../../components/dateRange.js";
import { statCard, statSkeleton } from "../../components/statCard.js";
import { lineChart, barChart } from "../../components/chart.js";
import { statusBadge } from "../../components/badges.js";
import { setLoading } from "../../components/forms.js";
import { toast } from "../../components/toast.js";

const box = $("#page");
let range = { range: "week" };
let sequence = 0;

function layout() {
  const panel = (title, id, extra = "", cls = "") => html`<section class="card ${cls}"><div class="row-between"><h3>${title}</h3>${extra}</div><div id="${id}"></div></section>`;
  render(box, html`<div class="admin-actions">
      <a class="btn btn-gold" href="${adminPage("products.html?action=add")}">${icon("plus", 18)} Add Product</a>
      <a class="btn btn-primary" href="${adminPage("orders.html")}">View Orders</a>
      <a class="btn btn-primary" href="${adminPage("inventory.html")}">Update Stock</a>
      <button type="button" class="btn btn-outline" data-process>${icon("check-check", 18)} Process Next Order</button>
      <div class="push" id="range"></div></div>
    <div id="cards" class="stat-grid cols-5"></div>
    <div class="admin-grid two">
      ${panel("Sales", "sales-chart", "", "span-2")}
      ${panel("Top products", "top-chart")}
      ${panel("Category interest", "interest-chart")}
      ${panel("Recent orders", "recent", html`<a class="link small" href="${adminPage("orders.html")}">View all orders</a>`, "span-2")}
      ${panel("Low stock alerts", "low")}
      ${panel("High views, low purchases", "high", html`<a class="link small" href="${adminPage("analytics.html?tab=interest")}">See full list</a>`)}
    </div>`);
}

const nameValue = (item) => (item ? item.name : "—");

function drawCards(c) {
  const go = (path) => adminPage(path);
  render($("#cards"), [
    statCard({ icon: "banknote", label: "Sales", value: formatPKR(c.sales), sub: "In this range", href: go("analytics.html?tab=sales") }),
    statCard({ icon: "clipboard-list", label: "Total Orders", value: c.orders, sub: "In this range", href: go("orders.html") }),
    statCard({ icon: "clock", label: "Pending Orders", value: c.pending, href: go("orders.html?status=new") }),
    statCard({ icon: "circle-check", label: "Completed Orders", value: c.completed, href: go("orders.html?status=delivered") }),
    statCard({ icon: "circle-x", label: "Cancelled Orders", value: c.cancelled, href: go("orders.html?status=cancelled") }),
    statCard({ icon: "package", label: "Total Products", value: c.products, href: go("products.html") }),
    statCard({ icon: "triangle-alert", label: "Low Stock", value: c.lowStock, sub: "Variants", href: go("inventory.html?stockStatus=low_stock") }),
    statCard({ icon: "package-x", label: "Out of Stock", value: c.outOfStock, sub: "Variants", href: go("inventory.html?stockStatus=out_of_stock") }),
    statCard({ icon: "eye", label: "Most Viewed", value: nameValue(c.mostViewed), sub: c.mostViewed ? plural(c.mostViewed.views, "view") : "", href: go("analytics.html?tab=products") }),
    statCard({ icon: "trending-up", label: "Most Purchased", value: nameValue(c.mostPurchased), sub: c.mostPurchased ? plural(c.mostPurchased.units, "unit") : "", href: go("analytics.html?tab=products") })
  ]);
}

const chartBox = (id, tall = false) => {
  const host = $("#" + id);
  if (!host.querySelector(".chart-box")) render(host, html`<div class="chart-box ${tall ? "tall" : ""}"></div>`);
  return host.querySelector(".chart-box");
};

const table = (headings, rows, empty) => rows.length
  ? html`<div class="table-wrap"><table class="table"><thead><tr>${headings.map((h) => html`<th>${h}</th>`)}</tr></thead><tbody>${rows}</tbody></table></div>`
  : html`<p class="muted">${empty}</p>`;

function draw(data) {
  drawCards(data.cards);
  lineChart(chartBox("sales-chart"), { labels: data.salesSeries.map((s) => formatDate(s.date).replace(/ \d{4}$/, "")), series: [{ label: "Sales", data: data.salesSeries.map((s) => s.total), color: "--gold" }], format: formatPKR, summary: "Sales per day" });
  barChart(chartBox("top-chart"), { labels: data.topProducts.map((p) => p.name), series: [{ label: "Units", data: data.topProducts.map((p) => p.purchases), color: "--text" }], summary: "Top 5 products by purchases" });
  const ci = data.categoryInterest;
  barChart(chartBox("interest-chart"), { labels: ci.map((c) => c.category), summary: "Views, cart adds and purchases per category",
    series: [["Views", "views", "--gold"], ["Cart adds", "cartAdds", "--text-muted"], ["Purchases", "purchases", "--text"]].map(([label, key, color]) => ({ label, data: ci.map((c) => c[key]), color })) });
  render($("#recent"), table(["Order ID", "Customer", "Total", "Status", "Date"], data.recentOrders.map((o) =>
    html`<tr><td><a class="link" href="${adminPage(`orders.html?open=${o.id}`)}">${o.id}</a></td><td>${o.customerName}</td><td class="nowrap">${formatPKR(o.total)}</td><td>${statusBadge(o.status)}</td><td class="nowrap">${formatDate(o.createdAt)}</td></tr>`), "No orders yet."));
  render($("#low"), data.lowStockItems.length ? data.lowStockItems.map((i) => html`<div class="row-between summary-row"><span>${i.name} <span class="muted">(${i.variantLabel})</span><br>
      <span class="small ${i.stock ? "stock-low" : "stock-out"}">${i.stock ? `${i.stock} left` : "Out of stock"}</span></span>
      <a class="btn btn-outline btn-sm" href="${adminPage(`inventory.html?update=${i.productId}`)}">Update Stock</a></div>`) : html`<p class="muted">All variants are well stocked.</p>`);
  render($("#high"), table(["Product", "Views", "Purchases", "Conversion"], data.highInterestLowSales.map((p) =>
    html`<tr class="is-clickable" data-go="${adminPage("analytics.html?tab=interest")}"><td><a href="${adminPage("analytics.html?tab=interest")}">${p.name}</a></td><td>${p.views}</td><td>${p.purchases}</td><td>${p.conversionPct === null ? "—" : p.conversionPct + "%"}</td></tr>`), "No products match right now."));
}

async function load() {
  const mine = ++sequence;
  const ids = ["sales-chart", "top-chart", "interest-chart", "recent", "low", "high"];
  const timer = setTimeout(() => {
    render($("#cards"), statSkeleton(10));
    ids.forEach((id) => render($("#" + id), html`<div class="skeleton sk-block"></div>`));
  }, 150);
  try {
    const data = await adminApi.dashboard(range);
    clearTimeout(timer);
    if (mine !== sequence) return;
    ids.slice(0, 3).forEach((id) => { $("#" + id).innerHTML = ""; });
    draw(data);
  } catch (error) {
    clearTimeout(timer);
    if (mine !== sequence || error.code === "UNAUTHORIZED") return;
    const retry = html`<p class="danger-text">— <button type="button" class="btn-icon" data-retry aria-label="Retry" title="${error.message}">${icon("refresh-cw", 18)}</button></p>`;
    render($("#cards"), html`<div class="stat-card">${retry}</div>`);
    ids.forEach((id) => render($("#" + id), retry));
    toast.fromError(error);
  }
}

async function processNext(button) {
  setLoading(button, true);
  try {
    const result = await adminApi.orders.processNext();
    toast.success(result.message);
    load();
    refreshBadges();
  } catch (error) {
    if (error.code === "QUEUE_EMPTY") toast.info("No orders waiting");
    else toast.fromError(error);
  }
  setLoading(button, false);
}

async function init() {
  await initAdmin({ title: "Dashboard", active: "dashboard" });
  layout();
  range = createDateRange($("#range"), (value) => { range = value; load(); });
  delegate(box, "click", "[data-process]", (e, button) => processNext(button));
  delegate(box, "click", "[data-retry]", () => load());
  delegate(box, "click", "[data-go]", (e, row) => { location.href = row.dataset.go; });
  load();
}

init();
