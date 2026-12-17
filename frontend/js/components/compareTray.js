// Bar at the bottom of the screen while products are selected for comparison.
import { $, el, html, icon, render, asset, page } from "../core/dom.js";
import { compareApi } from "../api/compare.js";
import { toast } from "./toast.js";

export function initCompareTray({ hidden = false } = {}) {
  let root = $("#compare-tray");
  if (!root) { root = el("div", { id: "compare-tray" }); document.body.append(root); }
  root.hidden = true;
  if (hidden) return; // the compare page itself needs no tray

  function draw(data) {
    const count = data.items.length;
    root.hidden = count === 0;
    document.body.classList.toggle("has-tray", count > 0);
    if (!count) return;
    render(root, html`<aside class="compare-tray" aria-label="Compare products"><div class="container">
      <div class="tray-slots">${[0, 1, 2].map((i) => {
        const p = data.items[i];
        return p ? html`<div class="tray-slot"><img src="${asset(p.images[0])}" alt="${p.name}"><button type="button" data-tray-remove="${p.id}" aria-label="Remove ${p.name} from compare">${icon("x", 14)}</button></div>`
          : html`<div class="tray-slot tray-empty">Add product</div>`;
      })}</div>
      <strong>Compare (${count}/3)</strong>
      <div class="row"><button type="button" class="btn btn-ghost desktop-only" data-tray-clear>Clear</button>
        ${count >= 2 ? html`<a class="btn btn-gold" href="${page("compare.html")}">Compare Now</a>` : html`<button type="button" class="btn btn-gold" disabled>Compare Now</button>`}</div>
    </div></aside>`);
    document.body.style.setProperty("--tray-height", root.firstElementChild.offsetHeight + "px");
  }

  root.addEventListener("click", async (event) => {
    const remove = event.target.closest("[data-tray-remove]");
    try {
      if (remove) await compareApi.remove(remove.dataset.trayRemove);
      else if (event.target.closest("[data-tray-clear]")) await compareApi.clear();
    } catch (error) { toast.fromError(error); }
  });

  // Responses from compare routes carry the products; the summary only carries IDs.
  window.addEventListener("compare:updated", (event) => {
    if (!Array.isArray(event.detail)) draw(event.detail);
    else if (event.detail.length) compareApi.get().catch(() => {});
    else draw({ items: [] });
  });
}
