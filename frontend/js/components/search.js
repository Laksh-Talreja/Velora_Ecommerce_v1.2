// Search bar with live suggestions (Section 4.2).
import { html, icon, render, raw, asset, page, escapeHtml, debounce } from "../core/dom.js";
import { formatPKR } from "../core/format.js";
import { readQuery } from "../core/router.js";
import { productsApi } from "../api/products.js";

let counter = 0;

function boldMatch(name, term) {
  const at = name.toLowerCase().indexOf(term.toLowerCase());
  if (at < 0) return name;
  return raw(`${escapeHtml(name.slice(0, at))}<strong>${escapeHtml(name.slice(at, at + term.length))}</strong>${escapeHtml(name.slice(at + term.length))}`);
}

export function mountSearch(container) {
  const id = "search-" + ++counter;
  render(container, html`<form class="search" role="search">
    <label for="${id}" class="sr-only">Search products</label>
    <input class="input" id="${id}" name="q" type="search" placeholder="Search watches, perfumes, shoes…" autocomplete="off"
      role="combobox" aria-expanded="false" aria-controls="${id}-list" value="${readQuery().q || ""}">
    <button type="submit" class="btn-icon search-submit" aria-label="Search">${icon("search")}</button>
    <div class="search-results" id="${id}-list" role="listbox" hidden></div></form>`);
  const form = container.querySelector("form");
  const input = form.querySelector("input");
  const list = form.querySelector(".search-results");
  const button = form.querySelector(".search-submit");
  let controller = null;
  let active = -1;

  const busy = (on) => render(button, on ? raw('<span class="spinner"></span>') : icon("search"));
  const close = () => { list.hidden = true; active = -1; input.setAttribute("aria-expanded", "false"); };
  const open = () => { list.hidden = false; input.setAttribute("aria-expanded", "true"); };
  const results = () => page(`catalog.html?q=${encodeURIComponent(input.value.trim())}`);

  function show(items, term) {
    active = -1;
    render(list, items.length ? html`${items.map((p) => html`<a class="search-item" role="option" href="${page(`product.html?id=${p.id}`)}">
        <img src="${asset(p.image)}" alt=""><span>${boldMatch(p.name, term)}<br><span class="small muted">${p.categoryName}</span></span>
        <span class="price small">${formatPKR(p.salePrice || p.price)}</span></a>`)}
      <a class="search-item search-all" role="option" href="${results()}" style="display:block">See all results for ‘${term}’</a>`
      : html`<p class="search-empty">No products match ‘${term}’. Try another word.</p>`);
    open();
  }

  const lookup = debounce(async () => {
    const term = input.value.trim();
    controller?.abort(); // cancel the previous request
    if (term.length < 2) { busy(false); close(); return; }
    const mine = (controller = new AbortController());
    busy(true);
    try {
      const data = await productsApi.suggest(term, mine.signal);
      if (mine === controller && input.value.trim() === term && document.activeElement === input) show(data.items, term);
    } catch (error) {
      if (error.name !== "AbortError") close(); // closes silently
    }
    if (mine === controller) busy(false);
  }, 250);

  input.addEventListener("input", lookup);
  input.addEventListener("keydown", (event) => {
    const options = [...list.querySelectorAll('[role="option"]')];
    if (event.key === "Escape") { close(); return; }
    if (list.hidden || !options.length || !["ArrowDown", "ArrowUp"].includes(event.key)) return;
    event.preventDefault();
    active = (active + (event.key === "ArrowDown" ? 1 : -1) + options.length) % options.length;
    options.forEach((o, i) => { o.classList.toggle("is-active", i === active); o.setAttribute("aria-selected", String(i === active)); });
    options[active].scrollIntoView({ block: "nearest" });
  });
  form.addEventListener("submit", (event) => {
    event.preventDefault();
    const highlighted = !list.hidden && list.querySelector(".is-active");
    if (highlighted) location.href = highlighted.href;
    else if (input.value.trim()) location.href = results();
    else { input.classList.remove("shake"); void input.offsetWidth; input.classList.add("shake"); input.focus(); }
  });
  document.addEventListener("click", (event) => { if (!form.contains(event.target)) close(); });
  form.addEventListener("focusout", (event) => { if (event.relatedTarget && !form.contains(event.relatedTarget)) close(); });
  return input;
}
