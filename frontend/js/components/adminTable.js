// Admin data table: skeleton rows, empty and error states, sorting, selection,
// row actions (three-dot menu on mobile) and pagination.
import { el, html, raw, icon, render, delegate, $$ } from "../core/dom.js";
import { skeletons } from "./skeleton.js";
import { emptyState } from "./emptyState.js";
import { renderPagination } from "./pagination.js";

let openMenu = null;
const closeMenu = () => { openMenu?.remove(); openMenu = null; };
document.addEventListener("click", (e) => { if (!e.target.closest(".row-menu-list, [data-row-menu]")) closeMenu(); });
document.addEventListener("keydown", (e) => { if (e.key === "Escape") closeMenu(); });
window.addEventListener("scroll", closeMenu, { passive: true });

/**
 * createTable(container, {
 *   columns: [{ label, render(row), className, sort: "price" }],
 *   load: ({ page, sort }) => Promise<{ items, page, totalPages }>,
 *   actions: (row) => [{ name, label, icon, danger }], onAction(name, row),
 *   empty: () => emptyState options, onRowClick(row), selectable, onSelect(ids), onData(data), rowId
 * })
 */
export function createTable(container, options) {
  const { columns, load, actions, onAction, onRowClick, selectable = false, onSelect, onData, empty, rowId = (r) => r.id } = options;
  let page = 1, sort = options.sort || "", rows = [], sequence = 0;
  const selected = new Set();
  const columnCount = columns.length + (selectable ? 1 : 0) + (actions ? 1 : 0);

  render(container, html`<div class="table-wrap"><table class="table"><thead><tr></tr></thead><tbody></tbody></table></div><div data-pages></div>`);
  const head = container.querySelector("thead tr"), body = container.querySelector("tbody"), pages = container.querySelector("[data-pages]");

  function drawHead() {
    render(head, html`${selectable ? html`<th><label class="check"><input type="checkbox" data-select-all aria-label="Select all rows"></label></th>` : ""}
      ${columns.map((c) => {
        if (!c.sort) return html`<th class="${c.className || ""}">${c.label}</th>`;
        const direction = sort === `${c.sort}_asc` ? "asc" : sort === `${c.sort}_desc` || (c.sort === "newest" && sort === "newest") ? "desc" : "";
        return html`<th class="${c.className || ""}" aria-sort="${direction === "asc" ? "ascending" : direction ? "descending" : "none"}"><button type="button" data-sort="${c.sort}">${c.label} ${icon(direction === "asc" ? "arrow-up" : direction ? "arrow-down" : "arrow-up-down", 14)}</button></th>`;
      })}${actions ? html`<th><span class="sr-only">Actions</span></th>` : ""}`);
  }

  function actionCell(row, index) {
    return html`<td><div class="row-actions">${actions(row).map((a) => html`<button type="button" class="btn-icon ${a.danger ? "danger" : ""}" data-act="${a.name}" data-index="${index}" title="${a.label}" aria-label="${a.label}">${icon(a.icon, 18)}</button>`)}</div>
      <div class="row-menu"><button type="button" class="btn-icon" data-row-menu="${index}" aria-label="Row actions">${icon("ellipsis-vertical", 18)}</button></div></td>`;
  }

  function reportSelection() {
    const all = head.querySelector("[data-select-all]");
    if (all) all.checked = rows.length > 0 && rows.every((r) => selected.has(rowId(r)));
    onSelect?.([...selected]);
  }

  function drawRows() {
    if (!rows.length) {
      render(body, html`<tr><td colspan="${columnCount}">${emptyState(empty())}</td></tr>`);
    } else {
      render(body, rows.map((row, i) => html`<tr class="${onRowClick ? "is-clickable" : ""}" data-row="${i}" ${onRowClick ? raw('tabindex="0"') : ""}>
        ${selectable ? html`<td><label class="check"><input type="checkbox" data-select="${rowId(row)}" ${selected.has(rowId(row)) ? "checked" : ""} aria-label="Select row"></label></td>` : ""}
        ${columns.map((c) => html`<td class="${c.className || ""}">${c.render(row)}</td>`)}${actions ? actionCell(row, i) : ""}</tr>`));
    }
    reportSelection();
  }

  async function reload({ reset = false } = {}) {
    if (reset) { page = 1; selected.clear(); }
    const mine = ++sequence;
    closeMenu();
    const timer = setTimeout(() => render(body, skeletons.tableRows(columnCount)), 150);
    try {
      const data = await load({ page, sort });
      clearTimeout(timer);
      if (mine !== sequence) return;
      rows = data.items;
      page = data.page || 1;
      drawRows();
      renderPagination(pages, { page, totalPages: data.totalPages || 1 }, (n) => { page = n; selected.clear(); reload(); });
      onData?.(data);
    } catch (error) {
      clearTimeout(timer);
      if (mine !== sequence || error.code === "UNAUTHORIZED") return;
      rows = [];
      pages.innerHTML = "";
      render(body, html`<tr><td colspan="${columnCount}"><div class="table-banner" role="alert">${icon("triangle-alert", 18)} ${error.message} <button type="button" class="btn btn-sm btn-outline-danger" data-retry>Try again</button></div></td></tr>`);
    }
  }

  delegate(container, "click", "[data-retry]", () => reload());
  delegate(container, "click", "[data-sort]", (e, button) => {
    const key = button.dataset.sort;
    if (key === "newest") sort = "newest";
    else sort = sort === `${key}_asc` ? `${key}_desc` : `${key}_asc`;
    page = 1;
    drawHead();
    reload();
  });
  delegate(container, "click", "[data-act]", (e, button) => onAction(button.dataset.act, rows[button.dataset.index]));
  delegate(container, "click", "[data-row-menu]", (e, button) => {
    closeMenu();
    const row = rows[button.dataset.rowMenu];
    const list = actions(row);
    openMenu = el("div", { class: "row-menu-list" });
    render(openMenu, list.map((a) => html`<button type="button" class="${a.danger ? "danger" : ""}" data-menu="${a.name}">${icon(a.icon, 18)} ${a.label}</button>`));
    document.body.append(openMenu);
    const box = button.getBoundingClientRect();
    openMenu.style.top = Math.min(box.bottom + 4, window.innerHeight - openMenu.offsetHeight - 8) + "px";
    openMenu.style.left = Math.max(8, box.right - openMenu.offsetWidth) + "px";
    openMenu.addEventListener("click", (event) => {
      const choice = event.target.closest("[data-menu]");
      if (choice) { closeMenu(); onAction(choice.dataset.menu, row); }
    });
  });
  if (onRowClick) {
    const activate = (e) => {
      if (e.target.closest("a, button, input, label")) return;
      const tr = e.target.closest("[data-row]");
      if (tr) onRowClick(rows[tr.dataset.row]);
    };
    body.addEventListener("click", activate);
    body.addEventListener("keydown", (e) => { if (e.key === "Enter") activate(e); });
  }
  delegate(container, "change", "[data-select]", (e, box) => { box.checked ? selected.add(box.dataset.select) : selected.delete(box.dataset.select); reportSelection(); });
  delegate(container, "change", "[data-select-all]", (e, box) => {
    $$("[data-select]", body).forEach((n) => { n.checked = box.checked; box.checked ? selected.add(n.dataset.select) : selected.delete(n.dataset.select); });
    reportSelection();
  });

  drawHead();
  reload();
  return { reload, selected: () => [...selected] };
}
