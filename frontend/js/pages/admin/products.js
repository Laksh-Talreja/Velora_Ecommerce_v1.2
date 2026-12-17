// Products and categories (Sections 6.4 and 6.5).
import { $, html, icon, render, asset, debounce, delegate } from "../../core/dom.js";
import { readQuery, updateQuery } from "../../core/router.js";
import { formatPKR, titleCase, plural } from "../../core/format.js";
import { CONFIG } from "../../config.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin } from "../../components/adminSidebar.js";
import { createTable } from "../../components/adminTable.js";
import { tabsHtml, bindTabs } from "../../components/tabs.js";
import { confirmDialog, openModal } from "../../components/modal.js";
import { openProductForm } from "../../components/productForm.js";
import { mountCategories } from "../../components/categoriesTab.js";
import { toast } from "../../components/toast.js";

const box = $("#page");
let table, categories = [], selected = [];
const filters = {};
const STATUS_BADGE = { active: "badge-success", draft: "badge-out", archived: "badge-status-returned" };

const price = (p) => p.salePrice ? html`<span class="gold-text price">${formatPKR(p.salePrice)}</span><br><span class="price-old small">${formatPKR(p.price)}</span>` : html`<span class="price">${formatPKR(p.price)}</span>`;

const columns = [
  { label: "Product", sort: "name", render: (p) => html`<div class="cell-product"><img class="thumb" src="${asset(p.images[0])}" alt=""><div><strong>${p.name}</strong><div class="muted hide-mobile">${p.sku}</div></div></div>` },
  { label: "Category", className: "hide-mobile", render: (p) => p.categoryName },
  { label: "Price", sort: "price", className: "nowrap", render: price },
  { label: "Stock", sort: "stock", render: (p) => html`${p.totalStock} ${p.stockStatus === "low_stock" ? html`<span class="badge badge-low">Low</span>` : p.stockStatus === "out_of_stock" ? html`<span class="badge badge-out">Out</span>` : ""}` },
  { label: "Status", render: (p) => html`<span class="badge ${STATUS_BADGE[p.status]}">${titleCase(p.status)}</span>` },
  { label: "Tags", className: "hide-mobile", render: (p) => html`${p.isNew ? html`<span class="badge badge-new">New</span> ` : ""}${p.isFeatured ? html`<span class="badge badge-gold">Featured</span>` : ""}` },
  { label: "Newest", className: "hide-mobile nowrap", sort: "newest", render: (p) => new Date(p.createdAt).toLocaleDateString("en-GB", { day: "numeric", month: "short" }) }
];

async function archive(p, ask = true) {
  if (ask && !(await confirmDialog({ title: "Archive product?", message: `Archive ${p.name}? It will disappear from the store but old orders keep it.`, confirmLabel: "Archive" }))) return;
  try {
    await adminApi.products.archive(p.id);
    toast.success(`${p.name} archived`);
    table.reload();
  } catch (error) { toast.fromError(error); }
}

async function unarchive(p) {
  try {
    await adminApi.products.unarchive(p.id);
    toast.success(`${p.name} is active again`);
    table.reload();
  } catch (error) { toast.fromError(error); }
}

async function remove(p) {
  const answer = await confirmDialog({ title: "Delete product?", message: `Delete ${p.name} permanently? This cannot be undone.`, confirmLabel: "Delete", extraLabel: "Archive instead", danger: true });
  if (answer === "extra") return archive(p, false);
  if (!answer) return;
  try {
    await adminApi.products.delete(p.id);
    toast.success(`${p.name} deleted`);
    table.reload();
  } catch (error) { toast.fromError(error); }
}

function bulk(action) {
  const status = action === "set_status";
  const options = status ? [["active", "Active"], ["draft", "Draft"], ["archived", "Archived"]] : categories.filter((c) => c.active).map((c) => [c.id, c.name]);
  const count = plural(selected.length, "product");
  const modal = openModal({
    title: status ? "Set status" : "Change category",
    content: html`<div class="field"><label for="bulk-value">${status ? "New status" : "New category"}</label><select class="select" id="bulk-value">${options.map(([value, text]) => html`<option value="${value}">${text}</option>`)}</select></div>
      <p>This will change <strong>${count}</strong>.</p><div class="modal-actions"><button type="button" class="btn btn-ghost" data-close data-autofocus>Cancel</button><button type="button" class="btn btn-primary" data-apply>Apply to ${count}</button></div>`
  });
  modal.element.querySelector("[data-apply]").addEventListener("click", async () => {
    const value = modal.element.querySelector("select").value, ids = [...selected];
    modal.close();
    try {
      const result = await adminApi.products.bulk({ ids, action, value });
      toast.success(`${plural(result.updated, "product")} updated`);
      table.reload({ reset: true });
    } catch (error) { toast.fromError(error); }
  });
}

