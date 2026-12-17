// Five gold stars with half-fill support, and the clickable rating input.
import { html, icon, raw } from "../core/dom.js";

const row = (size) => raw(`<span class="stars-row">${String(icon("star", size)).repeat(5)}</span>`);

export function starsHtml(average, size = 16) {
  const percent = Math.max(0, Math.min(100, (Number(average) / 5) * 100));
  return html`<span class="stars" role="img" aria-label="${average} out of 5 stars">${row(size)}<span class="stars-fill" style="width:${percent}%">${row(size)}</span></span>`;
}

export function starInput() {
  return html`<div class="star-input" role="radiogroup" aria-label="Rating">${[1, 2, 3, 4, 5].map((n) =>
    html`<button type="button" role="radio" aria-checked="false" aria-label="${n} star${n > 1 ? "s" : ""}" data-star="${n}">${icon("star", 28)}</button>`)}
    <input type="hidden" name="rating" value=""></div>`;
}

export function bindStarInput(root) {
  const box = root.querySelector(".star-input");
  box.addEventListener("click", (event) => {
    const button = event.target.closest("[data-star]");
    if (!button) return;
    const value = Number(button.dataset.star);
    box.querySelector("input").value = value;
    box.querySelectorAll("[data-star]").forEach((star) => {
      star.classList.toggle("is-on", Number(star.dataset.star) <= value);
      star.setAttribute("aria-checked", String(Number(star.dataset.star) === value));
    });
    box.querySelector("input").dispatchEvent(new Event("input", { bubbles: true }));
  });
}
