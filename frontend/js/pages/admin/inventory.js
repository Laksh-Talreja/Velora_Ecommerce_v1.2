// Inventory: stock, low stock alerts and history (Section 6.6).
import { $, html, render, asset, debounce } from "../../core/dom.js";
import { readQuery, updateQuery } from "../../core/router.js";
import { formatDateTime } from "../../core/format.js";
import { wholeNumber } from "../../core/validators.js";
import { CONFIG } from "../../config.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin } from "../../components/adminSidebar.js";
import { createTable } from "../../components/adminTable.js";
import { tabsHtml, bindTabs, activateTab } from "../../components/tabs.js";
import { statCard } from "../../components/statCard.js";
import { stockBadge } from "../../components/badges.js";
import { openModal } from "../../components/modal.js";
import { field, checkbox, handleForm, showFieldError, clearFieldError } from "../../components/forms.js";
import { toast } from "../../components/toast.js";

const box = $("#page");
const filters = { q: "", category: "", stockStatus: "" };
let table, categories = [], productList = [];
const REASONS = ["Restock delivery", "Damaged", "Returned", "Correction", "Other"];

const summary = (s) => render($("#summary"), [
  statCard({ icon: "boxes", label: "Total units", value: s.totalUnits }),
  statCard({ icon: "triangle-alert", label: "Low-stock items", value: s.lowStock }),
  statCard({ icon: "package-x", label: "Out-of-stock items", value: s.outOfStock })
]);

const stockColumns = [
  { label: "Product", render: (r) => html`<div class="cell-product"><img class="thumb" src="${asset(r.image)}" alt=""><strong>${r.name}</strong></div>` },
  { label: "Variant", render: (r) => r.variantLabel },
  { label: "SKU", className: "hide-mobile nowrap", render: (r) => r.sku },
  { label: "Stock", render: (r) => html`<strong class="${r.stockStatus === "low_stock" ? "stock-low" : r.stockStatus === "out_of_stock" ? "stock-out" : ""}">${r.stock}</strong>` },
  { label: "Status", className: "hide-mobile", render: (r) => stockBadge(r.stockStatus) },
  { label: "Actions", render: (r) => html`<div class="row" style="gap:8px"><button type="button" class="btn btn-outline btn-sm" data-update="${r.variantId}">Update Stock</button>
    <button type="button" class="btn btn-primary btn-sm" data-restock="${r.variantId}">Restock</button></div>` }
];
let rows = [];

function stockModal(row, restock = false) {
  const modal = openModal({
    title: restock ? "Restock" : "Update Stock",
    content: html`<p><strong>${row.name}</strong> — ${row.variantLabel}<br>Current stock: <strong>${row.stock}</strong></p>
      <form novalidate><div class="field"><span class="field-label">Change</span><div class="row">${checkbox("type", "Increase", true, "increase", "radio")}${checkbox("type", "Reduce", false, "reduce", "radio")}</div></div>
      ${field({ name: "quantity", label: "Quantity", type: "number", required: true })}
      ${field({ name: "reason", label: "Reason", type: "select", required: true, value: restock ? "Restock delivery" : "", options: [["", "Choose…"], ...REASONS.map((r) => [r, r])] })}
      <div data-note hidden>${field({ name: "note", label: "Note" })}</div>
      <p role="status"><strong data-preview>New stock: ${row.stock}</strong></p>
      <div class="modal-actions"><button type="button" class="btn btn-ghost" data-close>Cancel</button><button type="submit" class="btn btn-primary">Save</button></div></form>`
  });
  const form = modal.element.querySelector("form");
  const newStock = (values) => row.stock + (values.type === "reduce" ? -1 : 1) * (Number(values.quantity) || 0);
  const update = () => {
    const values = { type: form.elements.type.value, quantity: form.elements.quantity.value };
    const next = newStock(values);
    form.querySelector("[data-note]").hidden = form.elements.reason.value !== "Other";
    form.querySelector("[data-preview]").textContent = next < 0 ? "New stock: —" : `New stock: ${next}`;
    if (next < 0) showFieldError(form, "quantity", "You can't reduce stock below 0.");
    else if (wholeNumber(values.quantity, 1)) clearFieldError(form, "quantity");
  };
  handleForm(form, {
    quantity: (x, all) => (!wholeNumber(x, 1) ? "Enter a whole number above 0." : newStock(all) < 0 ? "You can't reduce stock below 0." : ""),
    reason: (x) => (x ? "" : "Choose a reason.")
  }, async (values) => {
    await adminApi.inventory.adjust({ productId: row.productId, variantId: row.variantId, type: values.type, quantity: Number(values.quantity), reason: values.reason, note: values.reason === "Other" ? values.note.trim() : "" });
    modal.close();
    toast.success("Stock updated");
    table.reload();
  });
  form.addEventListener("input", update);
  form.addEventListener("change", update);
  form.elements.quantity.focus();
}

