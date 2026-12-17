// Today / This Week / This Month / Custom.
import { html, render, delegate, $$ } from "../core/dom.js";
import { dateOrder } from "../core/validators.js";
import { toast } from "./toast.js";

const OPTIONS = [["today", "Today"], ["week", "This Week"], ["month", "This Month"], ["custom", "Custom"]];

/** Calls onChange({ range, from, to }). Returns the starting value. */
export function createDateRange(container, onChange) {
  let value = { range: "week" };
  render(container, html`<div class="date-range"><div class="segmented" role="group" aria-label="Date range">${OPTIONS.map(([key, label]) =>
    html`<button type="button" data-range="${key}" aria-pressed="${key === value.range}">${label}</button>`)}</div>
    <div class="date-range" data-custom hidden><input class="input" type="date" data-from aria-label="From date"><input class="input" type="date" data-to aria-label="To date">
    <button type="button" class="btn btn-primary btn-sm" data-apply>Apply</button></div></div>`);
  const custom = container.querySelector("[data-custom]");
  delegate(container, "click", "[data-range]", (e, button) => {
    const range = button.dataset.range;
    $$("[data-range]", container).forEach((b) => b.setAttribute("aria-pressed", String(b === button)));
    custom.hidden = range !== "custom";
    if (range !== "custom") { value = { range }; onChange(value); }
  });
  delegate(container, "click", "[data-apply]", () => {
    const from = container.querySelector("[data-from]").value, to = container.querySelector("[data-to]").value;
    if (!from || !to) { toast.error("Choose both dates."); return; }
    if (!dateOrder(from, to)) { toast.error("End date can't be before the start date."); return; }
    value = { range: "custom", from, to };
    onChange(value);
  });
  return value;
}
