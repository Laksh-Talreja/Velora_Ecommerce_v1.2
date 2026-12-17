// Add / Edit product panel (Section 6.4).
// The panel keeps its data in a plain JS object (`s`) and only redraws small sections of the form,
// so a validation error can never wipe what the owner already typed.
import { html, icon, render, asset, delegate, debounce, raw } from "../core/dom.js";
import * as v from "../core/validators.js";
import { adminApi } from "../api/admin.js";
import { openSidePanel } from "./sidePanel.js";
import { field, checkbox, setupValidation, formBanner } from "./forms.js";
import { toast } from "./toast.js";

const SPECS = {
  clothing: ["Material", "Fit", "Care", "Origin"], watches: ["Case size", "Movement", "Strap", "Water resistance", "Glass"],
  perfumes: ["Concentration", "Top notes", "Heart notes", "Base notes", "Longevity"], shoes: ["Material", "Sole", "Closure", "Origin"]
};
const COLOR_HEX = { Black: "#111111", White: "#FFFFFF", Navy: "#1F2A44", Blue: "#1E40AF", Silver: "#C0C0C0", Gold: "#D4AF37", Grey: "#808080", Brown: "#6B4423", Beige: "#D8C3A5", Red: "#B91C1C", Green: "#166534" };
// What each category offers when the owner builds variants.
const TEMPLATES = {
  clothing: { type: "size", label: "Sizes", presets: ["XS", "S", "M", "L", "XL", "XXL"], colors: ["Black", "White", "Navy", "Grey", "Beige", "Brown"], colorHint: "Colours (each can have its own photos)" },
  shoes: { type: "size", label: "Sizes", presets: ["38", "39", "40", "41", "42", "43", "44", "45", "46"], colors: ["Black", "White", "Brown", "Navy"], colorHint: "Colours (optional)" },
  watches: { type: "option", label: "Options", presets: [], colors: ["Black", "Blue", "Silver", "Gold"], colorHint: "Colours (each colour has its own photos)" },
  perfumes: { type: "volume", label: "Volumes", presets: ["30ml", "50ml", "100ml"], colors: [], colorHint: "Colours (optional)" },
  other: { type: "option", label: "Options", presets: [], colors: ["Black", "White", "Silver", "Gold", "Blue"], colorHint: "Colours (optional)" }
};
const MAX = { images: 8, colorImages: 5, colors: 8, variants: 60, bullets: 20 };
const OK_TYPES = ["image/jpeg", "image/png", "image/webp"];
const MAX_BYTES = 5 * 1024 * 1024;
let uid = 0;
const newUid = () => "c" + ++uid;

function templateFor(categories, id) {
  const cat = categories.find((c) => c.id === id);
  const text = `${id || ""} ${cat?.name || ""}`.toLowerCase();
  if (/shoe|footwear|sneaker/.test(text)) return "shoes";
  if (/watch/.test(text)) return "watches";
  if (/perfume|fragrance|cologne/.test(text)) return "perfumes";
  if (/cloth|apparel|fashion|wear|shirt/.test(text)) return "clothing";
  return "other";
}

const removeBtn = (label) => html`<button type="button" class="btn-icon danger" data-remove-row aria-label="${label}">${icon("trash-2", 18)}</button>`;
const input = (key, value, placeholder, cls = "") => html`<div class="field ${cls}"><input class="input" data-key="${key}" value="${value}" placeholder="${placeholder}" aria-label="${placeholder}"></div>`;
const specRow = (item = {}) => html`<div class="repeat-row cols-2" data-spec-row>${input("label", item.label || "", "Label")}${input("value", item.value || "", "Value")}${removeBtn("Remove specification")}</div>`;
const errBox = (key) => html`<div class="field-error" data-err="${key}" role="alert" hidden></div>`;

