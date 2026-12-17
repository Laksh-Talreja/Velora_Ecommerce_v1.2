// Review moderation (Section 6.10).
import { $, html, render, debounce, delegate } from "../../core/dom.js";
import { formatDate } from "../../core/format.js";
import { CONFIG } from "../../config.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin, adminPage } from "../../components/adminSidebar.js";
import { createTable } from "../../components/adminTable.js";
import { starsHtml } from "../../components/stars.js";
import { confirmDialog } from "../../components/modal.js";
import { toast } from "../../components/toast.js";

const filters = { q: "", status: "", rating: "" };
let table;

async function act(name, r) {
  try {
    if (name === "visibility") {
      await adminApi.reviews.setVisibility(r.id, !r.visible);
      toast.success(r.visible ? "Review hidden" : "Review shown");
    } else {
      if (!(await confirmDialog({ title: "Delete review?", message: `Delete the review by ${r.name}?`, confirmLabel: "Delete", danger: true }))) return;
      await adminApi.reviews.delete(r.id);
      toast.success("Review deleted");
    }
    table.reload();
  } catch (error) { toast.fromError(error); }
}

async function init() {
  await initAdmin({ title: "Reviews", active: "reviews" });
  render($("#page"), html`<div class="toolbar"><input class="input search-box" type="search" data-filter="q" placeholder="Search by product" aria-label="Search by product">
    <select class="select" data-filter="status" aria-label="Status"><option value="">All</option><option value="visible">Visible</option><option value="hidden">Hidden</option></select>
    <select class="select" data-filter="rating" aria-label="Rating"><option value="">All ratings</option>${[5, 4, 3, 2, 1].map((n) => html`<option value="${n}">${n} stars</option>`)}</select></div><div id="table"></div>`);
  table = createTable($("#table"), {
    columns: [
      { label: "Product", render: (r) => html`<strong>${r.productName}</strong>` },
      { label: "Reviewer", className: "hide-mobile", render: (r) => r.name },
      { label: "Rating", className: "nowrap", render: (r) => starsHtml(r.rating, 14) },
      { label: "Comment", render: (r) => html`<button type="button" class="clamp-2" data-expand aria-expanded="false" title="Click to expand">${r.comment}</button>` },
      { label: "Date", className: "hide-mobile nowrap", render: (r) => formatDate(r.createdAt) },
      { label: "Verified", className: "hide-mobile", render: (r) => (r.verified ? html`<span class="badge badge-success">Verified</span>` : "—") },
      { label: "Status", render: (r) => html`<span class="badge ${r.visible ? "badge-success" : "badge-out"}">${r.visible ? "Visible" : "Hidden"}</span>` }
    ],
    load: ({ page }) => adminApi.reviews.list({ ...filters, page, pageSize: CONFIG.ADMIN_PAGE_SIZE }),
    actions: (r) => [{ name: "visibility", label: r.visible ? "Hide" : "Show", icon: r.visible ? "eye-off" : "eye" }, { name: "delete", label: "Delete", icon: "trash-2", danger: true }],
    onAction: act,
    empty: () => (Object.values(filters).some(Boolean) ? { icon: "search", title: "No reviews match", level: 3, action: { label: "Clear filters", name: "clear" } }
      : { icon: "message-square", title: "No reviews yet.", level: 3, action: { label: "View products", href: adminPage("products.html") } })
  });
  const search = debounce(() => table.reload({ reset: true }), 300);
  document.querySelectorAll("[data-filter]").forEach((input) => input.addEventListener(input.type === "search" ? "input" : "change", () => {
    filters[input.dataset.filter] = input.value.trim();
    input.type === "search" ? search() : table.reload({ reset: true });
  }));
  delegate($("#table"), "click", "[data-expand]", (e, b) => b.setAttribute("aria-expanded", String(b.classList.toggle("is-open"))));
  delegate($("#table"), "click", '[data-action="clear"]', () => {
    document.querySelectorAll("[data-filter]").forEach((n) => { n.value = ""; filters[n.dataset.filter] = ""; });
    table.reload({ reset: true });
  });
}

init();
