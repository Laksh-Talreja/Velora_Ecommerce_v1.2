// Store content editor (Section 6.11). Each section saves on its own.
import { $, html, icon, render, asset, page, delegate, debounce } from "../../core/dom.js";
import { maxLength, required, wholeNumber } from "../../core/validators.js";
import { percentsIn, withPercent, discountBody } from "../../components/promoSync.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin } from "../../components/adminSidebar.js";
import { loadInto, skeletons } from "../../components/skeleton.js";
import { field, checkbox, handleForm, updateCounters, showFieldError } from "../../components/forms.js";
import { toast } from "../../components/toast.js";
import { imageUploadButton, bindImageUpload } from "../../components/imageUpload.js";

const box = $("#page");
const text = (name, label, value, extra = {}) => field({ name, label, value: value ?? "", ...extra });
const need = (x) => (required(x) ? "" : "This field is required.");

const rowHtml = (row, faq) => html`<div class="card panel-section" data-row><div class="field"><label>${faq ? "Question" : "Heading"}<input class="input" data-heading value="${row.heading || ""}"></label></div>
  <div class="field"><label>${faq ? "Answer" : "Text"}<textarea class="textarea" data-text>${row.text || ""}</textarea></label></div>
  <div class="row"><button type="button" class="btn-icon" data-up aria-label="Move up" title="Move up">${icon("arrow-up", 18)}</button><button type="button" class="btn-icon" data-down aria-label="Move down" title="Move down">${icon("arrow-down", 18)}</button>
  <button type="button" class="btn btn-ghost danger btn-sm" data-remove>${icon("trash-2", 16)} Remove</button></div></div>`;

/** Heading + Text list used by About, Shipping & Returns and FAQ. */
function listSection(key, title, rows, faq = false) {
  return {
    key, title,
    body: html`<input type="hidden" name="sections"><div data-rows>${rows.map((r) => rowHtml(r, faq))}</div><div class="field"><button type="button" class="btn btn-outline btn-sm" data-add>${icon("plus", 16)} Add ${faq ? "question" : "row"}</button></div>`,
    bind(form) {
      const list = form.querySelector("[data-rows]");
      delegate(form, "click", "[data-add]", () => { list.insertAdjacentHTML("beforeend", String(rowHtml({}, faq))); list.lastElementChild.querySelector("input").focus(); });
      delegate(form, "click", "[data-remove]", (e, b) => b.closest("[data-row]").remove());
      delegate(form, "click", "[data-up]", (e, b) => { const row = b.closest("[data-row]"); if (row.previousElementSibling) list.insertBefore(row, row.previousElementSibling); b.focus(); });
      delegate(form, "click", "[data-down]", (e, b) => { const row = b.closest("[data-row]"); if (row.nextElementSibling) list.insertBefore(row.nextElementSibling, row); b.focus(); });
    },
    rules: (form) => ({ sections: () => ([...form.querySelectorAll("[data-heading], [data-text]")].every((n) => n.value.trim()) ? "" : "Fill in both fields on every row.") }),
    read: (values, form) => ({ sections: [...form.querySelectorAll("[data-row]")].map((r) => ({ heading: r.querySelector("[data-heading]").value.trim(), text: r.querySelector("[data-text]").value.trim() })) })
  };
}

function featuredSection(ids) {
  let chosen = [...ids];
  const draw = (form, items) => render(form.querySelector("[data-list]"), items.length ? items.map((p) =>
    html`<label class="check"><input type="checkbox" data-product="${p.id}" ${chosen.includes(p.id) ? "checked" : ""}><span>${p.name}</span></label>`) : html`<p class="muted">No products match.</p>`);
  return {
    key: "featured", title: "Featured products",
    body: html`<div class="field" data-field="featuredProductIds"><span class="field-label">Choose up to 8 products — they appear in the “Featured” tab on the home page</span>
      <input class="input" type="search" data-search placeholder="Search products" aria-label="Search products"><p class="small" data-count></p><input type="hidden" name="featuredProductIds"><div class="check-list" data-list></div></div>`,
    bind(form) {
      const count = () => { form.querySelector("[data-count]").textContent = `${chosen.length} of 8 selected`; };
      let sequence = 0;
      const find = async () => {
        const mine = ++sequence;
        try {
          const { items } = await adminApi.products.list({ q: form.querySelector("[data-search]").value.trim(), pageSize: 100, sort: "name_asc" });
          if (mine === sequence) draw(form, items);
        } catch (error) { toast.fromError(error); }
      };
      form.querySelector("[data-search]").addEventListener("input", debounce(find, 250));
      form.addEventListener("change", (e) => {
        const id = e.target.dataset.product;
        if (!id) return;
        if (e.target.checked && chosen.length >= 8) { e.target.checked = false; showFieldError(form, "featuredProductIds", "Choose up to 8 products."); return; }
        chosen = e.target.checked ? [...chosen, id] : chosen.filter((x) => x !== id);
        count();
      });
      count();
      find();
    },
    rules: () => ({}),
    read: () => ({ featuredProductIds: chosen })
  };
}

