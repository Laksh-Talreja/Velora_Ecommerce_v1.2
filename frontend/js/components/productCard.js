// Product card (Section 5.2). Buttons are handled by productActions.js.
import { html, icon, asset, page } from "../core/dom.js";
import { formatPKR } from "../core/format.js";
import { state } from "../core/state.js";
import { productBadges } from "./badges.js";
import { starsHtml } from "./stars.js";

export function priceHtml(p) {
  return p.salePrice
    ? html`<span class="price">${formatPKR(p.salePrice)}</span> <span class="price price-old">${formatPKR(p.price)}</span>`
    : html`<span class="price">${formatPKR(p.price)}</span>`;
}

export const productUrl = (id) => page(`product.html?id=${encodeURIComponent(id)}`);

export function productCard(p, { reason = "", rank = 0, footer = "" } = {}) {
  const out = p.stockStatus === "out_of_stock";
  const saved = state.get("wishlistIds").includes(p.id);
  const compared = state.get("compareIds").includes(p.id);
  return html`<article class="product-card ${out ? "is-out" : ""}" data-card="${p.id}">
    <div class="card-media">
      <a href="${productUrl(p.id)}" tabindex="-1" aria-hidden="true">
        <img src="${asset(p.images[0])}" alt="${p.name}" loading="lazy" width="400" height="500">
        ${p.images[1] ? html`<img class="img-hover" src="${asset(p.images[1])}" alt="" loading="lazy" width="400" height="500">` : ""}
      </a>
      <div class="card-badges">${productBadges(p)}</div>
      <button type="button" class="btn-icon card-wish ${saved ? "is-saved" : ""}" data-action="wishlist" data-id="${p.id}" aria-pressed="${saved}"
        aria-label="${saved ? "Remove from wishlist" : "Add to wishlist"}" title="Wishlist">${icon("heart", 20, "icon-heart")}</button>
      ${rank ? html`<span class="card-rank" aria-label="Rank ${rank}">${rank}</span>` : ""}
      <div class="card-actions">
        ${out ? html`<button type="button" class="btn btn-primary btn-sm card-add-text" disabled>Out of Stock</button>`
          : html`<button type="button" class="btn btn-primary card-add-text" data-action="add-cart" data-id="${p.id}">Add to Cart</button>
            <button type="button" class="btn-icon card-add-icon" data-action="add-cart" data-id="${p.id}" aria-label="Add ${p.name} to cart" title="Add to Cart">${icon("shopping-bag")}</button>`}
        <button type="button" class="btn-icon card-compare ${compared ? "is-on" : ""}" data-action="compare" data-id="${p.id}" aria-pressed="${compared}"
          aria-label="${compared ? "Remove from compare" : "Add to compare"}" title="Compare">${icon(compared ? "check" : "columns-3")}</button>
      </div>
    </div>
    <div class="card-body">
      <span class="caption muted">${p.categoryName}</span>
      <h3 class="card-name"><a href="${productUrl(p.id)}">${p.name}</a></h3>
      ${p.ratingCount > 0 ? html`<span class="card-rating">${starsHtml(p.ratingAvg, 14)} (${p.ratingCount})</span>` : ""}
      <div class="price-row">${priceHtml(p)}</div>
      ${reason ? html`<span class="reason">${icon("sparkles", 14)} ${reason}</span>` : ""}
    </div>
    ${footer ? html`<div class="card-foot">${footer}</div>` : ""}
  </article>`;
}
