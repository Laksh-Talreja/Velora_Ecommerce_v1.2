// Product comparison table (Section 5.7).
import { $, html, icon, render, asset, page, delegate } from "../core/dom.js";
import { initHeader } from "../components/header.js";
import { compareApi } from "../api/compare.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { emptyState } from "../components/emptyState.js";
import { confirmDialog } from "../components/modal.js";
import { priceHtml, productUrl } from "../components/productCard.js";
import { starsHtml } from "../components/stars.js";
import { toast } from "../components/toast.js";
import { checkbox } from "../components/forms.js";

const root = $("#compare");
let data = null;
let differencesOnly = false;
const price = (p) => p.salePrice || p.price;
const availability = { in_stock: "In stock", low_stock: "Low stock", out_of_stock: "Out of stock" };

function tableRows(items) {
  const lowest = Math.min(...items.map(price));
  const labels = [...new Set(items.flatMap((p) => p.specs.map((s) => s.label)))];
  return [
    // Display-only highlighting of the lowest price.
    { label: "Price", values: items.map(price), cells: items.map((p) => html`${priceHtml(p)}${price(p) === lowest ? html`<br><span class="badge badge-gold">Lowest price</span>` : ""}`) },
    { label: "Category", values: items.map((p) => p.categoryName) },
    { label: "Rating", values: items.map((p) => `${p.ratingAvg}/${p.ratingCount}`), cells: items.map((p) => p.ratingCount ? html`${starsHtml(p.ratingAvg, 14)} ${p.ratingAvg} (${p.ratingCount})` : "—") },
    { label: "Availability", values: items.map((p) => availability[p.stockStatus]) },
    { label: "Variants", values: items.map((p) => p.variants.map((v) => v.label).join(", ")) },
    ...labels.map((label) => ({ label, values: items.map((p) => p.specs.find((s) => s.label === label)?.value || "—") }))
  ];
}

function draw() {
  const items = data.items;
  const category = items[0]?.categoryName.toLowerCase() || "";
  $("#subtitle").textContent = items.length >= 2 ? `Comparing ${items.length} ${category}` : "";
  if (items.length < 2) {
    render(root, html`${emptyState({ icon: "columns-3", title: "Select at least 2 products to compare", text: items.length ? `${items[0].name} is selected. Add one more from the same category.` : "Use the compare button on any product card.",
      action: { label: "Browse products", href: page(data.category ? `catalog.html?category=${data.category}` : "catalog.html"), variant: "btn-gold" } })}
      ${items.length ? html`<p class="center"><button type="button" class="btn btn-ghost" data-clear>Clear Comparison</button></p>` : ""}`);
    return;
  }
  const rows = tableRows(items).filter((r) => !differencesOnly || new Set(r.values).size > 1);
  render(root, html`<div class="row-between" style="margin-bottom:16px"><div class="switch">${checkbox("differences", "Show differences only", differencesOnly)}</div>
      <div class="row">${items.length < 3 ? html`<a class="btn btn-outline" href="${page(`catalog.html?category=${data.category}`)}">${icon("plus", 18)} Add another product</a>` : ""}
      <button type="button" class="btn btn-ghost" data-clear>Clear Comparison</button></div></div>
    <div class="table-wrap"><table class="table compare-table">
      <thead><tr><th scope="col">Product</th>${items.map((p) => html`<th scope="col"><a href="${productUrl(p.id)}"><img src="${asset(p.images[0])}" alt="${p.name}"><strong>${p.name}</strong></a><div>${priceHtml(p)}</div>
        <div class="stack" style="gap:8px;margin-top:8px">${p.stockStatus === "out_of_stock" ? html`<button type="button" class="btn btn-gold btn-sm" disabled>Out of Stock</button>` : html`<button type="button" class="btn btn-gold btn-sm" data-action="add-cart" data-id="${p.id}">Add to Cart</button>`}
        <button type="button" class="btn btn-ghost btn-sm" data-drop="${p.id}">Remove</button></div></th>`)}</tr></thead>
      <tbody>${rows.length ? rows.map((r) => html`<tr><td>${r.label}</td>${(r.cells || r.values).map((c) => html`<td>${c}</td>`)}</tr>`) : html`<tr><td>—</td><td colspan="${items.length}">These products have no differences.</td></tr>`}</tbody></table></div>`);
}

const show = (next) => { data = next; draw(); };
const load = () => loadInto(root, { skeleton: skeletons.rows(6), load: () => compareApi.get(), show });

async function init() {
  await initHeader({ hideTray: true });
  delegate(root, "change", '[name="differences"]', (event, input) => { differencesOnly = input.checked; draw(); root.querySelector('[name="differences"]').focus(); });
  delegate(root, "click", "[data-drop]", async (event, button) => {
    try { show(await compareApi.remove(button.dataset.drop)); } catch (error) { toast.fromError(error); }
  });
  delegate(root, "click", "[data-clear]", async () => {
    if (!(await confirmDialog({ title: "Clear comparison?", message: "Remove all products from the comparison?", confirmLabel: "Clear Comparison", danger: true }))) return;
    try { show(await compareApi.clear()); } catch (error) { toast.fromError(error); }
  });
  load();
}

init();
