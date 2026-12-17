// Slide-in bag on the right (Section 4.3).
import { $, el, html, icon, render, page } from "../core/dom.js";
import { formatPKR } from "../core/format.js";
import { cartApi } from "../api/cart.js";
import { openLayer } from "./modal.js";
import { skeletons, showSkeleton } from "./skeleton.js";
import { emptyState, renderError } from "./emptyState.js";
import { freeShippingBar, lineItem, bindCartActions } from "./cartParts.js";

let root, body, foot, title, release, current = null;

function build() {
  if (root) return;
  root = $("#cart-drawer");
  if (!root) { root = el("div", { id: "cart-drawer" }); document.body.append(root); }
  root.hidden = true;
  render(root, html`<div class="overlay" data-close-drawer></div>
    <aside class="drawer drawer-right" role="dialog" aria-modal="true" aria-label="Your bag">
      <div class="drawer-head"><h2 data-title>Your Bag</h2><button type="button" class="btn-icon" data-close-drawer aria-label="Close bag" data-autofocus>${icon("x")}</button></div>
      <div class="drawer-body" data-body></div><div class="drawer-foot" data-foot></div></aside>`);
  body = root.querySelector("[data-body]");
  foot = root.querySelector("[data-foot]");
  title = root.querySelector("[data-title]");
  root.addEventListener("click", (event) => { if (event.target.closest("[data-close-drawer]")) close(); });
  bindCartActions(root, { onCart: show, onFail: () => current && show(current) });
}

function show(cart) {
  current = cart;
  title.textContent = `Your Bag (${cart.itemCount})`;
  const undo = cart.canUndo ? html`<button type="button" class="btn btn-ghost" data-undo>${icon("undo-2", 18)} Undo: ${cart.undoLabel}</button>` : "";
  if (!cart.items.length) {
    render(body, html`${emptyState({ icon: "shopping-bag", title: "Your bag is empty", action: { label: "Continue Shopping", href: page("catalog.html") }, level: 3 })}<div class="center">${undo}</div>`);
    foot.hidden = true;
    return;
  }
  render(body, html`${freeShippingBar(cart)}${cart.items.map(lineItem)}<div>${undo}</div>`);
  foot.hidden = false;
  render(foot, html`<div class="summary-row"><strong>Subtotal</strong><strong class="price">${formatPKR(cart.subtotal)}</strong></div>
    <span class="small muted">Shipping and discounts are applied at checkout</span>
    <a class="btn btn-outline" href="${page("cart.html")}">View Cart</a>
    <a class="btn btn-gold" href="${page("checkout.html")}">Checkout</a>`);
}

async function load() {
  foot.hidden = true;
  const stop = showSkeleton(body, skeletons.rows(3));
  try {
    const cart = await cartApi.get();
    stop();
    show(cart);
  } catch (error) {
    stop();
    renderError(body, error, () => { body.innerHTML = ""; load(); }, "Couldn't load your bag");
  }
}

function open(cart) {
  build();
  if (root.hidden) {
    root.hidden = false;
    body.innerHTML = "";
    release = openLayer(root, close);
  }
  if (cart) show(cart);
  else load();
}

function close() {
  if (!root || root.hidden) return;
  root.hidden = true;
  release?.();
}

export const cartDrawer = { open, close };
