// Modals, the confirm dialog, and the focus handling shared with drawers and panels.
import { $, $$, el, html, icon, render } from "../core/dom.js";

const FOCUSABLE = 'a[href], button:not([disabled]), input:not([disabled]), select:not([disabled]), textarea:not([disabled]), [tabindex]:not([tabindex="-1"])';
const layers = []; // open layers, newest last

document.addEventListener("keydown", (event) => {
  const layer = layers[layers.length - 1];
  if (!layer) return;
  if (event.key === "Escape") {
    event.preventDefault();
    layer.onEscape();
  } else if (event.key === "Tab") {
    const items = $$(FOCUSABLE, layer.element).filter((n) => n.offsetParent !== null);
    if (!items.length) return;
    const first = items[0], last = items[items.length - 1];
    const inside = layer.element.contains(document.activeElement);
    if (event.shiftKey && (document.activeElement === first || !inside)) { event.preventDefault(); last.focus(); }
    else if (!event.shiftKey && (document.activeElement === last || !inside)) { event.preventDefault(); first.focus(); }
  }
});

/** Traps focus inside element, closes on Esc. Returns a function that undoes it. */
export function openLayer(element, onEscape) {
  const layer = { element, onEscape, previous: document.activeElement };
  layers.push(layer);
  document.body.classList.add("no-scroll");
  (element.querySelector("[data-autofocus]") || element.querySelector(FOCUSABLE))?.focus({ preventScroll: true });
  return () => {
    const index = layers.indexOf(layer);
    if (index < 0) return;
    layers.splice(index, 1);
    if (!layers.length) document.body.classList.remove("no-scroll");
    if (layer.previous?.isConnected) layer.previous.focus({ preventScroll: true });
  };
}

function modalRoot() {
  let root = $("#modal-root");
  if (!root) {
    root = el("div", { id: "modal-root" });
    document.body.append(root);
  }
  return root;
}

/** openModal({ title, content, onClose }) -> { element, close } */
export function openModal({ title, content, onClose }) {
  const wrap = el("div", { class: "modal-wrap" });
  render(wrap, html`<div class="modal" role="dialog" aria-modal="true" aria-label="${title}">
    <div class="modal-head"><h3>${title}</h3><button type="button" class="btn-icon" data-close aria-label="Close">${icon("x")}</button></div>
    <div class="modal-body">${content}</div></div>`);
  modalRoot().append(wrap);
  let release = () => {};
  let closed = false;
  const close = (result) => {
    if (closed) return;
    closed = true;
    release();
    wrap.remove();
    onClose?.(result);
  };
  wrap.addEventListener("click", (event) => {
    if (event.target === wrap || event.target.closest("[data-close]")) close();
  });
  release = openLayer(wrap, () => close());
  return { element: wrap, close };
}

/** Resolves true (confirm), false (cancel) or "extra" (optional third button). */
export function confirmDialog({ title, message, confirmLabel = "Confirm", danger = false, extraLabel = "" }) {
  return new Promise((resolve) => {
    const modal = openModal({
      title,
      content: html`<p>${message}</p><div class="modal-actions">
        <button type="button" class="btn btn-ghost" data-answer="no" data-autofocus>Cancel</button>
        ${extraLabel ? html`<button type="button" class="btn btn-outline" data-answer="extra">${extraLabel}</button>` : ""}
        <button type="button" class="btn ${danger ? "btn-danger" : "btn-primary"}" data-answer="yes">${confirmLabel}</button></div>`,
      onClose: (result) => resolve(result || false)
    });
    modal.element.querySelector("[data-autofocus]").focus();
    modal.element.addEventListener("click", (event) => {
      const answer = event.target.closest("[data-answer]")?.dataset.answer;
      if (answer) modal.close(answer === "yes" ? true : answer === "extra" ? "extra" : false);
    });
  });
}
