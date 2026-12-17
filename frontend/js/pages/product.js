// Product details page (Section 5.4).
import { $, html, icon, render, page, delegate } from "../core/dom.js";
import { readQuery } from "../core/router.js";
import { formatPKR, plural } from "../core/format.js";
import { initHeader } from "../components/header.js";
import { productsApi } from "../api/products.js";
import { cartApi } from "../api/cart.js";
import { contentApi } from "../api/content.js";
import { state } from "../core/state.js";
import { showSkeleton, skeletons, loadInto } from "../components/skeleton.js";
import { emptyState, renderError } from "../components/emptyState.js";
import { renderBreadcrumbs } from "../components/breadcrumbs.js";
import { mountGallery } from "../components/gallery.js";
import { mountReviews } from "../components/reviews.js";
import { loadRow } from "../components/productGrid.js";
import { starsHtml } from "../components/stars.js";
import { qtyStepper, bindQty, setQty } from "../components/qtyStepper.js";
import { mountVariantSelect, variantTitle, limitFor, colorImages, needsChoice, hasColors } from "../components/variantSelect.js";
import { priceHtml } from "../components/productCard.js";
import { tabsHtml, bindTabs, activateTab } from "../components/tabs.js";
import { cartDrawer } from "../components/cartDrawer.js";
import { setLoading } from "../components/forms.js";
import { toast } from "../components/toast.js";

const root = $("#product");
let product, config, picker = null, gallery = null;

const variant = () => (picker ? picker.variant() : needsChoice(product) ? null : product.variants[0]);

function chooseWord() {
  if (hasColors(product) && !picker?.sel.color) return "colour";
  return variantTitle(product.variantType).toLowerCase();
}

function stockLine() {
  const chosen = variant();
  if (!chosen && needsChoice(product) && product.totalStock > 0) {
    return html`<span class="dot"></span> ${product.totalStock} in stock across all options — choose ${/^[aeiou]/.test(chooseWord()) ? "an" : "a"} ${chooseWord()} to see availability`;
  }
  const stock = chosen ? chosen.stock : product.totalStock;
  if (stock === 0) return html`<span class="dot dot-out"></span> Out of stock`;
  if (stock <= config.lowStockThreshold) return html`<span class="dot dot-low"></span> Only ${stock} left`;
  return html`<span class="dot"></span> In stock`;
}

const ratingText = (average, count) => count
  ? html`${starsHtml(average, 18)} <a href="#reviews" data-to-reviews>${average} (${plural(count, "review")})</a>`
  : html`<a href="#reviews" data-to-reviews class="muted">No reviews yet</a>`;

function draw() {
  const p = product;
  const out = p.totalStock === 0;
  const saved = state.get("wishlistIds").includes(p.id), compared = state.get("compareIds").includes(p.id);
  render(root, html`<div class="two-col cols-55"><div id="gallery"></div>
    <div>
      <a class="caption gold-text" href="${page(`catalog.html?category=${p.category}`)}">${p.categoryName}</a>
      <h1>${p.name}</h1>
      <div class="row" id="rating">${ratingText(p.ratingAvg, p.ratingCount)}</div>
      <div class="product-price">${priceHtml(p)} ${p.salePrice ? html`<span class="badge badge-sale">Sale</span>` : ""}</div>
      ${p.salePrice ? html`<p class="success-text">You save ${formatPKR(p.price - p.salePrice)}</p>` : ""}
      <p class="stock-line" id="stock" role="status">${stockLine()}</p>
      <p>${p.shortDescription}</p>
      ${needsChoice(p) ? html`<div id="variant-field" data-testid="variant-field"></div>` : ""}
      <div class="field"><span class="field-label">Quantity</span><div>${qtyStepper({ value: 1, max: Math.max(1, limitFor(p, variant())) })}</div></div>
      <div class="stack">
        <button type="button" class="btn btn-gold btn-lg btn-block" id="add" ${out ? "disabled" : ""}>${icon("shopping-bag")} ${out ? "Out of Stock" : "Add to Cart"}</button>
        <div class="row">
          <button type="button" class="btn btn-outline ${saved ? "is-saved" : ""}" data-action="wishlist" data-id="${p.id}" aria-pressed="${saved}">${icon("heart", 18, "icon-heart")} <span data-label>${saved ? "Saved to Wishlist" : "Add to Wishlist"}</span></button>
          <button type="button" class="btn btn-outline" data-action="compare" data-id="${p.id}" aria-pressed="${compared}">${icon("columns-3", 18)} <span data-label>${compared ? "In Compare ✓" : "Add to Compare"}</span></button>
        </div>
        <div class="small muted"><div class="row">${icon("truck", 16)} Free shipping over ${formatPKR(config.freeShippingThreshold)}</div><div class="row">${icon("rotate-ccw", 16)} 7-day easy returns</div></div>
      </div>
    </div></div>`);
  picker = null;
  const box = $("#variant-field");
  if (box) {
    picker = mountVariantSelect(box, p, { onChange: onSelectionChange });
    $("#stock").replaceChildren();
    render($("#stock"), stockLine());
  }
  lastColor = picker?.sel.color ?? null;
  gallery = mountGallery($("#gallery"), p, lastColor ? colorImages(p, lastColor) : p.images);
  const qty = root.querySelector(".qty");
  setQty(qty, 1, Math.max(1, limitFor(p, variant())));
}