/** Starting state, built from the product being edited (or empty for a new one). */
function initialState(p, categories) {
  const colors = (p.colors || []).map((c) => ({ uid: newUid(), name: c.name || "", hex: c.hex || "", images: [...(c.images || [])] }));
  const byName = new Map(colors.map((c) => [c.name, c]));
  const stock = {}, sku = {};
  const options = [];
  const list = p.variants || [];
  const standardOnly = list.length === 1 && !list[0].color && !(list[0].option) && /^standard$/i.test(list[0].label || "Standard");
  for (const x of list) {
    let color = x.color ?? "", option = x.option;
    if (option === undefined) option = x.label && x.label !== color ? x.label : "";
    if (standardOnly || /^standard$/i.test(option) && !color && list.length === 1) option = "";
    const owner = byName.get(color);
    const key = `${owner ? owner.uid : ""}|${option}`;
    stock[key] = String(x.stock ?? 0);
    if (x.sku) sku[key] = x.sku;
    if (option && !options.includes(option)) options.push(option);
  }
  const format = p.descriptionFormat === "bullets" ? "bullets" : "paragraph";
  const items = format === "bullets" ? [...(p.descriptionItems?.length ? p.descriptionItems : String(p.description || "").split("\n"))] : [];
  return {
    format, items: items.length ? items : [""], images: [...(p.images || [])], colors, options, stock, sku, uploadErrors: {}, pending: 0,
    template: templateFor(categories, p.category)
  };
}

function content({ product: p, categories }, s) {
  const group = (title, body) => html`<fieldset class="panel-group"><legend>${title}</legend>${body}</fieldset>`;
  const options = categories.filter((c) => c.active || c.id === p.category).map((c) => [c.id, c.name]);
  return html`${group("Basics", html`${field({ name: "name", label: "Name", required: true, value: p.name || "" })}
      <div class="form-grid">${field({ name: "sku", label: "SKU", required: true, value: p.sku || "" })}
      ${field({ name: "category", label: "Category", type: "select", required: true, value: p.category || "", options: [["", "Choose…"], ...options] })}</div>
      ${field({ name: "status", label: "Status", type: "select", value: p.status || "active", options: [["draft", "Draft"], ["active", "Active"], ["archived", "Archived"]], hint: "Out of Stock is set automatically when all stock is 0." })}
      ${field({ name: "shortDescription", label: "Short description", value: p.shortDescription || "", counter: 160 })}
      <div class="field" data-desc-format><span class="label-like">Description format</span>
        <div class="row">
          <label class="check"><input type="radio" name="descriptionFormat" value="paragraph" ${s.format === "paragraph" ? "checked" : ""}><span>Paragraph</span></label>
          <label class="check"><input type="radio" name="descriptionFormat" value="bullets" ${s.format === "bullets" ? "checked" : ""}><span>Bullet points</span></label></div></div>
      <div data-desc-paragraph ${s.format === "paragraph" ? "" : "hidden"}>${field({ name: "description", label: "Description", type: "textarea", required: true, value: s.format === "paragraph" ? p.description || "" : "", counter: 2000 })}</div>
      <div data-desc-bullets class="field" ${s.format === "bullets" ? "" : "hidden"}>
        <label>Description points <span class="req" aria-hidden="true">*</span></label>
        <div data-bullets></div>
        <button type="button" class="btn btn-outline btn-sm" data-add-bullet>${icon("plus", 16)} Add point</button>
        <div class="field-hint"><span>Each point 2–200 characters, at least 20 characters in total, up to 20 points.</span></div>${errBox("bullets")}</div>`)}
    ${group("Pricing & limits", html`<div class="form-grid">${field({ name: "price", label: "Price (PKR)", required: true, value: p.price ?? "" })}
      ${field({ name: "salePrice", label: "Sale price (PKR)", value: p.salePrice ?? "" })}</div>
      ${field({ name: "maxPerOrder", label: "Max per order (optional)", value: p.maxPerOrder > 0 ? p.maxPerOrder : "", hint: "Leave empty: customers can buy up to the stock available." })}`)}
    ${group("Images", html`<p class="small muted">Product photos. The first one is the main image, also used on cards and as the fallback for colours without photos.</p><div data-images-box></div>`)}
    ${group("Colours & variants", html`<p class="small muted" data-variant-intro></p>
      <div data-colors-box></div><div data-variants-box></div>${errBox("variants")}`)}
    ${group("Specifications", html`<div data-specs>${(p.specs || []).map(specRow)}</div><div class="row"><button type="button" class="btn btn-outline btn-sm" data-add="spec">${icon("plus", 16)} Add row</button>
      <button type="button" class="btn btn-ghost btn-sm" data-suggest>Add suggested specs</button></div>`)}
    ${group("Tags", html`<div class="row">${checkbox("isFeatured", "Featured", p.isFeatured)}${checkbox("isNew", "New", p.isNew)}</div>`)}
    ${group("Related products", html`<p class="small muted">Up to 6 products shown in “Complete the Look”.</p><div class="chip-list" data-chips></div>
      <input class="input" type="search" data-related-search placeholder="Search products to link…" aria-label="Search related products"><div class="check-list" data-matches hidden></div>`)}`;
}

