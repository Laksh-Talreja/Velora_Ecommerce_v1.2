// URL query-string helpers and login redirects.
import { ROOT } from "./dom.js";

export function readQuery() {
  return Object.fromEntries(new URLSearchParams(location.search));
}

export function buildQuery(params) {
  const search = new URLSearchParams();
  for (const [key, value] of Object.entries(params || {})) {
    if (value !== undefined && value !== null && value !== "") search.set(key, value);
  }
  const text = search.toString();
  return text ? "?" + text : "";
}

/** Merges a patch into the current query. Empty values remove the key. */
export function updateQuery(patch, { replace = false } = {}) {
  const next = { ...readQuery(), ...patch };
  history[replace ? "replaceState" : "pushState"](null, "", location.pathname + buildQuery(next));
  return readQuery();
}

/** Current page relative to the store root, for ?next= */
export function currentPage() {
  const path = location.pathname.startsWith(ROOT) ? location.pathname.slice(ROOT.length) : "";
  return (path || "index.html") + location.search;
}

/** Only same-site relative pages are accepted. */
export function safeNext(next) {
  return /^[a-z0-9-]+(\.html)?(\?[^\\]*)?$/i.test(next || "") ? next : "index.html";
}

let redirecting = false;
export function goToLogin(next = currentPage()) {
  if (redirecting) return;
  redirecting = true;
  try { sessionStorage.setItem("velora_flash", "Please log in to continue."); } catch { /* ignore */ }
  location.href = `${ROOT}login.html?next=${encodeURIComponent(next)}`;
}
