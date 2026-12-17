// Orders: list, FIFO queue and detail panel (Section 6.7).
import { $, html, icon, render, debounce, delegate } from "../../core/dom.js";
import { readQuery, updateQuery } from "../../core/router.js";
import { formatPKR, formatDate, titleCase, timeAgo, PAYMENT_LABELS } from "../../core/format.js";
import { CONFIG } from "../../config.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin, refreshBadges } from "../../components/adminSidebar.js";
import { createTable } from "../../components/adminTable.js";
import { tabsHtml, bindTabs } from "../../components/tabs.js";
import { statusBadge, paymentBadge } from "../../components/badges.js";
import { openOrder, statusError } from "../../components/orderDetail.js";
import { printInvoice } from "../../components/invoice.js";
import { loadInto, skeletons } from "../../components/skeleton.js";
import { emptyState } from "../../components/emptyState.js";
import { setLoading } from "../../components/forms.js";
import { toast } from "../../components/toast.js";

const box = $("#page");
const STATUSES = ["new", "confirmed", "processing", "shipped", "delivered", "cancelled", "returned"];
const filters = { q: "", status: "", from: "", to: "" };
let tab = "all", table = null;

async function queueChip() {
  try { $("#queue-chip").textContent = `Queue: ${(await adminApi.orders.queue()).count} waiting`; } catch { $("#queue-chip").textContent = "Queue: —"; }
}

function refresh() {
  queueChip();
  refreshBadges();
  if (tab === "queue") queueView($("#view").firstElementChild);
  else table?.reload();
}

const view = (id) => {
  updateQuery({ open: id }, { replace: true });
  openOrder(id, { onChange: refresh, onClose: () => updateQuery({ open: "" }, { replace: true }) });
};

async function confirmOrder(id, button) {
  if (button) setLoading(button, true);
  try {
    const result = await adminApi.orders.setStatus(id, { status: "confirmed", note: "" });
    toast.success(result.message);
  } catch (error) { statusError(error, { orderId: id, onDone: refresh }); }
  if (button) setLoading(button, false);
  refresh();
}

function allView(root) {
  render(root, html`<div class="toolbar">
      <input class="input search-box" type="search" data-filter="q" placeholder="Search order ID, customer or phone" aria-label="Search orders" value="${filters.q}">
      <select class="select" data-filter="status" aria-label="Status"><option value="">All statuses</option>${STATUSES.map((s) => html`<option value="${s}" ${filters.status === s ? "selected" : ""}>${titleCase(s)}</option>`)}</select>
      <label>From<input class="input" type="date" data-filter="from" value="${filters.from}"></label><label>To<input class="input" type="date" data-filter="to" value="${filters.to}"></label>
      <button type="button" class="btn btn-ghost" data-clear>Clear</button></div><div data-table></div>`);
  table = createTable(root.querySelector("[data-table]"), {
    columns: [
      { label: "Order ID", className: "nowrap", render: (o) => html`<strong>${o.id}</strong>` },
      { label: "Date", className: "hide-mobile nowrap", render: (o) => formatDate(o.createdAt) },
      { label: "Customer", render: (o) => o.customerName },
      { label: "Items", className: "hide-mobile", render: (o) => o.itemCount },
      { label: "Total", className: "nowrap", render: (o) => formatPKR(o.total) },
      { label: "Payment", className: "hide-mobile", render: (o) => html`${PAYMENT_LABELS[o.paymentMethod] || titleCase(o.paymentMethod)}<div>${paymentBadge(o.paymentStatus)}</div>` },
      { label: "Status", render: (o) => statusBadge(o.status) }
    ],
    load: ({ page }) => adminApi.orders.list({ ...filters, page, pageSize: CONFIG.ADMIN_PAGE_SIZE }),
    actions: (o) => [{ name: "view", label: "View", icon: "eye" }, ...(o.status === "new" ? [{ name: "confirm", label: "Confirm", icon: "check" }] : []), { name: "print", label: "Print", icon: "printer" }],
    async onAction(name, o) {
      if (name === "view") view(o.id);
      else if (name === "confirm") confirmOrder(o.id);
      else try { printInvoice((await adminApi.orders.get(o.id)).order); } catch (error) { toast.fromError(error); }
    },
    empty: () => Object.values(filters).some(Boolean)
      ? { icon: "search", title: "No orders match", action: { label: "Clear filters", name: "clear-filters" }, level: 3 }
      : { icon: "clipboard-list", title: "No orders yet.", text: "Orders placed in the store will appear here.", level: 3, action: { label: "View Store", href: "../index.html" } }
  });
  const search = debounce(() => table.reload({ reset: true }), 300);
  root.querySelectorAll("[data-filter]").forEach((input) => input.addEventListener(input.type === "search" ? "input" : "change", () => {
    filters[input.dataset.filter] = input.value.trim();
    input.type === "search" ? search() : table.reload({ reset: true });
  }));
  delegate(root, "click", "[data-clear], [data-action='clear-filters']", () => { Object.keys(filters).forEach((k) => { filters[k] = ""; }); show("all"); });
}

