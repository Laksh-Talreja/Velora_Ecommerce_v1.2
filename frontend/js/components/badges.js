// Product and order status badges.
import { html } from "../core/dom.js";
import { titleCase, paymentStatusLabel } from "../core/format.js";

export const statusBadge = (status) => html`<span class="badge badge-status-${status}">${titleCase(status)}</span>`;

export function productBadges(p) {
  return html`${p.isNew ? html`<span class="badge badge-new">New</span>` : ""}
    ${p.discountPercent ? html`<span class="badge badge-sale">−${p.discountPercent}% Sale</span>` : ""}
    ${p.stockStatus === "low_stock" ? html`<span class="badge badge-low">Low Stock</span>` : ""}
    ${p.stockStatus === "out_of_stock" ? html`<span class="badge badge-out">Out of Stock</span>` : ""}`;
}

export function stockBadge(status) {
  if (status === "low_stock") return html`<span class="badge badge-low">Low</span>`;
  if (status === "out_of_stock") return html`<span class="badge badge-out">Out</span>`;
  return html`<span class="badge badge-success">In stock</span>`;
}

const PAY_TONE = { paid: "success", paid_demo: "success", awaiting_payment: "low", failed: "out", cancelled: "out", pay_on_delivery: "status-new" };
export const paymentBadge = (status) => html`<span class="badge badge-${PAY_TONE[status] || "status-new"}" data-payment-status="${status}">${paymentStatusLabel(status)}</span>`;
