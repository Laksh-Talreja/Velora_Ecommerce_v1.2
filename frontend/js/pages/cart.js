// Shopping bag page (Section 5.5).
import { $, html, icon, render, asset, page, delegate } from "../core/dom.js";
import { formatPKR, plural } from "../core/format.js";
import { initHeader } from "../components/header.js";
import { cartApi } from "../api/cart.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { emptyState } from "../components/emptyState.js";
import { loadRow } from "../components/productGrid.js";
import { confirmDialog } from "../components/modal.js";
import { setLoading, showFieldError, clearFieldError } from "../components/forms.js";
import { toast } from "../components/toast.js";
import { freeShippingBar, lineItem, itemLink, itemQty, removeButton, summaryRows, bindCartActions, variantText } from "../components/cartParts.js";

const root = $("#cart");
let cart = null;
let rowMode = "";

const undoButton = () => cart.canUndo
  ? html`<button type="button" class="btn btn-outline btn-sm" data-undo>${icon("undo-2", 16)} Undo: ${cart.undoLabel}</button>`
  : html`<button type="button" class="btn btn-outline btn-sm" disabled>${icon("undo-2", 16)} Undo</button>`;

function recommendations(type) {
  if (rowMode === type) return;
  rowMode = type;
  loadRow($("#recommended"), { title: type === "popular" ? "Popular products" : "Recommended for You", showReason: type !== "popular", query: { type, limit: 4 } });
}

function draw(next) {
  cart = next;
  $("#title").textContent = `Shopping Bag (${plural(cart.itemCount, "item")})`;
  if (!cart.items.length) {
    render(root, html`${emptyState({ icon: "shopping-bag", title: "Your bag is empty", action: { label: "Continue Shopping", href: page("catalog.html"), variant: "btn-gold" } })}
      ${cart.canUndo ? html`<div class="center">${undoButton()}</div>` : ""}`);
    recommendations("popular");
    return;
  }
  recommendations("personalized");
  const typed = $("#code")?.value || "";
  render(root, html`<div class="two-col"><div>
      <div class="row-between">${undoButton()}<button type="button" class="btn btn-ghost danger" data-clear>Clear Cart</button></div>
      <div class="cart-cards">${cart.items.map(lineItem)}</div>
      <div class="cart-table table-wrap" style="margin-top:16px"><table class="table">
        <thead><tr><th>Product</th><th>Price</th><th>Quantity</th><th class="num">Total</th><th><span class="sr-only">Remove</span></th></tr></thead>
        <tbody>${cart.items.map((i) => html`<tr><td class="product-cell"><div class="product-cell-inner"><img class="thumb" src="${asset(i.image)}" alt="${i.name}">
            <div><a href="${itemLink(i)}"><strong>${i.name}</strong></a><div class="muted">${variantText(i.variantLabel)}</div>${i.issue ? html`<div class="danger-text" role="alert">${i.issue}</div>` : ""}</div></div></td>
          <td class="nowrap">${formatPKR(i.unitPrice)}</td><td>${itemQty(i)}</td><td class="num"><strong>${formatPKR(i.lineTotal)}</strong></td><td>${removeButton(i)}</td></tr>`)}</tbody></table></div>
      <p style="margin-top:16px"><a class="btn btn-ghost" href="${page("catalog.html")}">${icon("chevron-left", 18)} Continue Shopping</a></p>
    </div>
    <aside class="card sticky-card"><h3>Order Summary</h3>${freeShippingBar(cart)}
      <form id="discount-form" novalidate><div class="field" data-field="code"><label for="code">Discount code</label>
        <div class="input-group"><input class="input" id="code" name="code" value="${cart.discount ? "" : typed}" autocomplete="off"><button type="submit" class="btn btn-outline">Apply</button></div></div></form>
      ${cart.discount ? html`<p class="success-text">${cart.discount.code} applied: −${formatPKR(cart.discount.amount)}</p>
        <p><span class="chip">${cart.discount.code}<button type="button" data-remove-code aria-label="Remove discount code">${icon("x", 14)}</button></span></p>` : ""}
      ${summaryRows(cart)}
      ${cart.hasIssues ? html`<p class="danger-text small" role="alert">Fix the items marked in red before checking out.</p><button type="button" class="btn btn-gold btn-block btn-lg" disabled>Proceed to Checkout</button>`
        : html`<a class="btn btn-gold btn-block btn-lg" href="${page("checkout.html")}">Proceed to Checkout</a>`}
    </aside></div>`);
}

const load = () => loadInto(root, { skeleton: skeletons.rows(4), load: () => cartApi.get(), errorTitle: "Couldn't load your bag", show: draw });

async function applyCode(form) {
  const code = form.code.value.trim().toUpperCase();
  clearFieldError(form, "code");
  if (!code) { showFieldError(form, "code", "Enter a discount code."); return; }
  const button = form.querySelector("button");
  setLoading(button, true);
  try {
    draw(await cartApi.applyDiscount(code));
    toast.success(`Code ${code} applied`);
  } catch (error) {
    setLoading(button, false);
    showFieldError(form, "code", error.message);
  }
}

async function init() {
  await initHeader();
  bindCartActions(root, { onCart: draw, onFail: () => draw(cart) });
  root.addEventListener("submit", (event) => { event.preventDefault(); applyCode(event.target); });
  delegate(root, "click", "[data-remove-code]", async () => {
    try { draw(await cartApi.removeDiscount()); } catch (error) { toast.fromError(error); }
  });
  delegate(root, "click", "[data-clear]", async () => {
    if (!(await confirmDialog({ title: "Clear bag?", message: "Remove all items from your bag?", confirmLabel: "Clear Cart", danger: true }))) return;
    try { draw(await cartApi.clear()); } catch (error) { toast.fromError(error); }
  });
  // Changes made in the drawer or on a product card below must show here too.
  window.addEventListener("cart:updated", (event) => {
    const next = event.detail;
    if (cart && next?.items && JSON.stringify(next) !== JSON.stringify(cart)) queueMicrotask(() => draw(next));
  });
  load();
}

init();
