// My Orders (Section 5.15).
import { $, html, render, page, delegate } from "../core/dom.js";
import { readQuery, updateQuery } from "../core/router.js";
import { formatPKR, formatDate, plural } from "../core/format.js";
import { initHeader } from "../components/header.js";
import { ordersApi } from "../api/orders.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { emptyState } from "../components/emptyState.js";
import { statusBadge, paymentBadge } from "../components/badges.js";
import { renderPagination } from "../components/pagination.js";
import { openModal } from "../components/modal.js";
import { setLoading } from "../components/forms.js";
import { toast } from "../components/toast.js";

const root = $("#orders");
const link = (o) => html`<a class="link" href="${page(`confirmation.html?order=${encodeURIComponent(o.id)}`)}"><strong>${o.id}</strong></a>`;
const cancelButton = (o) => (o.canCancel ? html`<button type="button" class="btn btn-outline btn-sm" data-cancel="${o.id}">Cancel Order</button>` : "");

function draw(data) {
  if (!data.items.length) {
    render(root, emptyState({ icon: "clipboard-list", title: "You have no orders yet", action: { label: "Start shopping", href: page("catalog.html"), variant: "btn-gold" } }));
    $("#pagination").innerHTML = "";
    return;
  }
  render(root, html`<div class="orders-table table-wrap"><table class="table"><thead><tr><th>Order ID</th><th>Date</th><th>Items</th><th class="num">Total</th><th>Status</th><th>Payment</th><th><span class="sr-only">Action</span></th></tr></thead>
      <tbody>${data.items.map((o) => html`<tr><td>${link(o)}</td><td>${formatDate(o.createdAt)}</td><td>${o.itemCount}</td><td class="num">${formatPKR(o.total)}</td><td>${statusBadge(o.status)}</td><td>${paymentBadge(o.paymentStatus)}</td><td>${cancelButton(o)}</td></tr>`)}</tbody></table></div>
    <div class="orders-cards">${data.items.map((o) => html`<article class="card"><div class="row-between">${link(o)}<span>${statusBadge(o.status)} ${paymentBadge(o.paymentStatus)}</span></div>
      <div class="row-between small muted"><span>${formatDate(o.createdAt)} · ${plural(o.itemCount, "item")}</span><strong class="price">${formatPKR(o.total)}</strong></div>${cancelButton(o)}</article>`)}</div>`);
  renderPagination($("#pagination"), data, (number) => { updateQuery({ page: number > 1 ? number : "" }); load(); window.scrollTo({ top: 0 }); });
}

function load() {
  root.innerHTML = "";
  loadInto(root, { skeleton: skeletons.rows(5), load: () => ordersApi.mine({ page: readQuery().page || 1, pageSize: 10 }), errorTitle: "Couldn't load your orders", show: draw });
}

function cancel(id) {
  const modal = openModal({
    title: "Cancel this order?",
    content: html`<p>Order ${id} will be cancelled.</p><div class="field"><label for="reason">Reason (optional)</label><textarea class="textarea" id="reason" maxlength="200"></textarea></div>
      <div class="modal-actions"><button type="button" class="btn btn-ghost" data-close data-autofocus>Keep order</button><button type="button" class="btn btn-danger" data-yes>Yes, cancel</button></div>`
  });
  const yes = modal.element.querySelector("[data-yes]");
  yes.addEventListener("click", async () => {
    setLoading(yes, true);
    try {
      await ordersApi.cancelMine(id, modal.element.querySelector("#reason").value.trim());
      toast.success("Order cancelled");
    } catch (error) {
      if (error.code === "INVALID_STATUS_TRANSITION") toast.error("This order can no longer be cancelled.");
      else toast.fromError(error);
    }
    modal.close();
    load();
  });
}

async function init() {
  await initHeader({ requireLogin: true });
  delegate(root, "click", "[data-cancel]", (event, button) => cancel(button.dataset.cancel));
  window.addEventListener("popstate", load);
  load();
}

init();
