// Pieces shared by the cart drawer, cart page and checkout summaries.
import { html, icon, asset, page, delegate, debounce } from "../core/dom.js";
import { formatPKR } from "../core/format.js";
import { cartApi } from "../api/cart.js";
import { qtyStepper, bindQty } from "./qtyStepper.js";
import { toast } from "./toast.js";

export function freeShippingBar(cart) {
  const spent = cart.subtotal - (cart.discount?.amount || 0);
  const goal = spent + cart.freeShippingRemaining;
  // Only the bar width is worked out here; the amounts come from the backend.
  const percent = cart.freeShippingRemaining === 0 ? 100 : Math.round((spent / goal) * 100);
  return html`<div class="field"><span class="small">${cart.freeShippingRemaining > 0
    ? `Add ${formatPKR(cart.freeShippingRemaining)} more for free shipping`
    : "You've unlocked free shipping"}</span>
    <div class="progress"><span style="width:${percent}%"></span></div></div>`;
}

export const lineKey = (item) => `${item.productId}|${item.variantId}`;
export const showVariant = (label) => label && label !== "Standard";

export const variantText = (label) => (showVariant(label) ? (/^\d{2}$/.test(label) ? `Size ${label}` : label) : "");

export const itemLink = (item) => page(`product.html?id=${encodeURIComponent(item.productId)}`);

export function removeButton(item) {
  return html`<button type="button" class="btn-icon" data-remove="${lineKey(item)}" aria-label="Remove ${item.name}" title="Remove">${icon("trash-2", 18)}</button>`;
}

export const itemQty = (item) => qtyStepper({ value: item.quantity, max: item.maxQuantity || item.quantity, key: lineKey(item), label: `Quantity of ${item.name}` });

export function lineItem(item) {
  return html`<div class="line-item">
    <a href="${itemLink(item)}"><img src="${asset(item.image)}" alt="${item.name}" loading="lazy" width="72" height="90"></a>
    <div><a href="${itemLink(item)}"><strong>${item.name}</strong></a>
      <div class="small muted">${variantText(item.variantLabel)}</div>
      <div class="small">${formatPKR(item.unitPrice)}</div>
      ${item.issue ? html`<div class="small danger-text" role="alert">${item.issue}</div>` : ""}
      <div class="line-controls">${itemQty(item)}<strong class="price">${formatPKR(item.lineTotal)}</strong>${removeButton(item)}</div>
    </div></div>`;
}

export function summaryRows(cart) {
  return html`<div class="summary-row"><span>Subtotal</span><span class="price">${formatPKR(cart.subtotal)}</span></div>
    ${cart.discount ? html`<div class="summary-row success-text"><span>Discount (${cart.discount.code})</span><span class="price">−${formatPKR(cart.discount.amount)}</span></div>` : ""}
    <div class="summary-row"><span>Shipping</span><span class="price">${cart.shipping ? formatPKR(cart.shipping) : "Free"}</span></div>
    <div class="summary-row summary-total"><span>Total</span><span class="price">${formatPKR(cart.total)}</span></div>`;
}

/**
 * Handles quantity, remove and undo clicks inside root.
 * onCart(cart) re-renders from the latest response; onFail() restores the screen.
 */
export function bindCartActions(root, { onCart, onFail }) {
  const timers = new Map();
  const send = async (key, quantity) => {
    const [productId, variantId] = key.split("|");
    try {
      onCart(await cartApi.update({ productId, variantId, quantity }));
    } catch (error) {
      toast.fromError(error);
      onFail(); // the stepper returns to the previous value
    }
  };
  bindQty(root, (key, quantity) => {
    if (!timers.has(key)) timers.set(key, debounce((value) => send(key, value), 300)); // rapid clicks
    timers.get(key)(quantity);
  });
  const run = async (button, call, message) => {
    button.disabled = true;
    try {
      onCart(await call());
      if (message) toast.success(message);
    } catch (error) {
      button.disabled = false;
      toast.fromError(error);
    }
  };
  delegate(root, "click", "[data-remove]", (event, button) => {
    const [productId, variantId] = button.dataset.remove.split("|");
    run(button, () => cartApi.remove({ productId, variantId }));
  });
  delegate(root, "click", "[data-undo]", (event, button) => run(button, () => cartApi.undo(), "Undone"));
}