const add = () => openProductForm(null, () => table.reload());

function productsTab(root) {
  const select = (name, label, options) => html`<select class="select" data-filter="${name}" aria-label="${label}">${options.map(([value, text]) => html`<option value="${value}" ${filters[name] === value ? "selected" : ""}>${text}</option>`)}</select>`;
  render(root, html`<div class="toolbar">
      <input class="input search-box" type="search" data-filter="q" placeholder="Search name, SKU or ID" aria-label="Search products" value="${filters.q || ""}">
      ${select("category", "Category", [["", "All categories"], ...categories.map((c) => [c.id, c.name])])}
      ${select("status", "Status", [["", "All statuses"], ["active", "Active"], ["draft", "Draft"], ["archived", "Archived"]])}
      ${select("stockStatus", "Stock", [["", "All stock"], ["in_stock", "In stock"], ["low_stock", "Low stock"], ["out_of_stock", "Out of stock"]])}
      <select class="select" data-bulk aria-label="Bulk actions" disabled><option value="">Bulk actions</option><option value="set_status">Set status…</option><option value="set_category">Change category…</option></select>
      <button type="button" class="btn btn-gold push" data-add-product>${icon("plus", 18)} Add Product</button></div><div data-table></div>`);
  const bulkSelect = root.querySelector("[data-bulk]");
  selected = [];
  table = createTable(root.querySelector("[data-table]"), {
    columns, sort: "newest", selectable: true,
    load: ({ page, sort }) => adminApi.products.list({ ...filters, sort, page, pageSize: CONFIG.ADMIN_PAGE_SIZE }),
    onSelect(ids) {
      selected = ids;
      bulkSelect.disabled = !ids.length;
      bulkSelect.options[0].textContent = ids.length ? `Bulk actions (${ids.length})` : "Bulk actions";
    },
    actions: (p) => [{ name: "edit", label: "Edit", icon: "pencil" }, p.status === "archived" ? { name: "unarchive", label: "Unarchive", icon: "archive-restore" } : { name: "archive", label: "Archive", icon: "archive" }, { name: "delete", label: "Delete", icon: "trash-2", danger: true }],
    onAction(name, p) {
      if (name === "edit") openProductForm(p.id, () => table.reload());
      else if (name === "archive") archive(p);
      else if (name === "unarchive") unarchive(p);
      else remove(p);
    },
    empty: () => Object.values(filters).some(Boolean)
      ? { icon: "search", title: "No products match", text: "Try other filters.", action: { label: "Clear filters", name: "clear-filters" }, level: 3 }
      : { icon: "package", title: "Add your first product", action: { label: "Add Product", name: "add-first", variant: "btn-gold" }, level: 3 }
  });
  const search = debounce(() => table.reload({ reset: true }), 300);
  root.querySelectorAll("[data-filter]").forEach((input) => input.addEventListener(input.type === "search" ? "input" : "change", () => {
    filters[input.dataset.filter] = input.value.trim();
    input.type === "search" ? search() : table.reload({ reset: true });
  }));
  bulkSelect.addEventListener("change", () => { const action = bulkSelect.value; bulkSelect.value = ""; if (action) bulk(action); });
}

async function init() {
  await initAdmin({ title: "Products", active: "products" });
  try { categories = (await adminApi.categories.list()).items; } catch (error) { toast.fromError(error); }
  render(box, html`<div data-tabs>${tabsHtml([["products", "Products"], ["categories", "Categories"]], readQuery().tab === "categories" ? "categories" : "products")}</div><div data-view></div>`);
  const view = box.querySelector("[data-view]");
  const show = async (tab) => {
    // A fresh element drops the previous tab's event listeners.
    const root = document.createElement("div");
    view.replaceChildren(root);
    if (tab === "categories") mountCategories(root);
    else {
      try { categories = (await adminApi.categories.list()).items; } catch { /* keep the old list */ }
      productsTab(root);
      delegate(root, "click", "[data-add-product], [data-action='add-first']", add);
      delegate(root, "click", "[data-action='clear-filters']", () => { Object.keys(filters).forEach((k) => delete filters[k]); show("products"); });
    }
  };
  bindTabs(box.querySelector("[data-tabs]"), (tab) => { updateQuery({ tab: tab === "categories" ? tab : "" }, { replace: true }); show(tab); });
  const query = readQuery();
  await show(query.tab === "categories" ? "categories" : "products");
  // Deep links from the dashboard and analytics.
  if (query.action === "add") add();
  if (query.edit) openProductForm(query.edit, () => table.reload());
  if (query.action || query.edit) updateQuery({ action: "", edit: "" }, { replace: true });
}

init();
