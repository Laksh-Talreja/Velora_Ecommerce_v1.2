// Order detail side panel with status changes (Section 6.7).
import { html, icon, asset, delegate } from "../core/dom.js";
import { formatPKR, formatDateTime, titleCase, PAYMENT_LABELS } from "../core/format.js";
import { adminApi } from "../api/admin.js";
import { openSidePanel } from "./sidePanel.js";
import { openModal } from "./modal.js";
import { field, handleForm, setLoading } from "./forms.js";
import { statusBadge, paymentBadge } from "./badges.js";
import { printInvoice } from "./invoice.js";
import { toast } from "./toast.js";

const CANCEL_REASONS = ["Customer request", "Out of stock", "Could not reach customer", "Duplicate order", "Other"];
const RETURN_REASONS = ["Wrong size", "Damaged item", "Not as described", "Changed mind", "Other"];

/** Cancel or return: both need a reason. */
function reasonModal({ title, message, reasons, confirm, onSubmit }) {
  const modal = openModal({
    title,
    content: html`<p>${message}</p><form novalidate>${field({ name: "reason", label: "Reason", type: "select", required: true, options: [["", "Choose…"], ...reasons.map((r) => [r, r])] })}
      ${field({ name: "note", label: "Note", type: "textarea" })}
      <div class="modal-actions"><button type="button" class="btn btn-ghost" data-close>Keep order</button><button type="submit" class="btn btn-danger">${confirm}</button></div></form>`
  });
  handleForm(modal.element.querySelector("form"), { reason: (x) => (x ? "" : "Choose a reason.") }, async (values) => {
    await onSubmit(values.reason, values.note.trim());
    modal.close();
  });
}

/** An order line points at an option that was renamed/removed by a product edit: let the owner pick the current option. */
function relinkModal(error, ctx) {
  const d = error.details || {};
  const modal = openModal({
    title: "Choose the option for this order line",
    content: html`<p>${error.message}</p><form novalidate>
      ${field({ name: "variantId", label: `${d.name} — originally "${d.variantLabel}"`, type: "select", required: true, options: [["", "Choose…"], ...(d.options || []).map((o) => [o.id, `${o.label} (${o.stock} in stock)`])] })}
      <div class="modal-actions"><button type="button" class="btn btn-ghost" data-close>Close</button><button type="submit" class="btn btn-primary">Use this option and confirm</button></div></form>`
  });
  handleForm(modal.element.querySelector("form"), { variantId: (x) => (x ? "" : "Choose an option.") }, async (values) => {
    await adminApi.orders.relink(ctx.orderId, { index: d.index, variantId: values.variantId });
    modal.close();
    try { const result = await adminApi.orders.setStatus(ctx.orderId, { status: "confirmed", note: "" }); toast.success(result.message); } catch (e) { statusError(e, ctx); }
    ctx.onDone?.();
  });
}

export function statusError(error, ctx) {
  if (error.code === "VARIANT_NOT_FOUND" && ctx?.orderId && error.details?.options) return relinkModal(error, ctx);
  if (error.code === "INVALID_STATUS_TRANSITION") toast.error("This status change isn't allowed.");
  else if (error.code === "PAYMENT_NOT_VERIFIED") toast.error(error.message || "This online order has not been paid yet.");
  else toast.fromError(error); // INSUFFICIENT_STOCK already carries a clear message
}

