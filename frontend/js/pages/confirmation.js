// Order confirmation (Section 5.10). Only the customer who placed the order can see it.
import { $, html, icon, render, page, copyText, delegate } from "../core/dom.js";
import { readQuery } from "../core/router.js";
import { paymentLine, formatDateTime, PAYMENT_LABELS } from "../core/format.js";
import { initHeader } from "../components/header.js";
import { ordersApi } from "../api/orders.js";
import { showSkeleton, skeletons } from "../components/skeleton.js";
import { emptyState, renderError } from "../components/emptyState.js";
import { statusBadge, paymentBadge } from "../components/badges.js";
import { steps, itemList } from "../components/checkoutParts.js";
import { summaryRows } from "../components/cartParts.js";
import { toast } from "../components/toast.js";
import { setLoading } from "../components/forms.js";

const root = $("#confirmation");

const HINTS = {
  paid: "Payment received. Thank you!",
  failed: "The payment was not completed. You can try again below.",
  cancelled: "The payment was cancelled. You can try again below.",
  pending: "We are still waiting for the provider to confirm your payment.",
  error: "We could not confirm the payment. Check the status below."
};

/** Payment panel: everything shown here comes from the order returned by the API; ?pay= only picks the first sentence. */
function paymentPanel(order) {
  const status = order.paymentStatus;
  const name = PAYMENT_LABELS[order.paymentMethod] || "the provider";
  const hint = HINTS[readQuery().pay] || "";
  const reference = order.paymentReference ? html`<p class="small muted">Reference: <span data-testid="payment-reference">${order.paymentReference}</span></p>` : "";
  let body;
  if (status === "awaiting_payment") {
    body = html`<p>${hint || `Your order is waiting for payment through ${name}.`}</p>
      <div class="row no-print" style="justify-content:flex-start">
        <button type="button" class="btn btn-outline" data-refresh>Check payment status</button>
        ${order.canPay ? html`<button type="button" class="btn btn-gold" data-pay>Pay now</button>` : ""}
        ${order.canCancel ? html`<a class="link" href="${page("orders.html")}">Cancel this order</a>` : ""}</div>`;
  } else if (status === "failed" || status === "cancelled") {
    body = html`<p>${hint || (status === "failed" ? "The payment failed." : "The payment was cancelled.")}</p>
      ${order.canPay ? html`<div class="row no-print" style="justify-content:flex-start"><button type="button" class="btn btn-gold" data-pay>Try payment again</button><button type="button" class="btn btn-outline" data-refresh>Check payment status</button></div>` : ""}`;
  } else if (status === "paid") {
    body = html`<p>${hint || "Payment received. Thank you!"}</p>`;
  } else if (status === "paid_demo") {
    body = html`<p>Paid (demo)</p><div class="banner banner-gold">This is a demo order. No real payment was taken.</div>`;
  } else {
    body = html`<p>Pay in cash when your order arrives.</p>`;
  }
  return html`<section class="payment-panel" data-testid="payment-panel" data-payment-status="${status}"><p><strong>Payment:</strong> ${paymentLine(order)} ${paymentBadge(status)}</p>${reference}${body}<div data-payment-message role="status" class="small"></div></section>`;
}

function draw(order) {
  const totals = { subtotal: order.subtotal, shipping: order.shipping, total: order.total, discount: order.discountAmount ? { code: order.discountCode, amount: order.discountAmount } : null };
  const a = order.address;
  render(root, html`<article class="card center">
    <svg class="check-mark" viewBox="0 0 52 52" aria-hidden="true"><circle cx="26" cy="26" r="24"/><path d="M15 27l7 7 15-16"/></svg>
    ${order.paymentStatus === "awaiting_payment" || order.paymentStatus === "failed" || order.paymentStatus === "cancelled"
      ? html`<h1>Your order is waiting for payment</h1><p>Your order has been placed but is not paid yet.</p>`
      : html`<h1>Thank you, ${order.customer.name.split(" ")[0]}!</h1><p>Your order has been placed.</p>`}
    <div class="row" style="justify-content:center"><span class="order-id">${order.id}</span>
      <button type="button" class="btn-icon no-print" data-copy="${order.id}" aria-label="Copy order ID" title="Copy order ID">${icon("copy", 18)}</button></div>
    <p>${statusBadge(order.status)} <span class="small muted">${formatDateTime(order.createdAt)}</span></p>
    <div style="text-align:left">${paymentPanel(order)}
      <p><strong>Delivery address:</strong> ${order.customer.name}, ${order.customer.phone}<br>${a.line}, ${a.city} ${a.postalCode}${a.note ? html`<br><span class="muted">Note: ${a.note}</span>` : ""}</p>
      <p><strong>Estimated delivery:</strong> ${order.estimatedDelivery}</p>
      ${itemList(order.items)}<hr>${summaryRows(totals)}</div>
    <div class="row no-print" style="justify-content:center"><a class="btn btn-gold" href="${page("catalog.html")}">Continue Shopping</a>
      <button type="button" class="btn btn-outline" data-print>${icon("printer", 18)} Print / Download Summary</button></div>
  </article>`);
}

const missing = () => render(root, emptyState({ icon: "package-x", title: "Order not found", action: { label: "Go home", href: page("index.html") }, level: 1 }));

async function refresh(button) {
  const id = readQuery().order;
  setLoading(button, true);
  try {
    const data = await ordersApi.refreshPayment(id);
    draw(data.order);
    const note = root.querySelector("[data-payment-message]");
    if (note && data.message) note.textContent = data.message;
    toast.info(data.message || "Payment status updated");
  } catch (error) { toast.fromError(error); setLoading(button, false); }
}

async function payNow(button) {
  const id = readQuery().order;
  setLoading(button, true);
  try {
    const data = await ordersApi.pay(id);
    if (data.payment?.redirectUrl) {
      button.textContent = `Redirecting to ${PAYMENT_LABELS[data.order.paymentMethod] || "the payment page"}…`;
      location.href = data.payment.redirectUrl;
      return;
    }
    draw(data.order);
  } catch (error) { toast.fromError(error); setLoading(button, false); }
}

async function load() {
  const id = readQuery().order;
  if (!id) { missing(); return; }
  const stop = showSkeleton(root, skeletons.block());
  try {
    const { order } = await ordersApi.get(id);
    stop();
    render($("#steps"), steps(3));
    draw(order);
  } catch (error) {
    stop();
    if (error.code === "NOT_FOUND") missing();
    else if (error.code !== "LOGIN_REQUIRED") renderError(root, error, () => { root.innerHTML = ""; load(); });
  }
}

async function init() {
  await initHeader({ requireLogin: true, hideTray: true });
  delegate(root, "click", "[data-copy]", async (event, button) => { await copyText(button.dataset.copy); toast.success("Order ID copied"); });
  delegate(root, "click", "[data-print]", () => window.print());
  delegate(root, "click", "[data-refresh]", (event, button) => refresh(button));
  delegate(root, "click", "[data-pay]", (event, button) => payNow(button));
  load();
}

init();
