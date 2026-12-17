// Underline tabs. Arrow keys move between them.
import { html, $$ } from "../core/dom.js";

export const tabsHtml = (tabs, active, label = "Sections") => html`<div class="tabs" role="tablist" aria-label="${label}">${tabs.map(([key, text]) =>
  html`<button type="button" class="tab" role="tab" data-tab="${key}" aria-selected="${key === active}">${text}</button>`)}</div>`;

export function bindTabs(root, onChange) {
  const buttons = $$("[data-tab]", root);
  const select = (button) => {
    buttons.forEach((b) => b.setAttribute("aria-selected", String(b === button)));
    onChange(button.dataset.tab);
  };
  buttons.forEach((button, i) => {
    button.addEventListener("click", () => select(button));
    button.addEventListener("keydown", (event) => {
      if (!["ArrowLeft", "ArrowRight"].includes(event.key)) return;
      const next = buttons[(i + (event.key === "ArrowRight" ? 1 : -1) + buttons.length) % buttons.length];
      next.focus();
      select(next);
    });
  });
}

export function activateTab(root, key) {
  $$("[data-tab]", root).forEach((b) => b.setAttribute("aria-selected", String(b.dataset.tab === key)));
}
