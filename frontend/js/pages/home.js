// Home page (Section 5.1).
import { $, html, icon, render, asset, page, copyText, delegate } from "../core/dom.js";
import { formatPKR } from "../core/format.js";
import { initHeader } from "../components/header.js";
import { contentApi } from "../api/content.js";
import { productsApi } from "../api/products.js";
import { recommendationsApi } from "../api/recommendations.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { loadRow, renderGrid } from "../components/productGrid.js";
import { tabsHtml, bindTabs } from "../components/tabs.js";
import { toast } from "../components/toast.js";

function loadHeroAndPromo() {
  loadInto($("#hero-content"), {
    skeleton: html`<div class="skeleton sk-row" style="max-width:480px"></div>`,
    load: () => contentApi.home(),
    errorTitle: "Couldn't load this section",
    show({ hero, promo, home }) {
      applyHomeText(home);
      $("#hero").style.backgroundImage = `url("${asset(hero.image)}")`;
      render($("#hero-content"), html`<p class="caption eyebrow">${hero.eyebrow}</p><h1>${hero.title}</h1><p>${hero.subtitle}</p>
        <div class="hero-buttons"><a class="btn btn-gold btn-lg" href="${page(hero.primaryLink)}">${hero.primaryLabel}</a>
        <a class="btn btn-outline-light btn-lg" href="${page(hero.secondaryLink)}">${hero.secondaryLabel}</a></div>`);
      render($("#promo"), html`<div class="promo"><div><h2>${promo.title}</h2><p>${promo.text}</p></div>
        <div class="row">${promo.code ? html`<span class="code-box">${promo.code}<button type="button" class="btn btn-outline-light btn-sm" data-copy="${promo.code}">${icon("copy", 16)} Copy code</button></span>` : ""}
        <a class="btn btn-gold" href="${page(promo.link)}">${promo.buttonLabel}</a></div></div>`);
    }
  });
}

// Section headings the owner can reword in Store Content -> Home page text (blank = built-in wording).
function applyHomeText(home) {
  if (home?.categoriesTitle) $("#cat-title").textContent = home.categoriesTitle;
  if (home?.selectionTitle) $("#selection-title").textContent = home.selectionTitle;
  ownerTrust = [home?.trust1, home?.trust2, home?.trust3, home?.trust4];
  if (shopConfig) trustStrip(shopConfig);
}
let ownerTrust = [], shopConfig = null;

function loadCategories() {
  const box = $("#categories");
  loadInto(box, {
    skeleton: skeletons.cards(4),
    load: () => contentApi.categories(),
    errorTitle: "Couldn't load this section",
    show: ({ items }) => render(box, items.map((c) => html`<a class="tile" href="${page(c.link || `catalog.html?category=${c.id}`)}">
      <div class="tile-media"><img src="${asset(c.image)}" alt="${c.name}" loading="lazy" width="400" height="500"></div>
      <h3>${c.name}</h3><span class="explore">Explore →</span></a>`))
  });
}

function loadSelection(tab) {
  const box = $("#selection");
  const query = tab === "new" ? { isNew: 1, sort: "newest", pageSize: 4 } : { isFeatured: 1, pageSize: 4 };
  $("#view-all").href = page(`catalog.html?${tab === "new" ? "isNew=1" : "isFeatured=1"}`);
  box.innerHTML = "";
  box.dataset.tab = tab;
  loadInto(box, {
    skeleton: skeletons.cards(4),
    load: () => productsApi.list(query),
    errorTitle: "We couldn't load products",
    show({ items }) {
      if (box.dataset.tab !== tab) return; // the other tab was chosen meanwhile
      if (items.length) renderGrid(box, items);
      else render(box, html`<p class="muted">Nothing here yet.</p>`);
    }
  });
}

function loadRows() {
  loadRow($("#recommended"), {
    title: "Recommended for You", subtitle: "Based on what you've viewed", showReason: true,
    query: { type: "personalized", limit: 4 },
    onData: (data) => data.fallback ? { title: "Popular Right Now", subtitle: "Most loved by our customers" } : null
  });
  loadRow($("#trending"), { title: "Trending Now", titleIcon: icon("flame", 24, "gold-text"), query: { type: "trending", limit: 4 } });
  loadRow($("#best-sellers"), { title: "Best Sellers", showRank: true, query: { type: "popular", limit: 4 } });
  const recently = $("#recently");
  loadRow(recently, {
    title: "Recently Viewed", query: { type: "recently_viewed", limit: 4 },
    extra: html`<button type="button" class="btn btn-ghost" data-clear-recent>Clear</button>`
  });
  delegate(recently, "click", "[data-clear-recent]", async () => {
    try {
      await recommendationsApi.clearRecentlyViewed();
      recently.hidden = true;
    } catch (error) { toast.fromError(error); }
  });
}

function trustStrip(config) {
  const items = [["truck", `Free shipping over ${formatPKR(config.freeShippingThreshold)}`], ["rotate-ccw", "7-day easy returns"], ["shield-check", "Secure checkout"], ["badge-check", "Authentic products"]];
  shopConfig = config;
  render($("#trust"), items.map(([glyph, text], i) => html`<li>${icon(glyph, 28)}<span>${ownerTrust[i] || text}</span></li>`));
}

async function init() {
  const shell = initHeader();
  loadHeroAndPromo();
  loadCategories();
  render($("#selection-tabs"), tabsHtml([["featured", "Featured"], ["new", "New Arrivals"]], "featured", "Product selection"));
  bindTabs($("#selection-tabs"), loadSelection);
  loadSelection("featured");
  loadRows();
  delegate($("#promo"), "click", "[data-copy]", async (event, button) => {
    await copyText(button.dataset.copy);
    toast.success("Code copied");
  });
  trustStrip((await shell).config);
}

init();
