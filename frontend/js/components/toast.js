// Small messages in the top-right corner. Max 3, each stays 4 seconds.
import { $, el, html, icon, render, raw } from "../core/dom.js";

const ICONS = { success: "circle-check", error: "circle-alert", info: "info" };

function stack() {
  let node = $("#toast-stack");
  if (!node) {
    node = el("div", { id: "toast-stack" });
    document.body.append(node);
  }
  node.classList.add("toast-stack");
  return node;
}

function show(type, message, link) {
  const box = el("div", { class: `toast toast-${type}`, role: "status" });
  render(box, html`${icon(ICONS[type])}<span>${message} ${link ? raw(html`<a class="link" href="${link.href}">${link.label}</a>`) : ""}</span>
    <button type="button" class="btn-icon" aria-label="Close message">${icon("x", 16)}</button>`);
  box.querySelector("button").addEventListener("click", () => box.remove());
  const list = stack();
  list.append(box);
  while (list.children.length > 3) list.firstElementChild.remove();
  setTimeout(() => box.remove(), 4000);
}

export const toast = {
  success: (message, link) => show("success", message, link),
  error: (message) => show("error", message),
  info: (message) => show("info", message),
  /** Shows an API error. Login redirects need no message here. */
  fromError(error) {
    if (error?.name === "AbortError" || error?.code === "LOGIN_REQUIRED") return;
    show(error?.code === "NOTHING_TO_UNDO" ? "info" : "error", error?.message || "Something went wrong. Please try again.");
  }
};

/** A message saved by the previous page (for example "Please log in to continue."). */
export function showFlash(key = "velora_flash", type = "info") {
  try {
    const message = sessionStorage.getItem(key);
    if (message) {
      sessionStorage.removeItem(key);
      show(type, message);
    }
  } catch { /* sessionStorage blocked */ }
}

export function setFlash(message, key = "velora_flash") {
  try { sessionStorage.setItem(key, message); } catch { /* ignore */ }
}
