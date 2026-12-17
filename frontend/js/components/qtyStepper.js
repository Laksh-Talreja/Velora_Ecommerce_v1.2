// Quantity stepper: - input +. Never goes below 1 or above the max passed in (the available stock or the owner's limit).
import { html, icon, delegate } from "../core/dom.js";

export function qtyStepper({ value = 1, max = 99, key = "", label = "Quantity" }) {
  const limit = Math.max(1, max);
  return html`<div class="qty" data-key="${key}" data-max="${limit}">
    <button type="button" data-step="-1" aria-label="Decrease quantity" ${value <= 1 ? "disabled" : ""}>${icon("minus", 16)}</button>
    <input type="number" inputmode="numeric" value="${value}" min="1" max="${limit}" aria-label="${label}">
    <button type="button" data-step="1" aria-label="Increase quantity" ${value >= limit ? "disabled" : ""}>${icon("plus", 16)}</button></div>`;
}

export function setQty(box, value, max = Number(box.dataset.max)) {
  const limit = Math.max(1, max);
  const next = Math.max(1, Math.min(limit, Math.round(value) || 1));
  box.dataset.max = limit;
  const input = box.querySelector("input");
  input.value = next;
  input.max = limit;
  box.querySelector('[data-step="-1"]').disabled = next <= 1;
  box.querySelector('[data-step="1"]').disabled = next >= limit;
  return next;
}

/** Calls onChange(key, quantity, box) for every stepper inside root. */
export function bindQty(root, onChange) {
  delegate(root, "click", ".qty [data-step]", (event, button) => {
    const box = button.closest(".qty");
    const value = setQty(box, Number(box.querySelector("input").value) + Number(button.dataset.step));
    onChange?.(box.dataset.key, value, box);
  });
  delegate(root, "change", ".qty input", (event, input) => {
    const box = input.closest(".qty");
    onChange?.(box.dataset.key, setQty(box, Number(input.value)), box);
  });
}