function rules() {
  const whole = (x) => v.wholeNumber(x, 1);
  return {
    name: (x) => (v.lengthBetween(x, 3, 80) ? "" : "Name must be 3 to 80 characters."),
    sku: (x) => (/^[A-Za-z0-9-]+$/.test(x.trim()) ? "" : "Use letters, numbers and dashes only."),
    category: (x) => (x ? "" : "Choose a category."),
    shortDescription: (x) => (v.maxLength(x, 160) ? "" : "Keep it under 160 characters."),
    description: (x, all) => (all.descriptionFormat === "bullets" || v.lengthBetween(x, 20, 2000) ? "" : "Description must be 20 to 2000 characters."),
    price: (x) => (whole(x) ? "" : "Price must be a whole number above 0."),
    salePrice: (x, all) => (!x.trim() || (whole(x) && v.priceBelow(x, all.price)) ? "" : "Sale price must be a whole number lower than the price."),
    maxPerOrder: (x) => (!x.trim() || whole(x) ? "" : "Use a whole number of 1 or more, or leave empty.")
  };
}

function readRows(form, selector, keys) {
  return [...form.querySelectorAll(selector)].map((row) => Object.fromEntries(keys.map((k) => [k, row.querySelector(`[data-key="${k}"]`).value.trim()])));
}

