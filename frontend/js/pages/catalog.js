// Catalog and search results. The URL is the single source of truth (Section 5.3).
import { $, html, icon, render, el, delegate } from "../core/dom.js";
import { readQuery, updateQuery } from "../core/router.js";
import { plural } from "../core/format.js";
import { CONFIG } from "../config.js";
import { initHeader } from "../components/header.js";
import { productsApi } from "../api/products.js";
import { renderGrid, loadRow } from "../components/productGrid.js";
import { skeletons, showSkeleton } from "../components/skeleton.js";
import { emptyState, renderError } from "../components/emptyState.js";
import { renderPagination } from "../components/pagination.js";
import { renderBreadcrumbs } from "../components/breadcrumbs.js";
import { filtersHtml, bindFilters, activeChips, chipsHtml, FILTER_KEYS } from "../components/filters.js";
import { openLayer } from "../components/modal.js";

let categories = [];
let lastData = { priceRange: { min: 0, max: 0 }, variantLabels: [], total: 0 };
let requestNumber = 0;
let firstLoad = true;
let sheet = null; // mobile filter sheet
const tracked = new Set();

const clearPatch = () => Object.fromEntries(FILTER_KEYS.map((k) => [k, ""]));

function change(patch) {
  updateQuery({ page: "", ...patch });
  load();
}
const reset = () => change(clearPatch()); // keeps q and sort

function pageTitle(query) {
  if (query.q) return `Results for "${query.q}"`;
  if (query.category) return categories.find((c) => c.id === query.category)?.name || "Products";
  if (query.isNew === "1") return "New Arrivals";
  if (query.sale === "1") return "Sale";
  return "All Products";
}

function drawHeading(query) {
  const title = pageTitle(query);
  $("#title").textContent = title;
  document.title = `${title} — Velora`;
  render($("#breadcrumbs"), renderBreadcrumbs([{ label: title }]));
  $("#sort").value = query.sort || "featured";
  const chips = activeChips(query, categories);
  render($("#chips"), chipsHtml(chips));
  $("#chips").hidden = !chips.length;
  render($("#filter-button"), html`${icon("sliders-horizontal", 18)} Filters ${chips.length ? html`<span class="badge badge-new">${chips.length}</span>` : ""}`);
}

function drawFilters(box) {
  const focused = box.contains(document.activeElement) ? { name: document.activeElement.name, value: document.activeElement.value } : null;
  render(box, filtersHtml({ query: readQuery(), categories, ...lastData }));
  bindFilters(box, { onChange: change, onReset: reset });
  if (focused?.name) {
    const again = [...box.querySelectorAll(`[name="${focused.name}"]`)].find((n) => n.type === "number" || n.value === focused.value);
    again?.focus({ preventScroll: true });
  }
}

function openSheet() {
  const wrap = el("div");
  render(wrap, html`<div class="overlay" data-close></div><aside class="drawer drawer-left" role="dialog" aria-modal="true" aria-label="Filters">
    <div class="drawer-head"><h2>Filters</h2><button type="button" class="btn-icon" data-close aria-label="Close filters">${icon("x")}</button></div>
    <div class="drawer-body"></div><div class="drawer-foot"><button type="button" class="btn btn-gold" data-close data-show></button></div></aside>`);
  document.body.append(wrap);
  const body = wrap.querySelector(".drawer-body");
  drawFilters(body);
  wrap.querySelector("[data-show]").textContent = `Show ${plural(lastData.total, "result")}`;
  let release = () => {};
  const close = () => { release(); wrap.remove(); sheet = null; };
  wrap.addEventListener("click", (event) => { if (event.target.closest("[data-close]")) close(); });
  release = openLayer(wrap, close);
  sheet = { body, button: wrap.querySelector("[data-show]") };
}

async function load({ scroll = false } = {}) {
  const query = readQuery();
  const mine = ++requestNumber;
  const grid = $("#grid"), results = $("#results"), popular = $("#popular");
  drawHeading(query);
  popular.hidden = true;
  let stop = () => {};
  if (firstLoad) stop = showSkeleton(grid, skeletons.cards(12));
  else results.classList.add("is-busy");
  if (query.category && !tracked.has(query.category)) {
    tracked.add(query.category);
    productsApi.trackEvent({ type: "category_view", category: query.category }).catch(() => {});
  }
  try {
    const data = await productsApi.list({ ...query, pageSize: CONFIG.PAGE_SIZE });
    stop();
    if (mine !== requestNumber) return;
    lastData = data;
    firstLoad = false;
    results.classList.remove("is-busy");
    const from = data.total ? (data.page - 1) * data.pageSize + 1 : 0;
    $("#count").textContent = `Showing ${from}–${from ? from + data.items.length - 1 : 0} of ${plural(data.total, "product")}`;
    drawFilters($("#filters"));
    if (sheet) { drawFilters(sheet.body); sheet.button.textContent = `Show ${plural(data.total, "result")}`; }
    if (data.items.length) renderGrid(grid, data.items);
    else {
      render(grid, emptyState({ icon: "package-x", title: "No products found", text: "Try removing some filters or searching another word.", action: { label: "Clear filters", name: "clear-filters" } }));
      loadRow(popular, { title: "Popular products", query: { type: "popular", limit: 4 } });
    }
    renderPagination($("#pagination"), data, (number) => { updateQuery({ page: number > 1 ? number : "" }); load({ scroll: true }); });
    if (scroll) $("#title").scrollIntoView({ behavior: "smooth", block: "start" });
  } catch (error) {
    stop();
    if (mine !== requestNumber) return;
    results.classList.remove("is-busy");
    firstLoad = true;
    $("#count").textContent = "";
    $("#pagination").innerHTML = "";
    renderError(grid, error, () => { grid.innerHTML = ""; load(); }, "We couldn't load products");
  }
}

async function init() {
  ({ categories } = await initHeader());
  $("#sort").addEventListener("change", (event) => change({ sort: event.target.value }));
  $("#filter-button").addEventListener("click", openSheet);
  delegate($("#chips"), "click", "[data-chip]", (event, button) => change(activeChips(readQuery(), categories)[Number(button.dataset.chip)].patch));
  delegate($("#chips"), "click", "[data-clear-all]", reset);
  // "Clear filters" on the empty state also drops the search word, so something shows again.
  delegate($("#grid"), "click", '[data-action="clear-filters"]', () => change({ ...clearPatch(), q: "" }));
  window.addEventListener("popstate", () => load());
  drawFilters($("#filters"));
  load();
}

init();
