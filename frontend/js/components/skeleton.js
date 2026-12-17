// Loading skeletons and the shared "load, then show data or an error" helper.
import { html, render, raw } from "../core/dom.js";
import { renderError } from "./emptyState.js";

const repeat = (count, markup) => raw(markup.repeat(count));

export const skeletons = {
  cards: (count = 4) => repeat(count, '<div aria-hidden="true"><div class="skeleton sk-image"></div><div class="skeleton sk-line"></div><div class="skeleton sk-line short"></div><div class="skeleton sk-line short"></div></div>'),
  rows: (count = 3) => repeat(count, '<div class="skeleton sk-row" aria-hidden="true"></div>'),
  block: () => raw('<div class="skeleton sk-block" aria-hidden="true"></div>'),
  product: () => raw('<div class="two-col cols-55"><div class="skeleton sk-image"></div><div><div class="skeleton sk-line short"></div><div class="skeleton sk-row"></div><div class="skeleton sk-line"></div><div class="skeleton sk-block"></div></div></div>'),
  tableRows: (columns, count = 6) => repeat(count, `<tr aria-hidden="true">${'<td><div class="skeleton"></div></td>'.repeat(columns)}</tr>`),
  fields: () => repeat(5, '<div class="skeleton sk-line short" aria-hidden="true"></div><div class="skeleton sk-row"></div>')
};

/** Shows the skeleton only if loading takes longer than 150ms. Returns a stop function. */
export function showSkeleton(container, markup) {
  const timer = setTimeout(() => render(container, markup ?? html`${skeletons.block()}`), 150);
  return () => clearTimeout(timer);
}

/**
 * loadInto(box, { skeleton, load, show, errorTitle })
 * "Try again" calls the same load again without reloading the page.
 */
export async function loadInto(container, options) {
  const { skeleton, load, show, errorTitle } = options;
  if (!container) return;
  const stop = showSkeleton(container, skeleton);
  try {
    const data = await load();
    stop();
    show(data);
  } catch (error) {
    stop();
    if (error.code === "LOGIN_REQUIRED") return;
    renderError(container, error, () => { container.innerHTML = ""; loadInto(container, options); }, errorTitle);
  }
}
