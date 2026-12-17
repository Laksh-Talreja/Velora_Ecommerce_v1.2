// Gold-tinted icon, label, large value. Cards with an href are clickable.
import { html, icon, raw } from "../core/dom.js";

export function statCard({ icon: glyph, label, value, sub = "", href = "", info = "" }) {
  const inner = html`<span class="stat-icon">${icon(glyph, 20)}</span><span class="stat-label">${label}</span><span class="stat-value">${value}</span>
    ${sub ? html`<span class="stat-sub">${sub}</span>` : ""}${info}`;
  return href ? html`<a class="stat-card" href="${href}">${inner}</a>` : html`<div class="stat-card">${inner}</div>`;
}

export const statSkeleton = (count) => raw('<div class="skeleton sk-block" style="height:130px" aria-hidden="true"></div>'.repeat(count));
