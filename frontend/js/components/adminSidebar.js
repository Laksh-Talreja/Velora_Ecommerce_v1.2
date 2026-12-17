// Admin layout: sidebar, top bar and the auth guard (Section 6.1).
import { $, el, html, icon, render, page, delegate } from "../core/dom.js";
import { getAdminToken, clearAdminToken, storage } from "../core/session.js";
import { adminApi } from "../api/admin.js";
import { toast, showFlash } from "./toast.js";

const NAV = [
  ["dashboard", "index.html", "Dashboard", "layout-dashboard"],
  ["products", "products.html", "Products", "package"],
  ["inventory", "inventory.html", "Inventory", "boxes"],
  ["orders", "orders.html", "Orders", "clipboard-list"],
  ["customers", "customers.html", "Customers", "users"],
  ["discounts", "discounts.html", "Discounts", "ticket-percent"],
  ["reviews", "reviews.html", "Reviews", "message-square"],
  ["messages", "messages.html", "Messages", "inbox"],
  ["content", "content.html", "Store Content", "file-text"],
  ["analytics", "analytics.html", "Analytics & Reports", "chart-column"],
  ["dsa", "dsa-insight.html", "DSA Insight", "binary"],
  ["settings", "settings.html", "Settings", "settings"],
  ["staff", "staff.html", "Staff & Permissions", "lock"]
];
const COLLAPSE_KEY = "velora_admin_collapsed";
export const adminPage = (path) => page("admin/" + path);

function sidebar(active, name) {
  return html`<aside class="admin-sidebar" aria-label="Admin menu">
    <div class="sidebar-head">
      <img class="logo-full" src="${page("assets/logo/velora-logo.svg")}" alt="Velora" width="220" height="54"><img class="logo-mark" src="${page("assets/logo/velora-mark.svg")}" alt="Velora" width="28" height="28">
      <span class="admin-label">ADMIN</span>
      <button type="button" class="btn-icon collapse-toggle" data-collapse aria-label="Collapse sidebar">${icon("panel-left-close")}</button>
    </div>
    <ul class="sidebar-nav">${NAV.map(([key, href, label, glyph]) => html`<li><a href="${adminPage(href)}" title="${label}" class="${key === "staff" ? "is-soon" : ""}" ${key === active ? 'aria-current=page' : ""}>
      ${icon(glyph)}<span class="nav-text">${label}</span>${key === "staff" ? html`<span class="soon">Soon</span>` : ""}
      ${key === "orders" || key === "messages" ? html`<span class="nav-badge" data-badge="${key}" hidden></span>` : ""}</a></li>`)}</ul>
    <div class="sidebar-foot">
      <a class="sidebar-link" href="${page("index.html")}" target="_blank" rel="noopener" title="View Store">${icon("external-link")}<span class="nav-text">View Store</span></a>
      <p class="admin-name" data-admin-name>${name}</p>
      <button type="button" class="sidebar-link" data-logout title="Logout">${icon("log-out")}<span class="nav-text">Logout</span></button>
    </div></aside>`;
}

function topbar(title) {
  const today = new Date().toLocaleDateString("en-GB", { weekday: "short", day: "numeric", month: "short", year: "numeric" });
  return html`<header class="admin-topbar">
    <button type="button" class="btn-icon menu-toggle" data-open-menu aria-label="Open menu">${icon("menu", 24)}</button>
    <h1>${title}</h1><span class="admin-date">${today}</span>
    <div class="account"><button type="button" class="btn-icon" data-admin-menu aria-label="Admin menu" aria-expanded="false">${icon("user", 22)}</button>
      <div class="account-menu" hidden><p data-admin-name></p><button type="button" data-logout>Logout</button></div></div></header>`;
}

/** Updates the "new orders" and "unread messages" numbers in the sidebar. */
export async function refreshBadges() {
  const set = (key, count) => {
    const badge = $(`[data-badge="${key}"]`);
    if (badge) { badge.hidden = !count; badge.textContent = count; }
  };
  const [queue, messages] = await Promise.allSettled([adminApi.orders.queue(), adminApi.messages.list({ pageSize: 1 })]);
  if (queue.value) set("orders", queue.value.count);
  if (messages.value) set("messages", messages.value.unread ?? messages.value.meta?.unread ?? 0);
}

