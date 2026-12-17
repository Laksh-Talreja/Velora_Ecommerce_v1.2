// Builds everything shared by customer pages: header, footer, drawer, tray and badges.
import { $, el, html, icon, render, page, delegate } from "../core/dom.js";
import { readQuery, goToLogin } from "../core/router.js";
import { getToken, clearToken } from "../core/session.js";
import { state } from "../core/state.js";
import { contentApi } from "../api/content.js";
import { authApi } from "../api/auth.js";
import { toast, showFlash, setFlash } from "./toast.js";
import { openLayer } from "./modal.js";
import { mountSearch } from "./search.js";
import { renderFooter } from "./footer.js";
import { cartDrawer } from "./cartDrawer.js";
import { initCompareTray } from "./compareTray.js";
import { initProductActions } from "./productActions.js";
import { initBackToTop, initScrollReveal } from "./scrollEffects.js";

const FALLBACK_CONFIG = { storeName: "Velora", announcement: { text: "", enabled: false }, freeShippingThreshold: 0, contact: {}, paymentMethods: [] };
const PROTECTED = ["wishlist", "checkout", "payment", "confirmation", "orders"];

const iconLink = (href, name, label, key, extra = "") => html`<a class="btn-icon ${extra}" href="${page(href)}" aria-label="${label}" title="${label}">${icon(name, 24)}${key ? html`<span class="count-badge" data-count="${key}" hidden></span>` : ""}</a>`;

function shell() {
  return html`<a class="skip-link" href="#main">Skip to content</a>
    <div class="announcement" hidden></div>
    <header class="site-header">
      <div class="container header-main">
        <div class="mobile-only"><button type="button" class="btn-icon" data-menu aria-label="Open menu">${icon("menu", 24)}</button></div>
        <a class="logo" href="${page("index.html")}"><img src="${page("assets/logo/velora-logo.svg")}" alt="Velora home" width="137" height="28"></a>
        <div class="header-search" data-search></div>
        <div class="header-actions">
          <button type="button" class="btn-icon mobile-only" data-search-toggle aria-label="Search" aria-expanded="false">${icon("search", 24)}</button>
          ${iconLink("wishlist.html", "heart", "Wishlist", "wishlist", "desktop-only")}
          ${iconLink("compare.html", "columns-3", "Compare", "compare", "desktop-only")}
          <div class="account"><button type="button" class="btn-icon" data-account aria-label="Account" aria-haspopup="true" aria-expanded="false">${icon("user", 24)}</button>
            <div class="account-menu" hidden></div></div>
          <button type="button" class="btn-icon" data-bag aria-label="Open bag" title="Bag">${icon("shopping-bag", 24)}<span class="count-badge" data-count="cart" hidden></span></button>
        </div>
      </div>
      <nav class="category-nav" aria-label="Categories"><div class="container"></div></nav>
    </header>`;
}

function categoryLinks(categories) {
  const query = readQuery();
  const onCatalog = location.pathname.endsWith("catalog.html");
  const current = (on) => (onCatalog && on ? 'aria-current=page' : "");
  return html`${categories.map((c) => html`<a href="${page(`catalog.html?category=${c.id}`)}" ${current(query.category === c.id)}>${c.name}</a>`)}
    <a href="${page("catalog.html?isNew=1")}" ${current(query.isNew === "1" && !query.category)}>New</a>
    <a class="gold-text" href="${page("catalog.html?sale=1")}" ${current(query.sale === "1" && !query.category)}>Sale</a>`;
}

function bindBadge(key, stateKey) {
  let previous = null;
  state.subscribe(stateKey, (value) => {
    const count = Array.isArray(value) ? value.length : value;
    document.querySelectorAll(`[data-count="${key}"]`).forEach((badge) => {
      badge.hidden = !count;
      badge.textContent = count;
      if (previous !== null && previous !== count) { badge.classList.remove("pop"); void badge.offsetWidth; badge.classList.add("pop"); }
    });
    previous = count;
  });
}

function accountMenu(customer) {
  const menu = $(".account-menu");
  const first = customer?.name.split(" ")[0];
  render(menu, customer
    ? html`<p><strong>${first}</strong></p><a href="${page("orders.html")}">My Orders</a><button type="button" data-logout>Logout</button>`
    : html`<a href="${page("login.html")}">Login</a><a href="${page("register.html")}">Register</a>`);
  $("[data-account]").setAttribute("aria-label", customer ? `Account: ${first}` : "Account");
}