/** Promo banner: the number shown on the banner is the number the code really gives. */
function promoSection(p, codes, codeList) {
  const find = (code) => codes.find((d) => d.code === code);
  const start = find(p.code);
  return {
    key: "promo", title: "Promo banner",
    body: html`${text("title", "Title", p.title, { required: true })}${text("text", "Text", p.text)}${field({ name: "code", label: "Discount code", type: "select", value: p.code, options: codeList })}
      ${text("discountValue", "Discount customers get", start?.value, { hint: "Percent or PKR, depending on the code. Saving updates the code too." })}
      <div class="form-grid">${text("buttonLabel", "Button label", p.buttonLabel)}${text("link", "Button link", p.link)}</div>`,
    bind(form) {
      const { title, text: body, code, discountValue } = form.elements;
      const writeBanner = () => {
        if (find(code.value)?.type !== "percent" || !wholeNumber(discountValue.value, 1, 90)) return;
        title.value = withPercent(title.value, discountValue.value);
        body.value = withPercent(body.value, discountValue.value);
      };
      discountValue.addEventListener("input", writeBanner);
      // Typing "5%" in the title or text also sets the discount to 5.
      [title, body].forEach((input) => input.addEventListener("input", () => {
        const [typed] = percentsIn(input.value);
        if (!typed || find(code.value)?.type !== "percent") return;
        discountValue.value = typed;
        const other = input === title ? body : title;
        other.value = withPercent(other.value, typed);
      }));
      code.addEventListener("change", () => {
        const chosen = find(code.value);
        discountValue.value = chosen?.value ?? "";
        discountValue.disabled = !chosen;
        writeBanner();
      });
      discountValue.disabled = !start;
    },
    rules: (form) => {
      const percentProblem = (x, all) => {
        const found = percentsIn(x);
        if (!found.length) return "";
        const chosen = find(all.code);
        if (!chosen) return "Choose an active discount code, otherwise customers get no discount.";
        if (chosen.type !== "percent") return "This code gives a fixed amount, so remove the % from the banner.";
        return found.every((n) => n === all.discountValue) ? "" : `The banner must say ${all.discountValue}%, the same as the discount.`;
      };
      return {
        title: (x, all) => need(x) || percentProblem(x, all),
        text: percentProblem,
        discountValue: (x) => {
          const chosen = find(form.elements.code.value);
          if (!chosen) return "";
          if (chosen.type === "percent") return wholeNumber(x, 1, 90) ? "" : "Enter a percentage from 1 to 90.";
          return wholeNumber(x, 1) ? "" : "Enter an amount of at least PKR 1.";
        }
      };
    },
    async save({ discountValue, ...banner }) {
      const chosen = find(banner.code);
      if (chosen && Number(discountValue) !== chosen.value) {
        await adminApi.discounts.update(chosen.id, discountBody(chosen, Number(discountValue)));
        chosen.value = Number(discountValue);
      }
      await adminApi.content.save("promo", banner);
    }
  };
}


const slug = (name) => name.trim().toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");

