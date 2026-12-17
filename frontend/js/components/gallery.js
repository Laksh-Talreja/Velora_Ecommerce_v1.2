// Product gallery: thumbnails and hover zoom on desktop, swipe strip on mobile.
// mountGallery returns { setImages(list) } so choosing a colour can swap the whole gallery.
import { html, render, asset } from "../core/dom.js";

export function mountGallery(root, product, initial) {
  let images = [""], current = 0;
  const imageEl = () => root.querySelector(".gallery-main img");

  const show = (index) => {
    current = (index + images.length) % images.length;
    const image = imageEl();
    delete image.dataset.fallback;
    image.src = asset(images[current]);
    root.querySelectorAll("[data-index]").forEach((t, i) => t.setAttribute("aria-current", String(i === current)));
  };

  function draw(list) {
    images = list && list.length ? list : product.images.length ? product.images : [""];
    current = 0;
    render(root, html`<div class="gallery-main" tabindex="0" aria-label="Product images. Use left and right arrow keys.">
        <img src="${asset(images[0])}" alt="${product.name}" width="640" height="800" data-gallery-main></div>
      ${images.length > 1 ? html`<div class="gallery-thumbs">${images.map((src, i) => html`<button type="button" data-index="${i}" aria-current="${i === 0}" aria-label="Show image ${i + 1}"><img src="${asset(src)}" alt="" width="72" height="90"></button>`)}</div>` : ""}
      <div class="gallery-strip">${images.map((src, i) => html`<img src="${asset(src)}" alt="${product.name}, image ${i + 1}" ${i ? "loading=lazy" : ""} width="400" height="500">`)}</div>
      ${images.length > 1 ? html`<div class="gallery-dots" aria-hidden="true">${images.map((_, i) => html`<span class="${i === 0 ? "is-on" : ""}"></span>`)}</div>` : ""}`);
    const main = root.querySelector(".gallery-main");
    main.addEventListener("mousemove", (event) => {
      const box = main.getBoundingClientRect();
      imageEl().style.transformOrigin = `${((event.clientX - box.left) / box.width) * 100}% ${((event.clientY - box.top) / box.height) * 100}%`;
      main.classList.add("is-zoomed");
    });
    main.addEventListener("mouseleave", () => main.classList.remove("is-zoomed"));
    root.querySelectorAll("[data-index]").forEach((t) => t.addEventListener("click", () => show(Number(t.dataset.index))));
    const strip = root.querySelector(".gallery-strip");
    strip.addEventListener("scroll", () => {
      const index = Math.round(strip.scrollLeft / strip.clientWidth);
      root.querySelectorAll(".gallery-dots span").forEach((dot, i) => dot.classList.toggle("is-on", i === index));
    }, { passive: true });
  }

  root.addEventListener("keydown", (event) => {
    if (event.key === "ArrowRight") show(current + 1);
    if (event.key === "ArrowLeft") show(current - 1);
  });
  draw(initial);
  return { setImages: draw };
}