export function openProductForm(productId, onSaved) {
  let related = [], all = [];
  let s = null;
  let cats = [];
  openSidePanel({
    title: productId ? "Edit product" : "Add Product",
    saveLabel: productId ? "Save Changes" : "Save Product",
    async load() {
      const [categories, products, current] = await Promise.all([
        adminApi.categories.list(), adminApi.products.list({ pageSize: 100, sort: "name_asc" }),
        productId ? adminApi.products.get(productId) : Promise.resolve({ product: {} })
      ]);
      all = products.items;
      cats = categories.items;
      related = [...(current.product.relatedIds || [])];
      s = initialState(current.product, cats);
      return { categories: categories.items, all, product: current.product };
    },
    content: (data) => content(data, s),
    onReady(form, data, panel) {
      const validator = setupValidation(form, rules());
      const $f = (sel) => form.querySelector(sel);
      const keyOf = (c) => `${c.uid}|`;

      // ---- errors that belong to parts of the form without a named input -------------------
      const setErr = (key, message) => {
        const node = form.querySelector(`[data-err="${CSS.escape(key)}"]`);
        if (!node) return false;
        node.hidden = !message;
        node.classList.toggle("show", !!message);
        render(node, message ? html`${icon("circle-alert", 16)}<span>${message}</span>` : "");
        return true;
      };
      const clearCustomErrors = () => form.querySelectorAll("[data-err]").forEach((n) => { n.hidden = true; n.classList.remove("show"); n.innerHTML = ""; });

      // ---- description (paragraph or bullets) ---------------------------------------------
      const drawBullets = () => {
        render($f("[data-bullets]"), s.items.map((text, i) => html`<div class="repeat-row" data-bullet-row>
          <div class="field"><input class="input" data-bullet="${i}" value="${text}" maxlength="200" placeholder="Point ${i + 1}" aria-label="Description point ${i + 1}"></div>
          <button type="button" class="btn-icon danger" data-remove-bullet="${i}" aria-label="Remove point ${i + 1}">${icon("trash-2", 18)}</button></div>`));
      };
      const setFormat = (format) => {
        if (format === s.format) return;
        const area = form.elements.description;
        if (format === "bullets" && s.items.every((x) => !x.trim())) {
          const lines = area.value.split(/\n+/).map((x) => x.trim()).filter(Boolean).slice(0, MAX.bullets);
          s.items = lines.length ? lines : [""];
        }
        s.format = format;
        $f("[data-desc-paragraph]").hidden = format !== "paragraph";
        $f("[data-desc-bullets]").hidden = format !== "bullets";
        drawBullets();
      };
      drawBullets();
      form.addEventListener("change", (e) => { if (e.target.name === "descriptionFormat") { setFormat(e.target.value); setErr("bullets", ""); } });
      delegate(form, "input", "[data-bullet]", (e, b) => { s.items[Number(b.dataset.bullet)] = b.value; setErr("bullets", ""); });
      delegate(form, "keydown", "[data-bullet]", (e, b) => {
        if (e.key !== "Enter") return;
        e.preventDefault();
        if (s.items.length >= MAX.bullets) return;
        const at = Number(b.dataset.bullet) + 1;
        s.items.splice(at, 0, "");
        drawBullets();
        $f(`[data-bullet="${at}"]`)?.focus();
        panel.markDirty();
      });
      delegate(form, "click", "[data-remove-bullet]", (e, b) => {
        s.items.splice(Number(b.dataset.removeBullet), 1);
        if (!s.items.length) s.items = [""];
        drawBullets(); panel.markDirty();
      });
      $f("[data-add-bullet]").addEventListener("click", () => {
        if (s.items.length >= MAX.bullets) { toast.info(`Up to ${MAX.bullets} points.`); return; }
        s.items.push("");
        drawBullets();
        $f(`[data-bullet="${s.items.length - 1}"]`)?.focus();
        panel.markDirty();
      });

      // ---- images (real uploads) -----------------------------------------------------------
      const listFor = (key) => (key === "main" ? s.images : s.colors.find((c) => c.uid === key)?.images);
      const uploader = (key, list, max) => html`<div class="upload-box" data-upload-box="${key}">
        <div class="upload-thumbs">${list.map((path, i) => html`<figure class="upload-thumb" data-path="${path}">
          <img src="${asset(path)}" alt="Image ${i + 1}" width="96" height="96">
          ${i === 0 ? html`<span class="upload-main">Main</span>` : html`<button type="button" class="btn btn-ghost btn-sm" data-make-main="${key}" data-index="${i}">Make main</button>`}
          <button type="button" class="btn-icon danger" data-remove-image="${key}" data-index="${i}" aria-label="Remove image ${i + 1}">${icon("trash-2", 16)}</button></figure>`)}</div>
        <label class="btn btn-outline btn-sm upload-pick">${icon("upload", 16)} Upload images<input type="file" accept="image/jpeg,image/png,image/webp" multiple hidden data-upload="${key}" data-testid="upload-${key}"></label>
        <span class="small muted">JPEG, PNG or WebP, up to 5 MB each (max ${max}).</span>
        <span class="small muted" data-upload-status="${key}" role="status"></span>
        <ul class="upload-errors small">${(s.uploadErrors[key] || []).map((m) => html`<li class="field-error show">${m}</li>`)}</ul>
        ${errBox("images:" + key)}</div>`;
      const drawImages = () => render($f("[data-images-box]"), uploader("main", s.images, MAX.images));

      // ---- colours ---------------------------------------------------------------------------
      const tpl = () => TEMPLATES[s.template] || TEMPLATES.other;
      const drawColors = () => {
        const t = tpl();
        const taken = new Set(s.colors.map((c) => c.name.toLowerCase()));
        render($f("[data-colors-box]"), html`<h4 class="sub-title">${t.colorHint}</h4>
          <div class="swatch-presets">${t.colors.filter((n) => !taken.has(n.toLowerCase())).map((n) => html`<button type="button" class="btn btn-outline btn-sm" data-preset-color="${n}"><span class="swatch-dot" style="background:${COLOR_HEX[n] || "#999"}"></span>${n}</button>`)}
            <span class="swatch-custom"><input class="input" data-new-color-name placeholder="Custom colour name" aria-label="Custom colour name" maxlength="30">
            <input type="color" data-new-color-hex value="#111111" aria-label="Custom colour value">
            <button type="button" class="btn btn-outline btn-sm" data-add-color>${icon("plus", 16)} Add colour</button></span></div>
          ${errBox("colors")}
          <div data-color-cards>${s.colors.map((c) => html`<div class="color-card" data-color-card="${c.uid}">
            <div class="color-card-head"><span class="swatch-dot lg" style="background:${c.hex || "#999"}"></span>
              <div class="field"><input class="input" data-color-name="${c.uid}" value="${c.name}" maxlength="30" placeholder="Colour name" aria-label="Colour name"></div>
              <input type="color" data-color-hex="${c.uid}" value="${/^#[0-9a-fA-F]{6}$/.test(c.hex) ? c.hex : "#999999"}" aria-label="Colour value">
              <button type="button" class="btn-icon danger" data-remove-color="${c.uid}" aria-label="Remove colour ${c.name}">${icon("trash-2", 18)}</button></div>
            ${errBox("colorname:" + c.uid)}
            <p class="small muted">Photos shown when customers pick this colour.</p>${uploader(c.uid, c.images, MAX.colorImages)}</div>`)}</div>`);
      };

      // ---- options (sizes / volumes / custom) and stock ------------------------------------
      const drawVariants = () => {
        const t = tpl();
        const extras = s.options.filter((o) => !t.presets.includes(o));
        const colorsActive = s.colors;
        const rows = [];
        const stockInput = (key, label) => html`<div class="field"><input class="input stock-input" type="number" min="0" step="1" inputmode="numeric" data-stock="${key}" value="${s.stock[key] ?? ""}" placeholder="0" aria-label="Stock for ${label}"></div>`;
        if (colorsActive.length && s.options.length) {
          rows.push(html`<div class="stock-grid" style="--cols:${s.options.length}">
            <span></span>${s.options.map((o) => html`<span class="stock-head">${o}</span>`)}
            ${colorsActive.map((c) => html`<span class="stock-rowhead"><span class="swatch-dot" style="background:${c.hex || "#999"}"></span>${c.name || "Colour"}</span>${s.options.map((o) => stockInput(`${c.uid}|${o}`, `${c.name} ${o}`))}`)}</div>`);
        } else if (colorsActive.length) {
          rows.push(html`<div class="stock-list">${colorsActive.map((c) => html`<label class="stock-line"><span><span class="swatch-dot" style="background:${c.hex || "#999"}"></span> ${c.name || "Colour"}</span>${stockInput(keyOf(c), c.name)}</label>`)}</div>`);
        } else if (s.options.length) {
          rows.push(html`<div class="stock-list">${s.options.map((o) => html`<label class="stock-line"><span>${o}</span>${stockInput(`|${o}`, o)}</label>`)}</div>`);
        } else {
          rows.push(html`<div class="stock-list"><label class="stock-line"><span>Stock</span>${stockInput("|", "this product")}</label></div>`);
        }
        render($f("[data-variants-box]"), html`<h4 class="sub-title">${t.label}${t.presets.length ? "" : " (optional)"}</h4>
          ${t.presets.length ? html`<div class="option-presets">${t.presets.map((o) => html`<button type="button" class="chip-toggle" data-toggle-option="${o}" aria-pressed="${s.options.includes(o)}">${o}</button>`)}</div>` : ""}
          <div class="option-presets">${extras.map((o) => html`<span class="chip">${o}<button type="button" data-remove-option="${o}" aria-label="Remove ${o}">${icon("x", 14)}</button></span>`)}
            <span class="swatch-custom"><input class="input" data-new-option placeholder="Add ${t.presets.length ? "custom " : ""}option" aria-label="Add option" maxlength="30"><button type="button" class="btn btn-outline btn-sm" data-add-option>${icon("plus", 16)} Add</button></span></div>
          <h4 class="sub-title">Stock</h4>${rows}`);
        $f("[data-variant-intro]").textContent = colorsActive.length && s.options.length
          ? "Enter the stock for every colour and size combination."
          : "Add colours and/or options below, then enter the stock. With neither, a single stock number is used.";
        form.elements.variantType && void 0;
      };
      const redrawAll = () => { drawImages(); drawColors(); drawVariants(); };
      redrawAll();

      // colour actions
      const addColor = (name, hex) => {
        name = name.trim();
        if (!name) { setErr("colors", "Enter a colour name."); return; }
        if (s.colors.length >= MAX.colors) { setErr("colors", `Up to ${MAX.colors} colours.`); return; }
        if (s.colors.some((c) => c.name.toLowerCase() === name.toLowerCase())) { setErr("colors", "That colour is already added."); return; }
        s.colors.push({ uid: newUid(), name, hex: hex || COLOR_HEX[name] || "", images: [] });
        drawColors(); drawVariants(); panel.markDirty();
      };
      delegate(form, "click", "[data-preset-color]", (e, b) => addColor(b.dataset.presetColor, COLOR_HEX[b.dataset.presetColor]));
      delegate(form, "click", "[data-add-color]", () => addColor($f("[data-new-color-name]").value, $f("[data-new-color-hex]").value));
      delegate(form, "keydown", "[data-new-color-name]", (e) => { if (e.key === "Enter") { e.preventDefault(); addColor(e.target.value, $f("[data-new-color-hex]").value); } });
      delegate(form, "click", "[data-remove-color]", (e, b) => { s.colors = s.colors.filter((c) => c.uid !== b.dataset.removeColor); drawColors(); drawVariants(); panel.markDirty(); });
      delegate(form, "input", "[data-color-name]", (e, b) => { const c = s.colors.find((x) => x.uid === b.dataset.colorName); if (c) c.name = b.value; setErr("colorname:" + c.uid, ""); });
      delegate(form, "change", "[data-color-name]", () => drawVariants());
      delegate(form, "input", "[data-color-hex]", (e, b) => {
        const c = s.colors.find((x) => x.uid === b.dataset.colorHex);
        if (c) { c.hex = b.value; b.closest(".color-card-head").querySelector(".swatch-dot").style.background = b.value; }
      });
      delegate(form, "change", "[data-color-hex]", () => drawVariants());

      // option actions
      delegate(form, "click", "[data-toggle-option]", (e, b) => {
        const o = b.dataset.toggleOption;
        s.options = s.options.includes(o) ? s.options.filter((x) => x !== o) : tpl().presets.filter((x) => s.options.includes(x) || x === o).concat(s.options.filter((x) => !tpl().presets.includes(x)));
        drawVariants(); panel.markDirty();
      });
      const addOption = () => {
        const box = $f("[data-new-option]"), value = box.value.trim();
        if (!value) return;
        if (s.options.some((o) => o.toLowerCase() === value.toLowerCase())) { toast.info("That option is already added."); return; }
        s.options.push(value);
        drawVariants(); panel.markDirty();
        $f("[data-new-option]")?.focus();
      };
      delegate(form, "click", "[data-add-option]", addOption);
      delegate(form, "keydown", "[data-new-option]", (e) => { if (e.key === "Enter") { e.preventDefault(); addOption(); } });
      delegate(form, "click", "[data-remove-option]", (e, b) => { s.options = s.options.filter((o) => o !== b.dataset.removeOption); drawVariants(); panel.markDirty(); });
      delegate(form, "input", "[data-stock]", (e, b) => { s.stock[b.dataset.stock] = b.value; b.closest(".field").classList.remove("has-error"); setErr("variants", ""); });

      // category change keeps what was typed and only swaps the suggestions
      form.elements.category.addEventListener("change", () => {
        s.template = templateFor(cats, form.elements.category.value);
        drawColors(); drawVariants();
      });

      // upload handling
      const uploadFiles = async (key, files) => {
        const list = listFor(key);
        if (!list) return;
        const max = key === "main" ? MAX.images : MAX.colorImages;
        const errors = [];
        setErr("images:" + key, "");
        const status = $f(`[data-upload-status="${CSS.escape(key)}"]`);
        s.pending += 1;
        for (const file of files) {
          if (!OK_TYPES.includes(file.type)) { errors.push(`${file.name}: only JPEG, PNG or WebP images are allowed.`); continue; }
          if (file.size > MAX_BYTES) { errors.push(`${file.name}: larger than 5 MB.`); continue; }
          if (list.length >= max) { errors.push(`${file.name}: up to ${max} images.`); continue; }
          if (status) status.textContent = `Uploading ${file.name}…`;
          try {
            const data = await adminApi.upload(file);
            list.push(data.path || data.url);
            panel.markDirty();
          } catch (error) { errors.push(`${file.name}: ${error.message}`); }
        }
        s.pending -= 1;
        s.uploadErrors[key] = errors;
        const stillThere = listFor(key);
        if (!stillThere) return;
        key === "main" ? drawImages() : drawColors();
      };
      form.addEventListener("change", (e) => {
        const key = e.target.dataset?.upload;
        if (!key) return;
        const files = [...e.target.files];
        e.target.value = "";
        if (files.length) uploadFiles(key, files);
      });
      delegate(form, "click", "[data-remove-image]", (e, b) => {
        const key = b.dataset.removeImage, list = listFor(key);
        list?.splice(Number(b.dataset.index), 1);
        key === "main" ? drawImages() : drawColors();
        panel.markDirty();
      });
      delegate(form, "click", "[data-make-main]", (e, b) => {
        const key = b.dataset.makeMain, list = listFor(key), i = Number(b.dataset.index);
        if (list) list.unshift(...list.splice(i, 1));
        key === "main" ? drawImages() : drawColors();
        panel.markDirty();
      });

      // ---- related products and specs (unchanged behaviour) -----------------------------------
      const chips = $f("[data-chips]"), matches = $f("[data-matches]"), search = $f("[data-related-search]");
      const nameOf = (id) => all.find((p) => p.id === id)?.name || id;
      const drawChips = () => render(chips, related.map((id) => html`<span class="chip">${nameOf(id)}<button type="button" data-unlink="${id}" aria-label="Remove ${nameOf(id)}">${icon("x", 14)}</button></span>`));
      let sequence = 0;
      const find = debounce(async () => {
        const q = search.value.trim(), mine = ++sequence;
        if (!q) { matches.hidden = true; return; }
        try {
          const { items } = await adminApi.products.list({ q, pageSize: 8 });
          if (mine !== sequence) return;
          const list = items.filter((p) => p.id !== productId);
          matches.hidden = false;
          render(matches, list.length ? list.map((p) => { if (!all.some((x) => x.id === p.id)) all.push(p); return html`<label class="check"><input type="checkbox" data-link="${p.id}" ${related.includes(p.id) ? "checked" : ""}><span>${p.name}</span></label>`; }) : raw('<p class="muted">No matches.</p>'));
        } catch (error) { toast.fromError(error); }
      }, 250);
      drawChips();
      search.addEventListener("input", (e) => { e.stopPropagation(); find(); });
      form.addEventListener("change", (e) => {
        const link = e.target.dataset.link;
        if (!link) return;
        if (e.target.checked && related.length >= 6) { e.target.checked = false; toast.info("You can link up to 6 products."); return; }
        related = e.target.checked ? [...related, link] : related.filter((id) => id !== link);
        drawChips();
      });
      delegate(form, "click", "[data-unlink]", (e, b) => {
        related = related.filter((id) => id !== b.dataset.unlink);
        const box = matches.querySelector(`[data-link="${b.dataset.unlink}"]`);
        if (box) box.checked = false;
        drawChips(); panel.markDirty();
      });
      delegate(form, "click", "[data-add]", (e, b) => { if (b.dataset.add === "spec") { $f("[data-specs]").insertAdjacentHTML("beforeend", String(specRow())); panel.markDirty(); } });
      delegate(form, "click", "[data-remove-row]", (e, b) => { b.closest(".repeat-row").remove(); panel.markDirty(); });
      $f("[data-suggest]").addEventListener("click", () => {
        const labels = SPECS[form.elements.category.value];
        if (!labels) { toast.info("Choose one of the main categories first."); return; }
        const have = readRows(form, "[data-spec-row]", ["label"]).map((x) => x.label);
        labels.filter((l) => !have.includes(l)).forEach((label) => $f("[data-specs]").insertAdjacentHTML("beforeend", String(specRow({ label }))));
        panel.markDirty();
      });

      // ---- validation: shows every problem next to its field and never clears the form -------
      const checkCustom = () => {
        let count = 0;
        const fail = (key, message) => { count += 1; setErr(key, message); };
        if (s.format === "bullets") {
          const items = s.items.map((x) => x.trim()).filter(Boolean);
          if (!items.length) fail("bullets", "Add at least one description point.");
          else if (items.some((x) => x.length < 2 || x.length > 200)) fail("bullets", "Each point must be 2 to 200 characters.");
          else if (items.join("\n").length < 20) fail("bullets", "The description points need at least 20 characters in total.");
          else if (items.length > MAX.bullets) fail("bullets", `Up to ${MAX.bullets} points.`);
        }
        if (!s.images.length) fail("images:main", "Upload at least one product image.");
        const names = new Set();
        for (const c of s.colors) {
          const name = c.name.trim();
          if (!name) fail("colorname:" + c.uid, "Give this colour a name.");
          else if (names.has(name.toLowerCase())) fail("colorname:" + c.uid, "Colour names must be unique.");
          names.add(name.toLowerCase());
        }
        // every stock box that is on screen must be a whole number, 0 or more
        let bad = 0;
        form.querySelectorAll("[data-stock]").forEach((box) => {
          const ok = v.wholeNumber(box.value, 0);
          box.closest(".field").classList.toggle("has-error", !ok);
          if (!ok) bad += 1;
        });
        if (bad) fail("variants", "Stock must be a whole number, 0 or more, for every option.");
        const total = (s.colors.length || 1) * (s.options.length || 1);
        if (total > MAX.variants) fail("variants", `Too many combinations (${total}). The limit is ${MAX.variants}.`);
        if (s.pending > 0) fail("variants", "Please wait for the image uploads to finish.");
        return count;
      };
      const validate = () => {
        clearCustomErrors();
        const standardOk = validator.validate();
        const custom = checkCustom();
        const shown = form.querySelectorAll(":scope .field.has-error, [data-err].show").length;
        if (standardOk && !custom) return true;
        formBanner(form, `Please fix ${shown || 1} highlighted ${shown === 1 ? "field" : "fields"} before saving.`);
        if (standardOk) {
          const first = form.querySelector(".has-error, [data-err].show");
          first?.scrollIntoView({ block: "center", behavior: "smooth" });
          first?.closest("fieldset, div")?.querySelector("input, button")?.focus({ preventScroll: true });
        }
        return false;
      };
      return { validate };
    },
    async onSave(form) {
      const el = form.elements, text = (name) => el[name].value.trim();
      const t = TEMPLATES[s.template] || TEMPLATES.other;
      const colors = s.colors.map((c) => ({ name: c.name.trim(), hex: c.hex || "", images: [...c.images] }));
      const variants = [];
      const push = (color, option) => {
        const owner = color ? s.colors.find((c) => c.name.trim() === color.name.trim()) : null;
        const key = `${owner ? owner.uid : ""}|${option}`;
        const item = { color: owner ? owner.name.trim() : "", option: option || (owner || s.options.length ? "" : "Standard"), stock: Number(s.stock[key] ?? 0) };
        if (s.sku[key]) item.sku = s.sku[key];
        variants.push(item);
      };
      const colorList = s.colors.length ? s.colors : [null];
      const optionList = s.options.length ? s.options : [""];
      for (const c of colorList) for (const o of optionList) push(c, o);
      const bullets = s.items.map((x) => x.trim()).filter(Boolean);
      const body = {
        sku: text("sku"), name: text("name"), category: el.category.value, status: el.status.value,
        shortDescription: text("shortDescription"),
        descriptionFormat: s.format,
        description: s.format === "bullets" ? bullets.join("\n") : text("description"),
        descriptionItems: s.format === "bullets" ? bullets : [],
        price: Number(text("price")), salePrice: text("salePrice") ? Number(text("salePrice")) : null,
        maxPerOrder: text("maxPerOrder") ? Number(text("maxPerOrder")) : 0,
        variantType: s.options.length ? t.type : "option",
        colors, variants,
        images: [...s.images],
        specs: readRows(form, "[data-spec-row]", ["label", "value"]).filter((x) => x.label && x.value),
        isNew: el.isNew.checked, isFeatured: el.isFeatured.checked, relatedIds: related
      };
      try {
        if (productId) await adminApi.products.update(productId, body);
        else await adminApi.products.create(body);
      } catch (error) { throw mapError(error, form); }
      toast.success(productId ? "Product saved" : "Product added");
      onSaved();
    }
  });
}

/** Points a server error at the right place: named inputs inline, the rest next to their section. */
function mapError(error, form) {
  const f = error.field || "";
  const show = (key) => {
    const node = form.querySelector(`[data-err="${CSS.escape(key)}"]`);
    if (!node) return false;
    node.hidden = false;
    node.classList.add("show");
    node.textContent = error.message;
    node.scrollIntoView({ block: "center", behavior: "smooth" });
    return true;
  };
  let handled = false;
  if (/^variants/.test(f)) handled = show("variants");
  else if (/^colors\[(\d+)\]\.images/.test(f)) { const i = Number(/\[(\d+)\]/.exec(f)[1]); const card = form.querySelectorAll("[data-color-card]")[i]; handled = card ? show("images:" + card.dataset.colorCard) : false; }
  else if (/^colors/.test(f)) handled = show("colors");
  else if (/^descriptionItems/.test(f)) handled = show("bullets");
  else if (/^images/.test(f)) handled = show("images:main");
  if (handled) { error.field = null; error.message = error.message || "Please fix the highlighted fields."; }
  return error;
}
