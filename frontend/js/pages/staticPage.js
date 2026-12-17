// About, FAQ, Shipping & Returns and the 404 page (Section 5.12).
import { $, $$, html, icon, render, page, delegate } from "../core/dom.js";
import { initHeader } from "../components/header.js";
import { contentApi } from "../api/content.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { mountSearch } from "../components/search.js";

const sectionsHtml = (sections) => sections.map((s) => html`<section class="panel-section"><h3>${s.heading}</h3><p class="pre-wrap" style="white-space:pre-wrap">${s.text}</p></section>`);

const accordionHtml = (sections) => sections.map((s, i) => html`<div class="accordion-item">
  <h3 style="margin:0;font-size:1rem"><button type="button" class="accordion-trigger" id="q${i}" aria-expanded="false" aria-controls="a${i}">${s.heading}${icon("chevron-down")}</button></h3>
  <div class="accordion-panel" id="a${i}" role="region" aria-labelledby="q${i}" hidden>${s.text}</div></div>`);

async function init() {
  const shell = initHeader();
  const box = $("#content");
  if (!box) { // 404 page
    $$("[data-link]").forEach((a) => { a.href = page(a.dataset.link); });
    mountSearch($("#error-search"));
    return;
  }
  const slug = box.dataset.slug;
  // Only one question stays open at a time.
  delegate(box, "click", ".accordion-trigger", (event, button) => {
    const open = button.getAttribute("aria-expanded") !== "true";
    $$(".accordion-trigger", box).forEach((b) => {
      const on = b === button && open;
      b.setAttribute("aria-expanded", String(on));
      document.getElementById(b.getAttribute("aria-controls")).hidden = !on;
    });
  });
  loadInto(box, {
    skeleton: skeletons.rows(4),
    load: () => contentApi.page(slug),
    show(data) {
      $("#title").textContent = data.title;
      render(box, slug === "faq" ? accordionHtml(data.sections) : sectionsHtml(data.sections));
    }
  });
  await shell;
}

init();