let lastColor = null;
function onSelectionChange(sel, chosen) {
  render($("#stock"), stockLine());
  if (sel.color !== lastColor) { lastColor = sel.color; gallery.setImages(colorImages(product, sel.color)); }
  const box = root.querySelector(".qty");
  setQty(box, Number(box.querySelector("input").value), Math.max(1, limitFor(product, chosen)));
}

async function addToCart(button) {
  if (picker && !picker.check()) return;
  const chosen = variant();
  setLoading(button, true);
  try {
    cartDrawer.open(await cartApi.add({ productId: product.id, variantId: chosen.id, quantity: Number(root.querySelector(".qty input").value) }));
  } catch (error) { toast.fromError(error); }
  setLoading(button, false);
}

function stickyBar() {
  if (product.totalStock === 0) return;
  const bar = $("#sticky-buy");
  render(bar, html`<div class="sticky-buy" hidden><div><strong>${product.name}</strong>${priceHtml(product)}</div><button type="button" class="btn btn-gold">Add to Cart</button></div>`);
  const inner = bar.firstElementChild;
  const button = inner.querySelector("button");
  button.addEventListener("click", () => addToCart(button));
  const main = $("#add");
  const update = () => {
    const hidden = main.getBoundingClientRect().bottom > 0;
    inner.hidden = hidden;
    document.body.classList.toggle("has-sticky-buy", !hidden && window.innerWidth < 700);
  };
  window.addEventListener("scroll", update, { passive: true });
}

function tabs() {
  const box = $("#product-tabs");
  box.hidden = false;
  render(box, html`${tabsHtml([["description", "Description"], ["specs", "Specifications"], ["shipping", "Shipping & Returns"]], "description", "Product information")}<div id="tab-panel" role="tabpanel"></div>`);
  const panel = $("#tab-panel");
  const show = (key) => {
    panel.innerHTML = "";
    panel.dataset.tab = key;
    if (key === "description") {
      const items = product.descriptionFormat === "bullets" ? (product.descriptionItems?.length ? product.descriptionItems : String(product.description).split("\n").filter(Boolean)) : [];
      render(panel, items.length
        ? html`<ul class="narrow desc-list" style="margin-left:0" data-testid="description-bullets">${items.map((x) => html`<li>${x}</li>`)}</ul>`
        : html`<p class="narrow" style="margin-left:0" data-testid="description-paragraph">${product.description}</p>`);
    }
    else if (key === "specs") render(panel, html`<div class="table-wrap narrow" style="margin-left:0"><table class="table table-zebra"><tbody>${product.specs.map((s) => html`<tr><th scope="row">${s.label}</th><td>${s.value}</td></tr>`)}</tbody></table></div>`);
    else loadInto(panel, {
      skeleton: skeletons.rows(3), load: () => contentApi.page("shipping-returns"),
      show: (data) => { if (panel.dataset.tab === key) render(panel, data.sections.map((s) => html`<h4>${s.heading}</h4><p>${s.text}</p>`)); }
    });
  };
  bindTabs(box, show);
  activateTab(box, "description");
  show("description");
}

function rows() {
  const id = product.id;
  loadRow($("#complete-look"), { title: "Complete the Look", showReason: true, query: { type: "complete_the_look", productId: id, limit: 4 } });
  loadRow($("#also-like"), { title: "You May Also Like", query: { type: "also_like", productId: id, limit: 4 } });
  // productId lets the backend leave the current product out of the row.
  loadRow($("#recently"), { title: "Recently Viewed", query: { type: "recently_viewed", productId: id, limit: 4 } });
}

function unavailable() {
  render(root, emptyState({ icon: "package-x", title: "This product isn't available", action: { label: "Back to catalog", href: page("catalog.html") }, level: 1 }));
}

async function load() {
  const id = readQuery().id;
  if (!id) { unavailable(); return; }
  const stop = showSkeleton(root, skeletons.product());
  try {
    ({ product } = await productsApi.get(id));
    stop();
    if (product.status !== "active") { unavailable(); return; }
  } catch (error) {
    stop();
    if (error.code === "NOT_FOUND") unavailable();
    else renderError(root, error, () => { root.innerHTML = ""; load(); });
    return;
  }
  picker = null; lastColor = null;
  document.title = `${product.name} — Velora`;
  render($("#breadcrumbs"), renderBreadcrumbs([{ label: product.categoryName, href: page(`catalog.html?category=${product.category}`) }, { label: product.name }]));
  draw();
  tabs();
  mountReviews($("#reviews"), product, { onSummary: (s) => render($("#rating"), ratingText(s.average, s.count)) });
  stickyBar();
  rows();
}

async function init() {
  ({ config } = await initHeader());
  bindQty(root);
  delegate(root, "click", "#add", (event, button) => addToCart(button));
  delegate(root, "click", "[data-to-reviews]", (event) => { event.preventDefault(); $("#reviews").scrollIntoView({ behavior: "smooth" }); });
  load();
}

init();
