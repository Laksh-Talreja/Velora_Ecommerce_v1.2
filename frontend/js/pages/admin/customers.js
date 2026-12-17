// Customers (read-only, Section 6.8).
import { $, html, render, debounce, page } from "../../core/dom.js";
import { formatPKR, formatDate } from "../../core/format.js";
import { CONFIG } from "../../config.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin, adminPage } from "../../components/adminSidebar.js";
import { createTable } from "../../components/adminTable.js";
import { openSidePanel } from "../../components/sidePanel.js";
import { statCard } from "../../components/statCard.js";
import { statusBadge } from "../../components/badges.js";

let q = "";

function details({ customer: c, orders }) {
  // Average order value is display-only, worked out from the two totals the backend sent.
  const average = c.orderCount ? Math.round(c.totalSpent / c.orderCount) : 0;
  return html`<section class="panel-section"><h3>${c.name}</h3><p>${c.phone}<br>${c.email}<br><span class="muted">${c.id}</span></p></section>
    <div class="stat-grid" style="grid-template-columns:repeat(auto-fit,minmax(130px,1fr))">${statCard({ icon: "clipboard-list", label: "Orders", value: c.orderCount })}
      ${statCard({ icon: "banknote", label: "Total spent", value: formatPKR(c.totalSpent) })}${statCard({ icon: "trending-up", label: "Average order", value: formatPKR(average) })}</div>
    <h3>Order history</h3>${orders.length ? html`<div class="table-wrap"><table class="table"><thead><tr><th>Order ID</th><th>Date</th><th>Total</th><th>Status</th></tr></thead><tbody>${orders.map((o) =>
      html`<tr><td class="nowrap"><a class="link" href="${adminPage(`orders.html?open=${o.id}`)}">${o.id}</a></td><td class="nowrap">${formatDate(o.createdAt)}</td><td class="nowrap">${formatPKR(o.total)}</td><td>${statusBadge(o.status)}</td></tr>`)}</tbody></table></div>`
      : html`<p class="muted">No orders yet.</p>`}`;
}

const open = (id) => openSidePanel({ title: "Customer", load: () => adminApi.customers.get(id), content: details });

async function init() {
  await initAdmin({ title: "Customers", active: "customers" });
  render($("#page"), html`<p class="banner">Customers register themselves on the store (there is no Add Customer button). This page is read-only and never shows passwords.</p>
    <div class="toolbar"><input class="input search-box" type="search" id="q" placeholder="Search name, email or phone" aria-label="Search customers"></div><div id="table"></div>`);
  const table = createTable($("#table"), {
    columns: [
      { label: "Customer ID", className: "hide-mobile", render: (c) => c.id },
      { label: "Name", render: (c) => html`<strong>${c.name}</strong>` },
      { label: "Phone", render: (c) => c.phone },
      { label: "Email", className: "hide-mobile", render: (c) => c.email },
      { label: "Orders", render: (c) => c.orderCount },
      { label: "Total spent", className: "nowrap", render: (c) => formatPKR(c.totalSpent) },
      { label: "Last order", className: "hide-mobile nowrap", render: (c) => formatDate(c.lastOrderAt) }
    ],
    load: ({ page: number }) => adminApi.customers.list({ q, page: number, pageSize: CONFIG.ADMIN_PAGE_SIZE }),
    onRowClick: (c) => open(c.id),
    empty: () => (q ? { icon: "search", title: "No customers match", level: 3, action: { label: "Clear search", name: "clear" } }
      : { icon: "users", title: "No customers yet.", level: 3, action: { label: "View Store", href: page("index.html") } })
  });
  const search = debounce(() => table.reload({ reset: true }), 300);
  $("#q").addEventListener("input", (e) => { q = e.target.value.trim(); search(); });
  $("#table").addEventListener("click", (e) => { if (e.target.closest('[data-action="clear"]')) { q = ""; $("#q").value = ""; table.reload({ reset: true }); } });
}

init();