function stockTab(root, lowOnly) {
  const select = (name, label, options) => html`<select class="select" data-filter="${name}" aria-label="${label}">${options.map(([v, t]) => html`<option value="${v}" ${filters[name] === v ? "selected" : ""}>${t}</option>`)}</select>`;
  render(root, html`${lowOnly ? html`<p class="muted">Low and out-of-stock variants, lowest stock first.</p>` : html`<div class="toolbar">
      <input class="input search-box" type="search" data-filter="q" placeholder="Search product or SKU" aria-label="Search inventory" value="${filters.q}">
      ${select("category", "Category", [["", "All categories"], ...categories.map((c) => [c.id, c.name])])}
      ${select("stockStatus", "Stock status", [["", "All stock"], ["in_stock", "In stock"], ["low_stock", "Low stock"], ["out_of_stock", "Out of stock"]])}</div>`}<div data-table></div>`);
  table = createTable(root.querySelector("[data-table]"), {
    columns: stockColumns,
    // The Low Stock tab asks the backend for both states at once.
    load: ({ page }) => adminApi.inventory.list({ ...(lowOnly ? { stockStatus: "low_stock,out_of_stock" } : filters), page, pageSize: CONFIG.ADMIN_PAGE_SIZE }),
    onData: (data) => { rows = data.items; summary(data.summary); },
    empty: () => ({ icon: "boxes", title: lowOnly ? "Everything is well stocked" : "No variants match", text: lowOnly ? "" : "Try other filters.", level: 3, action: lowOnly ? null : { label: "Clear filters", name: "clear-filters" } })
  });
  const search = debounce(() => table.reload({ reset: true }), 300);
  root.querySelectorAll("[data-filter]").forEach((input) => input.addEventListener(input.type === "search" ? "input" : "change", () => {
    filters[input.dataset.filter] = input.value.trim();
    input.type === "search" ? search() : table.reload({ reset: true });
  }));
  root.addEventListener("click", (e) => {
    const button = e.target.closest("[data-update], [data-restock]");
    if (button) stockModal(rows.find((r) => r.variantId === (button.dataset.update || button.dataset.restock)), "restock" in button.dataset);
    if (e.target.closest('[data-action="clear-filters"]')) { Object.keys(filters).forEach((k) => { filters[k] = ""; }); show("stock"); }
  });
}

function historyTab(root) {
  render(root, html`<div class="toolbar"><select class="select search-box" data-product aria-label="Filter by product" style="max-width:320px"><option value="">All products</option>${productList.map((p) => html`<option value="${p.id}">${p.name}</option>`)}</select></div><div data-table></div>`);
  const select = root.querySelector("[data-product]");
  table = createTable(root.querySelector("[data-table]"), {
    columns: [
      { label: "Date", className: "nowrap", render: (h) => formatDateTime(h.at) },
      { label: "Product", render: (h) => h.productName },
      { label: "Variant", render: (h) => h.variantLabel },
      { label: "Change", render: (h) => html`<strong class="${h.change > 0 ? "success-text" : "danger-text"}">${h.change > 0 ? "+" : "−"}${Math.abs(h.change)}</strong>` },
      { label: "Reason", render: (h) => html`${h.reason}${h.note ? html`<div class="muted">${h.note}</div>` : ""}` },
      { label: "New stock", render: (h) => h.newStock },
      { label: "By", className: "hide-mobile", render: (h) => h.by }
    ],
    load: ({ page }) => adminApi.inventory.history({ productId: select.value, page, pageSize: CONFIG.ADMIN_PAGE_SIZE }),
    empty: () => ({ icon: "list-ordered", title: "No stock changes yet", level: 3 })
  });
  select.addEventListener("change", () => table.reload({ reset: true }));
}

function show(tab) {
  const root = document.createElement("div");
  $("#view").replaceChildren(root);
  activateTab(box, tab);
  if (tab === "history") historyTab(root);
  else stockTab(root, tab === "low");
}

/** ?update=<productId> opens the modal for that product's first low variant, else the first one. */
async function openFromLink(productId) {
  try {
    const data = await adminApi.inventory.list({ q: productId, pageSize: 50 });
    const mine = data.items.filter((r) => r.productId === productId);
    if (mine.length) { rows = [...rows, ...mine]; stockModal(mine[0]); }
    else toast.error("We couldn't find that product.");
  } catch (error) { toast.fromError(error); }
}

async function init() {
  await initAdmin({ title: "Inventory", active: "inventory" });
  const query = readQuery();
  filters.stockStatus = query.stockStatus || "";
  const [settings, cats, products, inventory] = await Promise.allSettled([adminApi.settings.get(), adminApi.categories.list(), adminApi.products.list({ pageSize: 100, sort: "name_asc" }), adminApi.inventory.list({ pageSize: 1 })]);
  categories = cats.value?.items || [];
  productList = products.value?.items || [];
  const threshold = settings.value?.inventory.lowStockThreshold ?? CONFIG.LOW_STOCK_DEFAULT;
  render(box, html`<p class="muted">Low stock threshold: ${threshold} units (<a class="link" href="settings.html">change in Settings</a>)</p>
    <div id="summary" class="stat-grid cols-3"></div><div data-tabs>${tabsHtml([["stock", "Stock"], ["low", "Low Stock Alerts"], ["history", "History"]], "stock")}</div><div id="view"></div>`);
  if (inventory.value) summary(inventory.value.summary);
  bindTabs(box.querySelector("[data-tabs]"), show);
  show("stock");
  if (query.update) { openFromLink(query.update); updateQuery({ update: "" }, { replace: true }); }
}

init();