/** "Shop by Category" tiles on the home page: image (upload or path), name, link, visibility, order. Saved together. */
function categoriesSection(items) {
  const row = (c) => html`<div class="card panel-section" data-cat="${c.id || ""}"><div class="form-grid">
      <div class="field"><label>Name<input class="input" data-name maxlength="30" value="${c.name || ""}"></label></div>
      <div class="field"><label>Link <span class="muted small">(optional)</span><input class="input" data-link placeholder="catalog.html?category=${c.id || "name"}" value="${c.link || ""}"></label></div>
      <div class="field span-2"><label>Image path<input class="input" data-image placeholder="assets/images/categories/example.jpg" value="${c.image || ""}"></label></div></div>
    ${imageUploadButton("Upload / replace image")}
    <div class="field"><img class="preview-img" data-preview src="${asset(c.image || "")}" alt="${c.name || "Category"} preview" style="max-width:180px"></div>
    <div class="row"><label class="check"><input type="checkbox" data-active ${c.active === false ? "" : "checked"}><span>Show on the home page and menu</span></label>
      <button type="button" class="btn-icon" data-up aria-label="Move up" title="Move up">${icon("arrow-up", 18)}</button><button type="button" class="btn-icon" data-down aria-label="Move down" title="Move down">${icon("arrow-down", 18)}</button></div></div>`;
  const wire = (el) => {
    const img = el.querySelector("[data-image]"), prev = el.querySelector("[data-preview]");
    bindImageUpload(el, img, prev);
    img.addEventListener("input", debounce(() => { delete prev.dataset.fallback; prev.src = asset(img.value.trim()); }, 300));
  };
  return {
    key: "categories", title: "Shop by Category",
    body: html`<p class="small muted">Each tile shows its image and name; clicking it opens its link, or the category's product list when the link is empty. Hiding a category keeps its products in the system.</p>
      <input type="hidden" name="sections"><div data-rows>${items.map(row)}</div>
      <div class="field"><button type="button" class="btn btn-outline btn-sm" data-add>${icon("plus", 16)} Add category</button></div>`,
    bind(form) {
      const list = form.querySelector("[data-rows]");
      [...list.children].forEach(wire);
      delegate(form, "click", "[data-add]", () => { list.insertAdjacentHTML("beforeend", String(row({}))); wire(list.lastElementChild); list.lastElementChild.querySelector("[data-name]").focus(); });
      delegate(form, "click", "[data-up]", (e, b) => { const r = b.closest("[data-cat]"); if (r.previousElementSibling) list.insertBefore(r, r.previousElementSibling); b.focus(); });
      delegate(form, "click", "[data-down]", (e, b) => { const r = b.closest("[data-cat]"); if (r.nextElementSibling) list.insertBefore(r.nextElementSibling, r); b.focus(); });
    },
    rules: (form) => ({ sections: () => {
      const rows = [...form.querySelectorAll("[data-cat]")], names = rows.map((r) => r.querySelector("[data-name]").value.trim().toLowerCase());
      if (names.some((n) => n.length < 2 || n.length > 30)) return "Every category needs a name of 2 to 30 characters.";
      if (new Set(names).size !== names.length) return "Two categories have the same name.";
      return "";
    } }),
    async save(values, form) {
      let order = 1;
      for (const r of form.querySelectorAll("[data-cat]")) {
        const body = { name: r.querySelector("[data-name]").value.trim(), image: r.querySelector("[data-image]").value.trim(), link: r.querySelector("[data-link]").value.trim(), active: r.querySelector("[data-active]").checked, order: order++ };
        if (r.dataset.cat) await adminApi.categories.update(r.dataset.cat, body);
        else { const made = await adminApi.categories.create({ name: body.name, image: body.image, link: body.link }); r.dataset.cat = made.category.id; await adminApi.categories.update(made.category.id, body); }
      }
    }
  };
}

/** Home page wording that used to be fixed: section headings and the four reassurance lines. Blank = the built-in wording. */
function homeTextSection(h) {
  return {
    key: "home", title: "Home page text",
    body: html`<p class="small muted">Leave a field empty to keep the built-in wording.</p><div class="form-grid">
      ${text("categoriesTitle", "Categories heading", h.categoriesTitle, { placeholder: "Shop by Category" })}${text("selectionTitle", "Products heading", h.selectionTitle, { placeholder: "Our Selection" })}
      ${text("trust1", "Reassurance line 1", h.trust1, { placeholder: "Free shipping over the free-shipping amount (Settings)" })}${text("trust2", "Reassurance line 2", h.trust2, { placeholder: "7-day easy returns" })}
      ${text("trust3", "Reassurance line 3", h.trust3, { placeholder: "Secure checkout" })}${text("trust4", "Reassurance line 4", h.trust4, { placeholder: "Authentic products" })}</div>`,
    rules: () => Object.fromEntries(["categoriesTitle", "selectionTitle", "trust1", "trust2", "trust3", "trust4"].map((k) => [k, (x) => (maxLength(x, 80) ? "" : "Keep it under 80 characters.")])),
    read: (values) => values
  };
}