async function logout() {
  try { await adminApi.logout(); } catch { /* the token is removed either way */ }
  clearAdminToken();
  location.href = adminPage("login.html");
}

function setCollapsed(collapsed) {
  document.body.classList.toggle("is-collapsed", collapsed);
  const button = $("[data-collapse]");
  button.setAttribute("aria-label", collapsed ? "Expand sidebar" : "Collapse sidebar");
  render(button, icon(collapsed ? "panel-left-open" : "panel-left-close"));
}

function bind() {
  const root = $("#app-header");
  const aside = $(".admin-sidebar");
  const saved = storage.get(COLLAPSE_KEY);
  const narrow = window.matchMedia("(max-width: 1099px)");
  setCollapsed(window.innerWidth >= 700 && (narrow.matches || saved === "1"));
  narrow.addEventListener("change", () => setCollapsed(window.innerWidth >= 700 && narrow.matches));
  window.matchMedia("(max-width: 699px)").addEventListener("change", (e) => setCollapsed(!e.matches && narrow.matches));

  let scrim = null;
  const closeMenu = () => { aside.classList.remove("is-open"); scrim?.remove(); scrim = null; };
  delegate(root, "click", "[data-open-menu]", () => {
    aside.classList.add("is-open");
    scrim = el("div", { class: "scrim" });
    scrim.addEventListener("click", closeMenu);
    root.append(scrim);
    aside.querySelector("a").focus({ preventScroll: true });
  });
  delegate(root, "click", "[data-collapse]", () => {
    const next = !document.body.classList.contains("is-collapsed");
    storage.set(COLLAPSE_KEY, next ? "1" : "0");
    setCollapsed(next);
  });
  const menu = $(".account-menu"), toggle = $("[data-admin-menu]");
  const openAccount = (open) => { menu.hidden = !open; toggle.setAttribute("aria-expanded", String(open)); };
  toggle.addEventListener("click", () => openAccount(menu.hidden));
  document.addEventListener("click", (e) => { if (!e.target.closest(".account")) openAccount(false); });
  document.addEventListener("keydown", (e) => { if (e.key === "Escape") { openAccount(false); closeMenu(); } });
  delegate(root, "click", "[data-logout]", logout);
}

/** Signs the owner out after 15 minutes without any mouse or keyboard activity. */
function signOutWhenIdle() {
  let timer;
  const restart = () => { clearTimeout(timer); timer = setTimeout(logout, 15 * 60000); };
  ["pointerdown", "pointermove", "keydown", "scroll"].forEach((name) => document.addEventListener(name, restart, { passive: true }));
  restart();
}

/**
 * Call first on every admin page. Resolves once the admin is verified.
 * check: false is used by the placeholder page, which makes no API calls.
 */
export async function initAdmin({ title, active, check = true }) {
  if (!getAdminToken()) {
    location.replace(adminPage("login.html"));
    return new Promise(() => {});
  }
  render($("#app-header"), html`${sidebar(active, "Store Owner")}${topbar(title)}`);
  bind();
  signOutWhenIdle();
  showFlash("velora_flash_ok", "success");
  if (!check) return {};
  try {
    const { admin } = await adminApi.me();
    document.querySelectorAll("[data-admin-name]").forEach((n) => { n.textContent = admin.displayName; });
    refreshBadges();
    if (admin.usingDefaultPassword) {
      const warning = el("p", { class: "banner banner-gold", role: "status", text: "You are still using the default password. " });
      warning.append(el("a", { class: "link", href: adminPage("settings.html"), text: "Change it in Settings" }));
      $("#page")?.before(warning);
    }
    return { admin };
  } catch (error) {
    if (error.code === "UNAUTHORIZED") return new Promise(() => {});
    toast.fromError(error);
    return {};
  }
}