async function logout() {
  try { await authApi.logout(); } catch { /* the token is removed either way */ }
  clearToken();
  setFlash("You have been logged out");
  const here = location.pathname.split("/").pop().replace(".html", "");
  if (PROTECTED.includes(here)) location.href = page("index.html");
  else location.reload();
}

function openMenu(categories) {
  const wrap = el("div");
  render(wrap, html`<div class="overlay" data-close-menu></div><aside class="drawer drawer-left" role="dialog" aria-modal="true" aria-label="Menu">
    <div class="drawer-head"><img src="${page("assets/logo/velora-logo.svg")}" alt="Velora" width="120" height="24"><button type="button" class="btn-icon" data-close-menu aria-label="Close menu">${icon("x")}</button></div>
    <nav class="drawer-body mobile-nav">${categoryLinks(categories)}
      <a href="${page("wishlist.html")}">Wishlist</a><a href="${page("compare.html")}">Compare</a><a href="${page("about.html")}">About</a>
      <a href="${page("faq.html")}">FAQ</a><a href="${page("contact.html")}">Contact</a></nav></aside>`);
  document.body.append(wrap);
  let release = () => {};
  const close = () => { release(); wrap.remove(); };
  wrap.addEventListener("click", (event) => { if (event.target.closest("[data-close-menu]")) close(); });
  release = openLayer(wrap, close);
}

function announcement(config) {
  const bar = $(".announcement");
  let dismissed = false;
  try { dismissed = sessionStorage.getItem("velora_announcement_closed") === "1"; } catch { /* ignore */ }
  const { text, enabled } = config.announcement || {};
  if (!text || enabled === false || dismissed) return;
  bar.hidden = false;
  render(bar, html`<span>${text}</span><button type="button" class="btn-icon" aria-label="Close announcement">${icon("x", 16)}</button>`);
  bar.querySelector("button").addEventListener("click", () => {
    bar.hidden = true;
    try { sessionStorage.setItem("velora_announcement_closed", "1"); } catch { /* ignore */ }
  });
}

function stickyHeader() {
  const header = $(".site-header");
  const update = () => {
    // Two thresholds stop the header flickering as its own height changes.
    if (window.scrollY > 120) header.classList.add("is-scrolled");
    else if (window.scrollY < 80) header.classList.remove("is-scrolled");
  };
  window.addEventListener("scroll", update, { passive: true });
  update();
}

/** Call first on every customer page. Resolves with { config, categories }. */
export async function initHeader({ requireLogin = false, hideTray = false } = {}) {
  if (requireLogin && !getToken()) {
    goToLogin();
    return new Promise(() => {}); // the browser is leaving this page
  }
  const root = $("#app-header");
  render(root, shell());
  mountSearch($("[data-search]", root));
  stickyHeader();
  initProductActions();
  initCompareTray({ hidden: hideTray });
  initBackToTop();
  initScrollReveal();
  accountMenu(null);
  bindBadge("cart", "cartCount");
  bindBadge("wishlist", "wishlistIds");
  bindBadge("compare", "compareIds");

  let categories = [];
  $("[data-bag]").addEventListener("click", () => cartDrawer.open());
  $("[data-menu]").addEventListener("click", () => openMenu(categories));
  $("[data-search-toggle]").addEventListener("click", (event) => {
    const open = $(".header-search").classList.toggle("is-open");
    event.currentTarget.setAttribute("aria-expanded", String(open));
    if (open) $(".header-search input").focus();
  });
  const account = $("[data-account]"), menu = $(".account-menu");
  const toggleMenu = (open) => { menu.hidden = !open; account.setAttribute("aria-expanded", String(open)); };
  account.addEventListener("click", () => toggleMenu(menu.hidden));
  document.addEventListener("click", (event) => { if (!event.target.closest(".account")) toggleMenu(false); });
  document.addEventListener("keydown", (event) => { if (event.key === "Escape") toggleMenu(false); });
  delegate(menu, "click", "[data-logout]", logout);
  showFlash();
  showFlash("velora_flash_ok", "success");

  const [config, list, summary] = await Promise.allSettled([contentApi.config(), contentApi.categories(), contentApi.summary()]);
  const failed = [config, list, summary].find((r) => r.status === "rejected");
  if (failed) toast.fromError(failed.reason);
  const settings = config.value || FALLBACK_CONFIG;
  categories = list.value?.items || [];
  announcement(settings);
  render($(".category-nav .container"), categoryLinks(categories));
  renderFooter(settings, categories);
  if (summary.value) {
    state.setSummary(summary.value);
    accountMenu(summary.value.customer);
  }
  return { config: settings, categories };
}
