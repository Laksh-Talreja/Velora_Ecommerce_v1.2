// Shared layout and success handling for the login and register pages.
import { html, render, page } from "../core/dom.js";
import { readQuery, safeNext } from "../core/router.js";
import { getToken, setToken } from "../core/session.js";
import { state } from "../core/state.js";
import { contentApi } from "../api/content.js";
import { setFlash } from "./toast.js";

export const nextPage = () => safeNext(readQuery().next);

/** A logged-in visitor does not need these pages. */
export function redirectIfLoggedIn() {
  if (!getToken()) return false;
  location.replace(page("index.html"));
  return true;
}

export function authCard(root, { title, fields, submit, switchText, switchLabel, switchPage }) {
  const next = readQuery().next ? `?next=${encodeURIComponent(nextPage())}` : "";
  render(root, html`<a class="logo" href="${page("index.html")}"><img src="${page("assets/logo/velora-logo.svg")}" alt="Velora" width="176" height="36"></a>
    <h1 class="center">${title}</h1><form id="auth-form" novalidate>${fields}<div data-above-button></div>
      <button type="submit" class="btn btn-gold btn-block btn-lg">${submit}</button></form>
    <p class="center" style="margin-top:24px">${switchText} <a class="link" href="${page(switchPage + next)}">${switchLabel}</a></p>
    <p class="center"><a class="link muted" href="${page("index.html")}">Continue as guest</a></p>`);
  return root.querySelector("form");
}

export async function finishLogin(data, message) {
  setToken(data.token);
  if (data.cart) state.setCart(data.cart);
  try { state.setSummary(await contentApi.summary()); } catch { /* the next page loads it again */ }
  setFlash(message, "velora_flash_ok");
  location.href = page(nextPage());
}