function view(o) {
  const a = o.address;
  const allowed = o.allowedStatuses.filter((s) => s !== "cancelled" && s !== "returned");
  const section = (title, body) => html`<section class="panel-section"><h3>${title}</h3>${body}</section>`;
  const total = (label, value) => html`<div class="summary-row"><span>${label}</span><span class="price">${value}</span></div>`;
  return html`<div class="row-between panel-section"><div><strong>${o.id}</strong><div class="muted small">${formatDateTime(o.createdAt)}</div></div>${statusBadge(o.status)}</div>
    ${section("Customer", html`<p>${o.customer.name}<br>${o.customer.phone}<br>${o.customer.email}</p>`)}
    ${section("Delivery", html`<p>${a.line}<br>${a.city} ${a.postalCode}${a.note ? html`<br><span class="muted">Note: ${a.note}</span>` : ""}</p>`)}
    ${section("Items", html`<div class="table-wrap"><table class="table"><thead><tr><th>Item</th><th>Price</th><th>Qty</th><th class="num">Total</th></tr></thead><tbody>${o.items.map((i) =>
      html`<tr><td><div class="cell-product" style="min-width:140px"><img class="thumb hide-mobile" src="${asset(i.image)}" alt=""><div><strong>${i.name}</strong><div class="muted">${i.variantLabel}</div></div></div></td><td class="nowrap">${formatPKR(i.unitPrice)}</td><td>${i.quantity}</td><td class="num">${formatPKR(i.lineTotal)}</td></tr>`)}</tbody></table></div>`)}
    <div class="totals panel-section">${total("Subtotal", formatPKR(o.subtotal))}${o.discountAmount ? total(`Discount (${o.discountCode})`, "−" + formatPKR(o.discountAmount)) : ""}
      ${total("Shipping", o.shipping ? formatPKR(o.shipping) : "Free")}<div class="summary-row summary-total"><span>Total</span><span>${formatPKR(o.total)}</span></div></div>
    ${section("Payment", html`<p data-testid="admin-payment"><strong>${PAYMENT_LABELS[o.paymentMethod] || titleCase(o.paymentMethod)}</strong>${o.paymentProvider && o.paymentProvider !== o.paymentMethod ? ` (${titleCase(o.paymentProvider)})` : ""} ${paymentBadge(o.paymentStatus)}
        ${o.paymentReference ? html`<br><span class="small muted">Reference: ${o.paymentReference}</span>` : ""}</p>
      ${o.paymentStatus === "awaiting_payment" || o.paymentStatus === "failed" ? html`<button type="button" class="btn btn-outline btn-sm" data-verify-payment>Verify payment</button>
        <p class="small muted">Asks the payment provider for the real result. An order is only marked paid when the provider confirms it.</p>` : ""}`)}
    ${section("Status history", html`<ol class="timeline">${o.statusHistory.map((h) => html`<li><strong>${titleCase(h.status)}</strong><div class="small muted">${formatDateTime(h.at)}</div>${h.note ? html`<div class="small">${h.note}</div>` : ""}</li>`)}</ol>`)}
    ${section("Actions", html`<p class="small muted">Normal flow: New → Confirmed → Processing → Shipped → Delivered. Cancelling is allowed until an order is shipped. Stock is deducted when an order is confirmed.</p>
      ${allowed.length ? html`<div class="field"><label for="next-status">New status</label><select class="select" id="next-status">${allowed.map((s) => html`<option value="${s}">${titleCase(s)}</option>`)}</select></div>
        <div class="field"><label for="status-note">Note (optional)</label><input class="input" id="status-note"></div>
        <button type="button" class="btn btn-primary" data-update-status>Update Status</button>` : ""}
      <div class="row" style="margin-top:16px">${o.allowedStatuses.includes("cancelled") ? html`<button type="button" class="btn btn-outline-danger" data-cancel-order>Cancel Order</button>` : ""}
        ${o.allowedStatuses.includes("returned") ? html`<button type="button" class="btn btn-outline" data-return>Mark as Returned</button>` : ""}
        <button type="button" class="btn btn-outline" data-invoice>${icon("printer", 18)} Print Invoice</button></div>`)}`;
}

export function openOrder(orderId, { onChange, onClose } = {}) {
  let order;
  openSidePanel({
    title: `Order ${orderId}`, wide: true, onClose,
    load: async () => (await adminApi.orders.get(orderId)).order,
    content: (data) => { order = data; return view(data); },
    onReady(form, data, panel) {
      if (form.dataset.bound) return; // reload() keeps the same form element
      form.dataset.bound = "1";
      const done = (result) => { toast.success(result.message); onChange?.(); panel.reload(); };
      delegate(form, "click", "[data-update-status]", async (e, button) => {
        setLoading(button, true);
        try {
          done(await adminApi.orders.setStatus(order.id, { status: form.querySelector("#next-status").value, note: form.querySelector("#status-note").value.trim() }));
        } catch (error) { setLoading(button, false); statusError(error, { orderId: order.id, onDone: () => { onChange?.(); panel.reload(); } }); }
      });
      delegate(form, "click", "[data-verify-payment]", async (e, button) => {
        setLoading(button, true);
        try { done(await adminApi.orders.verifyPayment(order.id)); } catch (error) { setLoading(button, false); statusError(error); }
      });
      delegate(form, "click", "[data-cancel-order]", () => reasonModal({
        title: "Cancel order?", message: `Order ${order.id} will be cancelled.`, reasons: CANCEL_REASONS, confirm: "Cancel Order",
        onSubmit: async (reason, note) => done(await adminApi.orders.cancel(order.id, { reason, note }))
      }));
      delegate(form, "click", "[data-return]", () => reasonModal({
        title: "Mark as returned?", message: `Order ${order.id} will be marked as returned.`, reasons: RETURN_REASONS, confirm: "Mark as Returned",
        onSubmit: async (reason, note) => done(await adminApi.orders.setStatus(order.id, { status: "returned", note: [reason, note].filter(Boolean).join(" — ") }))
      }));
      delegate(form, "click", "[data-invoice]", () => printInvoice(order));
    }
  });
}
