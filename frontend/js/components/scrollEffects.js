// Scroll reveal and the back-to-top button.
import { el, icon, render, $$ } from "../core/dom.js";

export function initScrollReveal() {
  if (!("IntersectionObserver" in window)) {
    $$("[data-reveal]").forEach((n) => n.classList.add("is-visible"));
    return;
  }
  const observer = new IntersectionObserver((entries) => entries.forEach((entry) => {
    if (entry.isIntersecting) {
      entry.target.classList.add("is-visible");
      observer.unobserve(entry.target);
    }
  }), { rootMargin: "0px 0px -40px 0px" });
  $$("[data-reveal]").forEach((node) => observer.observe(node));
}

export function initBackToTop() {
  const button = el("button", { type: "button", class: "btn-icon back-to-top", "aria-label": "Back to top", hidden: true });
  render(button, icon("arrow-up"));
  document.body.append(button);
  button.addEventListener("click", () => window.scrollTo({ top: 0, behavior: "smooth" }));
  window.addEventListener("scroll", () => { button.hidden = window.scrollY < 600; }, { passive: true });
}
