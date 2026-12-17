// Colour swatches + size/option buttons shared by the product page and the "choose option" modal.
// Selection is a pair (color, option); the variant is looked up from that pair, never guessed.
import { html, raw, render } from "../core/dom.js";

export const variantTitle = (type) => ({ size: "Size", volume: "Volume" })[type] || "Option";
export const colorsOf = (p) => p.colors || [];
export const hasColors = (p) => colorsOf(p).length > 0;
const isStandard = (p) => p.variants.length === 1 && !hasColors(p);
export const optionList = (p) => (isStandard(p) ? [] : [...new Set(p.variants.map((v) => v.option || "").filter(Boolean))]);
export const hasOptions = (p) => optionList(p).length > 0;
/** True when the customer must choose something before adding to the bag. */
export const needsChoice = (p) => hasColors(p) || hasOptions(p) || p.variants.length > 1;

export const resolveVariant = (p, color, option) => {
  if (isStandard(p)) return p.variants[0];
  return p.variants.find((v) => (v.color || "") === (color || "") && (v.option || "") === (option || "")) || null;
};
/** Most the customer can add: the stock, or the owner's per-order limit when that is lower. */
export const limitFor = (p, variant) => {
  const stock = variant ? variant.stock : p.totalStock ?? 0;
  return p.maxPerOrder > 0 ? Math.min(stock, p.maxPerOrder) : stock;
};
const a = (word) => (/^[aeiou]/i.test(word) ? "an " : "a ") + word;
export function missingMessage(p, sel) {
  if (hasColors(p) && !sel.color) return "Please select a colour";
  if (hasOptions(p) && !sel.option) return `Please select ${a(variantTitle(p.variantType).toLowerCase())}`;
  return "Please select an option";
}
export const colorImages = (p, color) => {
  const c = colorsOf(p).find((x) => x.name === color);
  return c?.images?.length ? c.images : p.images;
};
export const variantImage = (p, variant) => colorImages(p, variant?.color)[0] || p.images[0];

/** Starting selection: a single colour / single option is chosen for the customer. */
export function initialSelection(p) {
  const sel = { color: null, option: null };
  if (colorsOf(p).length === 1) sel.color = colorsOf(p)[0].name;
  const options = optionList(p);
  if (options.length === 1) sel.option = options[0];
  return sel;
}

function markup(p, sel) {
  const colors = colorsOf(p), options = optionList(p);
  const stockOfColor = (name) => p.variants.filter((v) => v.color === name).reduce((n, v) => n + v.stock, 0);
  const optionOut = (o) => {
    const pool = p.variants.filter((v) => (v.option || "") === o && (!sel.color || v.color === sel.color));
    return pool.every((v) => v.stock === 0);
  };
  return html`<p class="select-hint field-error" data-select-error role="alert" hidden></p>
    ${colors.length ? html`<div class="field" data-color-field><span class="field-label">Colour${sel.color ? html`: <strong>${sel.color}</strong>` : ""}</span>
      <div class="swatch-row" role="group" aria-label="Colour">${colors.map((c) => {
        const out = stockOfColor(c.name) === 0;
        return html`<button type="button" class="swatch" data-color="${c.name}" aria-pressed="${c.name === sel.color}" ${out ? "disabled" : ""} ${out ? raw('title="Out of stock"') : ""}>
          <span class="swatch-dot" style="${c.hex ? `background:${c.hex}` : ""}"></span><span>${c.name}</span></button>`;
      })}</div></div>` : ""}
    ${options.length ? html`<div class="field" data-option-field><span class="field-label">${variantTitle(p.variantType)}</span>
      <div class="variant-grid" role="group" aria-label="${variantTitle(p.variantType)}">${options.map((o) => {
        const v = resolveVariant(p, sel.color, o) || p.variants.find((x) => (x.option || "") === o);
        const out = optionOut(o);
        return html`<button type="button" class="variant" data-variant="${v.id}" data-option="${o}" aria-pressed="${o === sel.option}" ${out ? "disabled" : ""} ${out ? raw('title="Out of stock"') : ""}>${o}</button>`;
      })}</div></div>` : ""}`;
}

/**
 * Draws the pickers into `container`. onChange(sel, variant) runs after every click.
 * Returns { sel, variant(), check() }; check() shows the "please select" message and returns false when incomplete.
 */
export function mountVariantSelect(container, p, { onChange = () => {} } = {}) {
  const sel = initialSelection(p);
  const variant = () => resolveVariant(p, sel.color, sel.option);
  const draw = () => render(container, markup(p, sel));
  const complete = () => !needsChoice(p) || !!variant();
  draw();
  container.addEventListener("click", (event) => {
    const swatch = event.target.closest("[data-color]"), option = event.target.closest("[data-option]");
    if (!swatch && !option) return;
    if (swatch) {
      sel.color = swatch.dataset.color;
      // keep the chosen size when this colour has it in stock, otherwise ask again
      const keep = sel.option && resolveVariant(p, sel.color, sel.option);
      if (!keep || keep.stock === 0) sel.option = optionList(p).length === 1 ? optionList(p)[0] : null;
    }
    if (option) sel.option = option.dataset.option;
    draw();
    onChange(sel, variant());
  });
  return {
    sel, variant,
    check() {
      if (complete()) return true;
      const note = container.querySelector("[data-select-error]");
      note.textContent = missingMessage(p, sel);
      note.hidden = false;
      container.classList.remove("shake"); void container.offsetWidth; container.classList.add("shake");
      container.scrollIntoView({ block: "center", behavior: "smooth" });
      return false;
    }
  };
}
