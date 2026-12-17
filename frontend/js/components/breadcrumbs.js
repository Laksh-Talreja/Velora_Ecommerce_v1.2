// Home / Watches / Product name. The last item is not a link.
import { html, page } from "../core/dom.js";

export function renderBreadcrumbs(items) {
  const all = [{ label: "Home", href: page("index.html") }, ...items];
  return html`<nav aria-label="Breadcrumb"><ol class="breadcrumbs">${all.map((item, i) =>
    html`<li>${i < all.length - 1 && item.href ? html`<a href="${item.href}">${item.label}</a>` : html`<span aria-current="page">${item.label}</span>`}</li>`)}</ol></nav>`;
}