function sections(c, codes) {
  const a = c.announcement, h = c.hero, p = c.promo, k = c.contact;
  const codeList = [["", "No code"], ...codes.map((d) => [d.code, d.code])];
  if (p.code && !codes.some((d) => d.code === p.code)) codeList.push([p.code, `${p.code} (not active)`]);
  const plain = (key, title, body, rules, extra = {}) => ({ key, title, body, rules: () => rules, read: (values) => values, ...extra });
  return [
    plain("announcement", "Announcement bar", html`${text("text", "Text", a.text, { counter: 100 })}<div class="field switch">${checkbox("enabled", "Show announcement", a.enabled)}</div>`,
      { text: (x) => (maxLength(x, 100) ? "" : "Keep it under 100 characters.") }),
    plain("hero", "Hero banner", html`<div class="form-grid">${text("eyebrow", "Eyebrow", h.eyebrow)}${text("title", "Title", h.title, { required: true })}${text("subtitle", "Subtitle", h.subtitle, { className: "span-2" })}
      ${text("primaryLabel", "Primary button label", h.primaryLabel)}${text("primaryLink", "Primary button link", h.primaryLink)}${text("secondaryLabel", "Secondary button label", h.secondaryLabel)}${text("secondaryLink", "Secondary button link", h.secondaryLink)}
      ${text("image", "Image path", h.image, { className: "span-2", hint: "Upload a picture below, or type the path of an image already on the site." })}</div>${imageUploadButton("Upload / replace banner image")}<div class="field"><img class="preview-img" data-preview src="${asset(h.image)}" alt="Hero preview"></div>`,
      { title: need }, { bind(form) { bindImageUpload(form, form.elements.image, form.querySelector("[data-preview]")); form.elements.image.addEventListener("input", debounce(() => { const img = form.querySelector("[data-preview]"); delete img.dataset.fallback; img.src = asset(form.elements.image.value.trim()); }, 300)); } }),
    promoSection(p, codes, codeList),
    categoriesSection(c.categories || []),
    homeTextSection(c.home || {}),
    featuredSection(c.featuredProductIds),
    listSection("about", "About", c.about),
    listSection("shipping-returns", "Shipping & Returns", c.shippingReturns),
    listSection("faq", "FAQ", c.faq, true),
    plain("contact", "Contact info", html`${text("address", "Address", k.address, { required: true })}<div class="form-grid">${text("phone", "Phone", k.phone, { required: true })}${text("email", "Email", k.email, { required: true })}</div>
      ${text("hours", "Opening hours", k.hours)}${text("instagram", "Instagram link", k.instagram)}${text("facebook", "Facebook link", k.facebook)}${text("tiktok", "TikTok link", k.tiktok)}`, { address: need, phone: need, email: need })
  ];
}

function draw({ content, codes }) {
  const list = sections(content, codes);
  render(box, html`<div class="narrow" style="margin-left:0">${list.map((s, i) => html`<div class="accordion-item">
    <button type="button" class="accordion-trigger" aria-expanded="${i === 0}" aria-controls="s-${s.key}">${s.title}${icon("chevron-down")}</button>
    <div class="accordion-panel" id="s-${s.key}" ${i ? "hidden" : ""}><form id="form-${s.key}" novalidate>${s.body}
      <div class="row"><button type="submit" class="btn btn-primary">Save</button><a class="btn btn-ghost" href="${page("index.html")}" target="_blank" rel="noopener">${icon("external-link", 16)} Preview store</a></div></form></div></div>`)}</div>`);
  list.forEach((s) => {
    const form = $(`#form-${s.key}`);
    s.bind?.(form);
    handleForm(form, s.rules(form), async (values) => {
      delete values[""];
      if (s.save) await s.save(values, form);
      else await adminApi.content.save(s.key, s.read(values, form));
      toast.success(`${s.title} saved`);
    });
    updateCounters(form);
  });
}

async function init() {
  await initAdmin({ title: "Store Content", active: "content" });
  delegate(box, "click", ".accordion-trigger", (e, b) => {
    const open = b.getAttribute("aria-expanded") !== "true";
    b.setAttribute("aria-expanded", String(open));
    document.getElementById(b.getAttribute("aria-controls")).hidden = !open;
  });
  loadInto(box, {
    skeleton: skeletons.rows(6),
    load: async () => {
      const [content, discounts, cats] = await Promise.all([adminApi.content.get(), adminApi.discounts.list(), adminApi.categories.list()]);
      content.categories = cats.items;
      return { content, codes: discounts.items.filter((d) => d.status === "active") };
    },
    show: draw
  });
}

init();
