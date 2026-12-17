// Catalog filter sidebar (and mobile sheet). Every change is reported as a URL patch.
import { html, icon, debounce } from "../core/dom.js";
import { formatPKR } from "../core/format.js";
import { checkbox } from "./forms.js";

export const FILTER_KEYS = ["category", "minPrice", "maxPrice", "size", "inStock", "sale", "isNew", "isFeatured"];
const sizesOf = (query) => (query.size ? query.size.split(",") : []);

export function filtersHtml({ query, categories, priceRange, variantLabels }) {
  const chosen = sizesOf(query);
  const labels = [...new Set([...variantLabels, ...chosen])];
  const showSizes = labels.length && !(labels.length === 1 && labels[0] === "Standard");
  const { min, max } = priceRange;
  const radio = (value, text) => html`<label class="check"><input type="radio" name="category" value="${value}" ${(query.category || "") === value ? "checked" : ""}><span>${text}</span></label>`;
  return html`<form class="filter-form" novalidate>
    <fieldset class="filter-group"><legend>Category</legend>${radio("", "All")}${categories.map((c) => radio(c.id, c.name))}</fieldset>
    <fieldset class="filter-group"><legend>Price (PKR)</legend>
      <div class="input-group"><input class="input" type="number" name="minPrice" min="0" placeholder="${min}" value="${query.minPrice || ""}" aria-label="Minimum price">
        <input class="input" type="number" name="maxPrice" min="0" placeholder="${max}" value="${query.maxPrice || ""}" aria-label="Maximum price"></div>
      <div class="range"><input type="range" data-range="minPrice" min="${min}" max="${max}" step="100" value="${query.minPrice || min}" aria-label="Minimum price slider">
        <input type="range" data-range="maxPrice" min="${min}" max="${max}" step="100" value="${query.maxPrice || max}" aria-label="Maximum price slider"></div>
      <div class="row-between small muted"><span>${formatPKR(min)}</span><span>${formatPKR(max)}</span></div></fieldset>
    ${showSizes ? html`<fieldset class="filter-group"><legend>Size / Volume</legend><div class="size-chips">${labels.map((l) =>
      html`<label><input type="checkbox" name="size" value="${l}" ${chosen.includes(l) ? "checked" : ""}><span>${l}</span></label>`)}</div></fieldset>` : ""}
    <fieldset class="filter-group"><legend>Availability</legend><div class="switch">${checkbox("inStock", "In stock only", query.inStock === "1")}</div></fieldset>
    <fieldset class="filter-group"><legend>Offers</legend><div class="switch">${checkbox("sale", "On sale", query.sale === "1")}${checkbox("isNew", "New arrivals", query.isNew === "1")}</div></fieldset>
    <button type="button" class="btn btn-ghost" data-reset>Clear all filters</button></form>`;
}

export function bindFilters(root, { onChange, onReset }) {
  const form = root.querySelector("form");
  const priceChanged = debounce(() => onChange({ minPrice: form.minPrice.value, maxPrice: form.maxPrice.value }), 400);
  form.addEventListener("submit", (e) => e.preventDefault());
  form.addEventListener("input", (event) => {
    const input = event.target;
    if (input.dataset.range) {
      const key = input.dataset.range;
      const other = form.querySelector(`[data-range="${key === "minPrice" ? "maxPrice" : "minPrice"}"]`);
      // The two handles may not cross.
      if (key === "minPrice") input.value = Math.min(Number(input.value), Number(other.value));
      else input.value = Math.max(Number(input.value), Number(other.value));
      form[key].value = input.value === (key === "minPrice" ? input.min : input.max) ? "" : input.value;
      priceChanged();
    } else if (input.type === "number") priceChanged();
  });
  form.addEventListener("change", (event) => {
    const input = event.target;
    if (input.name === "category") onChange({ category: input.value, size: "" });
    else if (input.name === "size") onChange({ size: [...form.querySelectorAll('[name="size"]:checked')].map((n) => n.value).join(",") });
    else if (["inStock", "sale", "isNew"].includes(input.name)) onChange({ [input.name]: input.checked ? "1" : "" });
  });
  form.querySelector("[data-reset]").addEventListener("click", onReset);
}

/** Active filter chips: [{ label, patch }] */
export function activeChips(query, categories) {
  const chips = [];
  if (query.category) chips.push({ label: categories.find((c) => c.id === query.category)?.name || query.category, patch: { category: "", size: "" } });
  if (query.minPrice || query.maxPrice) {
    const label = query.minPrice && query.maxPrice ? `${formatPKR(query.minPrice)}–${Number(query.maxPrice).toLocaleString("en-PK")}`
      : query.minPrice ? `From ${formatPKR(query.minPrice)}` : `Up to ${formatPKR(query.maxPrice)}`;
    chips.push({ label, patch: { minPrice: "", maxPrice: "" } });
  }
  sizesOf(query).forEach((size) => chips.push({ label: `Size ${size}`, patch: { size: sizesOf(query).filter((s) => s !== size).join(",") } }));
  if (query.inStock) chips.push({ label: "In stock", patch: { inStock: "" } });
  if (query.sale) chips.push({ label: "On sale", patch: { sale: "" } });
  if (query.isNew) chips.push({ label: "New arrivals", patch: { isNew: "" } });
  if (query.isFeatured) chips.push({ label: "Featured", patch: { isFeatured: "" } });
  return chips;
}

export const chipsHtml = (chips) => chips.length ? html`${chips.map((chip, i) =>
  html`<span class="chip">${chip.label}<button type="button" data-chip="${i}" aria-label="Remove filter ${chip.label}">${icon("x", 14)}</button></span>`)}
  <button type="button" class="btn btn-ghost btn-sm" data-clear-all>Clear all</button>` : "";
