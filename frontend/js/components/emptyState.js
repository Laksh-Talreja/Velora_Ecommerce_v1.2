// Empty and error states used by every data area.
import { html, icon, render, raw } from "../core/dom.js";

/** emptyState({ icon, title, text, action: { label, href } or { label, name }, level }) */
export function emptyState({ icon: iconName = "package", title, text = "", action = null, level = 2 }) {
  let button = "";
  if (action?.href) button = html`<a class="btn ${action.variant || "btn-primary"}" href="${action.href}">${action.label}</a>`;
  else if (action) button = html`<button type="button" class="btn ${action.variant || "btn-primary"}" data-action="${action.name}">${action.label}</button>`;
  const heading = level === 1 ? "h1" : level === 3 ? "h3" : "h2";
  return html`<div class="empty-state"><span class="empty-icon">${icon(iconName, 28)}</span>
    ${raw(`<${heading}>`)}${title}${raw(`</${heading}>`)}${text ? html`<p>${text}</p>` : ""}${button}</div>`;
}

/** Error state with a Try again button. */
export function renderError(container, error, retry, title) {
  render(container, html`<div class="empty-state" role="alert"><span class="empty-icon">${icon("triangle-alert", 28)}</span>
    <h3>${title || "Something went wrong"}</h3><p>${error.message}</p>
    <button type="button" class="btn btn-primary" data-retry>${icon("refresh-cw", 18)} Try again</button></div>`);
  container.querySelector("[data-retry]").addEventListener("click", retry);
}
