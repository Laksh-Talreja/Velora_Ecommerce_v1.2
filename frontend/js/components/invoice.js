// Print-friendly invoice. window.print() + print.css; "Save as PDF" gives the download.
import { $, el, html, render } from "../core/dom.js";
import { formatPKR, formatDateTime, PAYMENT_LABELS, paymentStatusLabel } from "../core/format.js";
import { contentApi } from "../api/content.js";
import { toast } from "./toast.js";

export async function printInvoice(order) {
  let config;
  try { config = await contentApi.config(); } catch (error) { toast.fromError(error); return; }
  let box = $("#invoice");
  if (!box) { box = el("div", { id: "invoice" }); document.body.append(box); }
  const a = order.address, c = config.contact || {};
  const row = (label, value) => html`<tr><td colspan="4" class="num">${label}</td><td class="num">${value}</td></tr>`;
  render(box, html`<h1>${config.storeName}</h1><p>${c.address}<br>${c.phone} · ${c.email}</p><hr>
    <h2>Invoice ${order.id}</h2><p>${formatDateTime(order.createdAt)}</p>
    <p><strong>${order.customer.name}</strong><br>${order.customer.phone} · ${order.customer.email}<br>${a.line}, ${a.city} ${a.postalCode}</p>
    <table class="table"><thead><tr><th>Item</th><th>Variant</th><th class="num">Unit price</th><th class="num">Qty</th><th class="num">Total</th></tr></thead>
    <tbody>${order.items.map((i) => html`<tr><td>${i.name}</td><td>${i.variantLabel}</td><td class="num">${formatPKR(i.unitPrice)}</td><td class="num">${i.quantity}</td><td class="num">${formatPKR(i.lineTotal)}</td></tr>`)}
    ${row("Subtotal", formatPKR(order.subtotal))}${order.discountAmount ? row(`Discount (${order.discountCode})`, "−" + formatPKR(order.discountAmount)) : ""}
    ${row("Shipping", order.shipping ? formatPKR(order.shipping) : "Free")}${row("Total", html`<strong>${formatPKR(order.total)}</strong>`)}</tbody></table>
    <p><strong>Payment:</strong> ${PAYMENT_LABELS[order.paymentMethod]} — ${paymentStatusLabel(order.paymentStatus)}</p>`);
  document.body.classList.add("print-invoice");
  window.addEventListener("afterprint", () => document.body.classList.remove("print-invoice"), { once: true });
  window.print();
}
