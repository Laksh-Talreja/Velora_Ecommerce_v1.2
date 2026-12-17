// Slide-over panel from the right, used for admin forms and details (Section 6.1).
import { el, html, icon, render } from "../core/dom.js";
import { openLayer, confirmDialog } from "./modal.js";
import { applyApiError, setLoading, formBanner } from "./forms.js";
import { skeletons } from "./skeleton.js";

let counter = 0;

/**
 * openSidePanel({ title, wide, saveLabel, load, content(data), onReady(form, data), onSave(form), onClose })
 * With saveLabel the panel is a form with Cancel and a gold Save button.
 * onSave may return false to keep the panel open (validation failed).
 */
export function openSidePanel({ title, wide = false, saveLabel = "", load, content, onReady, onSave, onClose }) {
  const id = "panel-form-" + ++counter;
  const wrap = el("div");
  render(wrap, html`<div class="overlay" data-close-panel></div>
    <aside class="drawer drawer-right side-panel ${wide ? "wide" : ""}" role="dialog" aria-modal="true" aria-label="${title}">
      <div class="drawer-head"><h2>${title}</h2><button type="button" class="btn-icon" data-close-panel aria-label="Close panel">${icon("x")}</button></div>
      <div class="drawer-body"><form id="${id}" novalidate></form></div>
      ${saveLabel ? html`<div class="drawer-foot"><button type="button" class="btn btn-ghost" data-close-panel>Cancel</button><button type="submit" form="${id}" class="btn btn-gold" disabled>${saveLabel}</button></div>` : ""}</aside>`);
  document.body.append(wrap);
  const form = wrap.querySelector("form");
  const save = wrap.querySelector('button[type="submit"]');
  let dirty = false, closed = false, asking = false, release = () => {};

  function close() {
    if (closed) return;
    closed = true;
    release();
    wrap.remove();
    onClose?.();
  }
  async function requestClose() {
    if (dirty) {
      if (asking) return;
      asking = true;
      const yes = await confirmDialog({ title: "Discard your changes?", message: "The changes you made in this panel will be lost.", confirmLabel: "Discard", danger: true });
      asking = false;
      if (!yes) return;
    }
    close();
  }
  wrap.addEventListener("click", (e) => { if (e.target.closest("[data-close-panel]")) requestClose(); });
  release = openLayer(wrap, requestClose);
  const markDirty = () => { dirty = true; };
  let validate = () => true;

  async function fill() {
    render(form, skeletons.fields());
    try {
      const data = load ? await load() : null;
      if (closed) return;
      render(form, content(data));
      const api = { form, close, markDirty, reload: fill, clean: () => { dirty = false; } };
      const result = onReady?.(form, data, api);
      if (result?.validate) validate = result.validate;
      if (save) {
        save.disabled = false;
        form.addEventListener("input", markDirty);
        form.addEventListener("change", markDirty);
        form.querySelector("input, select, textarea")?.focus({ preventScroll: true });
      }
    } catch (error) {
      render(form, html`<div class="banner banner-danger" role="alert">${error.message} <button type="button" class="btn btn-sm btn-outline-danger" data-retry>Try again</button></div>`);
      form.querySelector("[data-retry]").addEventListener("click", fill);
    }
  }

  let busy = false;
  form.addEventListener("submit", async (event) => {
    event.preventDefault();
    if (busy || !save || !validate()) return;
    busy = true;
    formBanner(form, "");
    setLoading(save, true);
    try {
      if ((await onSave(form)) !== false) { dirty = false; close(); }
    } catch (error) {
      applyApiError(form, error);
    }
    busy = false;
    setLoading(save, false);
  });

  fill();
  return { close, reload: fill };
}
