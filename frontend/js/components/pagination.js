// Numbered pagination: ‹ 1 2 3 … ›
import { html, icon, render, $$ } from "../core/dom.js";

function pageList(current, total) {
  const wanted = [...new Set([1, current - 1, current, current + 1, total])].filter((n) => n >= 1 && n <= total).sort((a, b) => a - b);
  return wanted.flatMap((n, i) => (i && n - wanted[i - 1] > 1 ? ["…", n] : [n]));
}

export function renderPagination(container, { page, totalPages }, onPage) {
  if (!container) return;
  if (totalPages <= 1) { container.innerHTML = ""; return; }
  render(container, html`<nav class="pagination" aria-label="Pagination">
    <button type="button" data-page="${page - 1}" aria-label="Previous page" ${page <= 1 ? "disabled" : ""}>${icon("chevron-left", 18)}</button>
    ${pageList(page, totalPages).map((n) => n === "…" ? html`<span class="gap">…</span>` :
      html`<button type="button" data-page="${n}" ${n === page ? 'aria-current=page' : ""}>${n}</button>`)}
    <button type="button" data-page="${page + 1}" aria-label="Next page" ${page >= totalPages ? "disabled" : ""}>${icon("chevron-right", 18)}</button></nav>`);
  $$("[data-page]", container).forEach((button) => button.addEventListener("click", () => onPage(Number(button.dataset.page))));
}