function queueView(root) {
  loadInto(root, {
    skeleton: skeletons.rows(3),
    load: () => adminApi.orders.queue(),
    errorTitle: "Couldn't load the queue",
    show({ items }) {
      if (!items.length) { render(root, emptyState({ icon: "circle-check", title: "No orders are waiting", level: 3, action: { label: "All orders", name: "show-all" } })); return; }
      render(root, html`<p class="muted">Orders are processed first-come, first-served.</p><ol class="queue-list">${items.map((o, i) => html`<li class="card queue-item">
        <span class="queue-pos">#${i + 1}</span><div class="queue-info"><strong>${o.id}</strong><div class="small muted">${o.customerName} · waiting ${timeAgo(o.createdAt)}</div></div>
        <strong class="price">${formatPKR(o.total)}</strong>
        <button type="button" class="btn btn-outline btn-sm" data-view="${o.id}">View</button>
        <button type="button" class="btn btn-primary btn-sm" data-confirm="${o.id}" ${i ? "disabled" : ""}>Confirm</button></li>`)}</ol>`);
    }
  });
}

function show(next) {
  tab = next;
  const root = document.createElement("div");
  $("#view").replaceChildren(root);
  if (tab === "queue") {
    delegate(root, "click", "[data-view]", (e, b) => view(b.dataset.view));
    delegate(root, "click", "[data-confirm]", (e, b) => confirmOrder(b.dataset.confirm, b));
    delegate(root, "click", "[data-action='show-all']", () => box.querySelector('[data-tab="all"]').click());
    queueView(root);
  } else allView(root);
}

async function processNext(button) {
  setLoading(button, true);
  try {
    toast.success((await adminApi.orders.processNext()).message);
  } catch (error) {
    if (error.code === "QUEUE_EMPTY") toast.info("No orders are waiting.");
    else toast.fromError(error);
  }
  setLoading(button, false);
  refresh();
}

async function init() {
  await initAdmin({ title: "Orders", active: "orders" });
  const query = readQuery();
  filters.status = query.status || "";
  tab = query.tab === "queue" ? "queue" : "all";
  render(box, html`<div class="admin-actions"><button type="button" class="btn btn-gold" data-process>${icon("check-check", 18)} Process Next Order</button><span class="chip chip-static" id="queue-chip" role="status">Queue: …</span></div>
    <div data-tabs>${tabsHtml([["all", "All Orders"], ["queue", "Order Queue"]], tab)}</div><div id="view"></div>`);
  delegate(box, "click", "[data-process]", (e, b) => processNext(b));
  bindTabs(box.querySelector("[data-tabs]"), (key) => { updateQuery({ tab: key === "queue" ? key : "" }, { replace: true }); show(key); });
  show(tab);
  queueChip();
  if (query.open) view(query.open);
}

init();
