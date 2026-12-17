// Categories tab on the Products page (Section 6.5). Categories are never deleted.
import { html, icon, render, asset, delegate } from "../core/dom.js";
import * as v from "../core/validators.js";
import { adminApi } from "../api/admin.js";
import { loadInto, skeletons } from "./skeleton.js";
import { openModal, confirmDialog } from "./modal.js";
import { field, handleForm } from "./forms.js";
import { toast } from "./toast.js";
import { imageUploadButton, bindImageUpload } from "./imageUpload.js";

const slugify = (name) => name.trim().toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");

export function mountCategories(root) {
  let items = [];
  render(root, html`<div class="admin-actions"><button type="button" class="btn btn-gold push" data-new>${icon("plus", 18)} Add Category</button></div><div data-list></div>`);
  const list = root.querySelector("[data-list]");

  const draw = () => render(list, html`<div class="table-wrap"><table class="table"><thead><tr><th>Name</th><th class="hide-mobile">ID</th><th>Products</th><th>Position</th><th>Active</th><th>Actions</th></tr></thead>
    <tbody>${items.map((c, i) => html`<tr><td><div class="cell-product" style="min-width:0"><img class="thumb hide-mobile" src="${asset(c.image)}" alt=""><strong>${c.name}</strong></div></td>
      <td class="hide-mobile">${c.id}</td><td>${c.productCount}</td><td>${i + 1}</td>
      <td><label class="check switch"><input type="checkbox" data-active="${i}" ${c.active ? "checked" : ""} aria-label="${c.name} active"></label></td>
      <td class="nowrap"><button type="button" class="btn-icon" data-rename="${i}" title="Rename" aria-label="Rename ${c.name}">${icon("pencil", 18)}</button>
        <button type="button" class="btn-icon" data-move="${i}" data-by="-1" title="Move up" aria-label="Move ${c.name} up" ${i === 0 ? "disabled" : ""}>${icon("arrow-up", 18)}</button>
        <button type="button" class="btn-icon" data-move="${i}" data-by="1" title="Move down" aria-label="Move ${c.name} down" ${i === items.length - 1 ? "disabled" : ""}>${icon("arrow-down", 18)}</button></td></tr>`)}</tbody></table></div>`);

  const load = () => loadInto(list, { skeleton: skeletons.rows(4), load: () => adminApi.categories.list(), show: (data) => { items = data.items; draw(); } });
  const body = (c, changes) => ({ name: c.name, image: c.image, link: c.link || "", active: c.active, order: c.order, ...changes });

  function edit(category) {
    const modal = openModal({
      title: category ? "Rename category" : "Add Category",
      content: html`<form novalidate>${field({ name: "name", label: "Name", required: true, value: category?.name || "" })}
        ${field({ name: "slug", label: "ID (slug)", value: category?.id || "", readonly: true, hint: "Created from the name" })}
        ${field({ name: "image", label: "Image path", value: category?.image || "", placeholder: "assets/images/categories/watches.jpg" })}
        ${imageUploadButton("Upload / replace image")}<div class="field"><img class="preview-img" data-preview src="${asset(category?.image || "")}" alt="" style="max-width:160px"></div>
        ${field({ name: "link", label: "Link (optional)", value: category?.link || "", placeholder: "catalog.html?category=watches", hint: "Empty = this category's product list" })}
        <div class="modal-actions"><button type="button" class="btn btn-ghost" data-close>Cancel</button><button type="submit" class="btn btn-primary">Save</button></div></form>`
    });
    const form = modal.element.querySelector("form");
    bindImageUpload(form, form.elements.image, form.querySelector("[data-preview]"));
    if (!category) form.elements.name.addEventListener("input", () => { form.elements.slug.value = slugify(form.elements.name.value); });
    handleForm(form, { name: (x) => (v.lengthBetween(x, 2, 30) ? "" : "Name must be 2 to 30 characters.") }, async (values) => {
      const data = { name: values.name.trim(), image: values.image.trim(), link: values.link.trim() };
      if (category) await adminApi.categories.update(category.id, body(category, data));
      else await adminApi.categories.create(data);
      modal.close();
      toast.success("Category saved");
      load();
    });
    form.elements.name.focus();
  }

  delegate(root, "click", "[data-new]", () => edit(null));
  delegate(root, "click", "[data-rename]", (e, b) => edit(items[b.dataset.rename]));
  delegate(root, "click", "[data-move]", async (e, b) => {
    const from = Number(b.dataset.move), to = from + Number(b.dataset.by);
    const a = items[from], c = items[to];
    b.disabled = true;
    try {
      await adminApi.categories.update(a.id, body(a, { order: to + 1 }));
      await adminApi.categories.update(c.id, body(c, { order: from + 1 }));
      toast.success("Category order saved");
    } catch (error) { toast.fromError(error); }
    load();
  });
  delegate(root, "change", "[data-active]", async (e, box) => {
    const c = items[box.dataset.active];
    if (!box.checked && !(await confirmDialog({ title: "Hide category?", message: `Hide ${c.name} from the store menu? Its products stay in the system.`, confirmLabel: "Hide", danger: true }))) {
      box.checked = true;
      return;
    }
    try {
      await adminApi.categories.update(c.id, body(c, { active: box.checked }));
      toast.success("Category saved");
    } catch (error) { toast.fromError(error); }
    load();
  });
  load();
}
