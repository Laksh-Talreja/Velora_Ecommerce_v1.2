// Product grids and recommendation rows.
import { html, render } from "../core/dom.js";
import { productCard } from "./productCard.js";
import { showSkeleton, skeletons } from "./skeleton.js";
import { recommendationsApi } from "../api/recommendations.js";

export function renderGrid(container, products) {
  render(container, products.map((p) => productCard(p)));
}

/**
 * Fills a <section> with a recommendation row. The section hides itself when empty.
 * loadRow(section, { title, subtitle, query, showReason, showRank, titleIcon, extra, onData })
 */
export async function loadRow(section, options) {
  const { title, subtitle = "", query, showReason = false, showRank = false, titleIcon = "", extra = "", onData } = options;
  if (!section) return;
  const head = (heading, sub) => html`<div class="section-head"><div><h2>${titleIcon} ${heading}</h2>${sub ? html`<p class="muted">${sub}</p>` : ""}</div>${extra}</div>`;
  const frame = (heading, sub) => render(section, html`<div class="container">${head(heading, sub)}<div class="product-grid" data-row></div></div>`);
  section.hidden = false;
  frame(title, subtitle);
  const grid = section.querySelector("[data-row]");
  const stop = showSkeleton(grid, skeletons.cards(4));
  try {
    const data = await recommendationsApi.get(query);
    stop();
    if (!data.items.length) { section.hidden = true; return; }
    const text = onData?.(data) || { title, subtitle };
    frame(text.title, text.subtitle);
    render(section.querySelector("[data-row]"), data.items.map((item, i) =>
      productCard(item.product, { reason: showReason ? item.reason : "", rank: showRank ? i + 1 : 0 })));
  } catch {
    stop();
    render(grid, html`<p class="inline-error" role="alert">Couldn't load this section — <button type="button" class="link" data-retry>Try again</button></p>`);
    grid.querySelector("[data-retry]").addEventListener("click", () => loadRow(section, options));
  }
}
