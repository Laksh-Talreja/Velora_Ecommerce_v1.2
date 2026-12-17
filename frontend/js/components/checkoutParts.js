// Step indicator, order summary and saved delivery details for checkout.
import { html, icon, asset, page } from "../core/dom.js";
import { formatPKR } from "../core/format.js";
import { summaryRows, variantText } from "./cartParts.js";

export const CHECKOUT_KEY = "velora_checkout";
export const CHECKOUT_ERROR_KEY = "velora_checkout_error";

export function readSaved(key = CHECKOUT_KEY) {
  try { return JSON.parse(sessionStorage.getItem(key)); } catch { return null; }
}
export function save(value, key = CHECKOUT_KEY) {
  try { sessionStorage.setItem(key, JSON.stringify(value)); } catch { /* ignore */ }
}
export function forget(key = CHECKOUT_KEY) {
  try { sessionStorage.removeItem(key); } catch { /* ignore */ }
}

export function steps(current) {
  return html`<ol class="steps" aria-label="Checkout progress">${["Delivery", "Payment", "Confirmation"].map((label, i) => {
    const n = i + 1, done = n < current;
    return html`<li class="${done ? "is-done" : n === current ? "is-current" : ""}" ${n === current ? 'aria-current=step' : ""}>
      <span class="step-dot">${done ? icon("check", 16) : n}</span><span class="step-label">${label}</span></li>`;
  })}</ol>`;
}

export function itemList(items) {
  return items.map((i) => html`<div class="mini-item"><img class="thumb" src="${asset(i.image)}" alt="${i.name}">
    <div><strong>${i.name}</strong><div class="muted">${variantText(i.variantLabel)} × ${i.quantity}</div></div><span class="price">${formatPKR(i.lineTotal)}</span></div>`);
}

export function orderSummaryCard(cart, method = "") {
  return html`<h3>Order Summary</h3>${itemList(cart.items)}<hr>${summaryRows(cart)}
    ${method ? html`<div class="summary-row small"><span>Payment</span><span data-method>${method}</span></div>` : ""}
    <p class="center"><a class="link" href="${page("cart.html")}">Edit cart</a></p>`;
}
