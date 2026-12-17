// Small DOM helpers. The html`` tag escapes every value automatically.
export const $ = (selector, root = document) => root.querySelector(selector);
export const $$ = (selector, root = document) => Array.from(root.querySelectorAll(selector));

/** Folder that contains index.html, so links also work from inside admin/. */
export const ROOT = new URL("../../", import.meta.url).pathname;

export function escapeHtml(text) {
  return String(text ?? "").replace(/[&<>"']/g, (c) =>
    ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
}

/** Markup that is already safe to insert. */
class SafeHtml {
  constructor(value) { this.value = value; }
  toString() { return this.value; }
}
export const raw = (value) => new SafeHtml(String(value ?? ""));

function toHtml(value) {
  if (value instanceof SafeHtml) return value.value;
  if (Array.isArray(value)) return value.map(toHtml).join("");
  if (value === null || value === undefined || value === false) return "";
  return escapeHtml(value);
}

/** Template tag: html`<p>${userText}</p>` */
export function html(strings, ...values) {
  return new SafeHtml(strings.reduce((out, part, i) => out + part + (i < values.length ? toHtml(values[i]) : ""), ""));
}

export function render(element, content) {
  if (element) element.innerHTML = toHtml(content);
  return element;
}

/** Turns markup into one DOM element. */
export function fromHtml(content) {
  const template = document.createElement("template");
  template.innerHTML = toHtml(content).trim();
  return template.content.firstElementChild;
}

export function el(tag, attrs = {}, children = []) {
  const node = document.createElement(tag);
  for (const [key, value] of Object.entries(attrs)) {
    if (key === "text") node.textContent = value;
    else if (value !== false && value !== null && value !== undefined) node.setAttribute(key, value === true ? "" : value);
  }
  node.append(...[].concat(children));
  return node;
}

/** Lucide icon as inline SVG (data comes from assets/vendor/lucide.js). */
export function icon(name, size = 20, className = "") {
  const key = name.split("-").map((p) => p[0].toUpperCase() + p.slice(1)).join("");
  const nodes = window.lucide?.icons?.[key] || [];
  const body = nodes.map(([tag, attrs]) =>
    `<${tag} ${Object.entries(attrs).filter(([k]) => k !== "key").map(([k, v]) => `${k}="${v}"`).join(" ")}></${tag}>`).join("");
  return raw(`<svg class="icon ${className}" width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${body}</svg>`);
}

/** Link to a page, relative to the store root: page("cart.html") */
export const page = (path) => ROOT + path;

/** Image or file path coming from the API, such as assets/images/... */
export function asset(path) {
  if (!path) return ROOT + "assets/images/placeholders/product.svg";
  return /^(https?:|data:|\/)/.test(path) ? path : ROOT + path;
}

/** One listener on a container that handles events from matching children. */
export function delegate(root, type, selector, handler) {
  root.addEventListener(type, (event) => {
    const target = event.target.closest(selector);
    if (target && root.contains(target)) handler(event, target);
  });
}

export function debounce(fn, ms) {
  let timer;
  return (...args) => {
    clearTimeout(timer);
    timer = setTimeout(() => fn(...args), ms);
  };
}

export function downloadBlob(blob, filename) {
  const link = el("a", { href: URL.createObjectURL(blob), download: filename });
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(link.href), 1000);
}

export async function copyText(text) {
  try {
    await navigator.clipboard.writeText(text);
  } catch {
    const box = el("textarea");
    box.value = text;
    document.body.append(box);
    box.select();
    document.execCommand("copy");
    box.remove();
  }
}

// Broken images are replaced with the placeholder (same effect as an onerror handler).
document.addEventListener("error", (event) => {
  const img = event.target;
  if (img.tagName === "IMG" && !img.dataset.fallback) {
    img.dataset.fallback = "1";
    img.src = asset("assets/images/placeholders/product.svg");
  }
}, true);
