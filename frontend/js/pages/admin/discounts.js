// Discount codes (Section 6.9).
import { $, html, icon, render, delegate } from "../../core/dom.js";
import { formatPKR, formatDate, titleCase } from "../../core/format.js";
import * as v from "../../core/validators.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin } from "../../components/adminSidebar.js";
import { createTable } from "../../components/adminTable.js";
import { openSidePanel } from "../../components/sidePanel.js";
import { confirmDialog } from "../../components/modal.js";
import { field, checkbox, setupValidation } from "../../components/forms.js";
import { toast } from "../../components/toast.js";
import { syncPromoText } from "../../components/promoSync.js";

let table;
const BADGE = { active: "badge-success", paused: "badge-low", expired: "badge-out" };
const amount = (d) => (d.type === "percent" ? `${d.value}%` : formatPKR(d.value));

function openForm(discount = null) {
  const d = discount || { type: "percent", appliesTo: { all: true, categories: [] } };
  openSidePanel({
    title: discount ? "Edit Code" : "Create Code", saveLabel: "Save",
    load: async () => (await adminApi.categories.list()).items,
    content: (categories) => html`${field({ name: "name", label: "Name", required: true, value: d.name || "" })}
      ${field({ name: "code", label: "Code", required: true, value: d.code || "", hint: "4–20 capital letters or numbers" })}
      <div class="form-grid">${field({ name: "type", label: "Type", type: "select", required: true, value: d.type, options: [["percent", "Percentage"], ["fixed", "Fixed amount"]] })}
      ${field({ name: "value", label: "Value", required: true, value: d.value ?? "" })}
      ${field({ name: "minOrder", label: "Minimum order (PKR)", value: d.minOrder || "" })}
      ${field({ name: "usageLimit", label: "Usage limit", value: d.usageLimit ?? "", hint: "Blank means unlimited" })}
      ${field({ name: "startDate", label: "Start date", type: "date", required: true, value: d.startDate || "" })}
      ${field({ name: "endDate", label: "End date", type: "date", required: true, value: d.endDate || "" })}</div>
      <div class="field" data-field="appliesTo"><span class="field-label">Applies to</span>
        ${checkbox("scope", "All products", d.appliesTo.all, "all", "radio")}${checkbox("scope", "Selected categories", !d.appliesTo.all, "some", "radio")}
        <input type="hidden" name="appliesTo"><div class="check-list" data-categories ${d.appliesTo.all ? "hidden" : ""}>${categories.map((c) =>
          html`<label class="check"><input type="checkbox" data-category="${c.id}" ${d.appliesTo.categories.includes(c.id) ? "checked" : ""}><span>${c.name}</span></label>`)}</div></div>`,
    onReady(form) {
      form.elements.code.addEventListener("input", (e) => { e.target.value = e.target.value.toUpperCase(); });
      form.addEventListener("change", () => { form.querySelector("[data-categories]").hidden = form.elements.scope.value === "all"; });
      return setupValidation(form, {
        name: (x) => (v.lengthBetween(x, 3, 40) ? "" : "Name must be 3 to 40 characters."),
        code: (x) => (v.slugCode(x) ? "" : "Use 4 to 20 capital letters or numbers."),
        value: (x, all) => (all.type === "percent" ? (v.wholeNumber(x, 1, 90) ? "" : "Percentage must be 1 to 90.") : v.wholeNumber(x, 1) ? "" : "Amount must be at least PKR 1."),
        minOrder: (x) => (!x.trim() || v.wholeNumber(x, 0) ? "" : "Enter a whole number."),
        usageLimit: (x) => (!x.trim() || v.wholeNumber(x, 1) ? "" : "Enter a whole number of at least 1."),
        startDate: (x) => (x ? "" : "Choose a start date."),
        endDate: (x, all) => (!x ? "Choose an end date." : v.dateOrder(all.startDate, x) ? "" : "End date can't be before the start date."),
        appliesTo: () => (form.elements.scope.value === "all" || form.querySelector("[data-category]:checked") ? "" : "Choose at least one category.")
      });
    },
    async onSave(form) {
      const el = form.elements, all = el.scope.value === "all";
      const body = {
        name: el.name.value.trim(), code: el.code.value.trim(), type: el.type.value, value: Number(el.value.value),
        minOrder: Number(el.minOrder.value || 0), startDate: el.startDate.value, endDate: el.endDate.value,
        usageLimit: el.usageLimit.value ? Number(el.usageLimit.value) : null,
        appliesTo: { all, categories: all ? [] : [...form.querySelectorAll("[data-category]:checked")].map((n) => n.dataset.category) },
        active: discount ? discount.status !== "paused" : true
      };
      if (discount) {
        await adminApi.discounts.update(discount.id, body);
        await syncPromoText(discount.code, body);
      }
      else await adminApi.discounts.create(body);
      toast.success("Discount saved");
      table.reload();
    }
  });
}

async function act(name, d) {
  try {
    if (name === "edit") openForm(d);
    else if (name === "toggle") {
      const { discount } = await adminApi.discounts.toggle(d.id);
      toast.success(discount.status === "paused" ? "Code paused" : "Code activated");
      table.reload();
    } else if (await confirmDialog({ title: "Delete discount?", message: `Delete code ${d.code}?`, confirmLabel: "Delete", danger: true })) {
      await adminApi.discounts.delete(d.id);
      toast.success(`${d.code} deleted`);
      table.reload();
    }
  } catch (error) { toast.fromError(error); }
}

async function init() {
  await initAdmin({ title: "Discounts", active: "discounts" });
  render($("#page"), html`<div class="admin-actions"><button type="button" class="btn btn-gold push" data-create>${icon("plus", 18)} Create Code</button></div><div id="table"></div>`);
  table = createTable($("#table"), {
    columns: [
      { label: "Name", render: (d) => html`<strong>${d.name}</strong>` },
      { label: "Code", render: (d) => d.code },
      { label: "Discount", className: "nowrap", render: amount },
      { label: "Minimum order", className: "hide-mobile nowrap", render: (d) => (d.minOrder ? formatPKR(d.minOrder) : "—") },
      { label: "Valid dates", className: "hide-mobile nowrap", render: (d) => `${formatDate(d.startDate)} – ${formatDate(d.endDate)}` },
      { label: "Used / Limit", className: "hide-mobile", render: (d) => `${d.usedCount} / ${d.usageLimit ?? "∞"}` },
      { label: "Status", render: (d) => html`<span class="badge ${BADGE[d.status]}">${titleCase(d.status)}</span>` }
    ],
    load: async () => ({ items: (await adminApi.discounts.list()).items, page: 1, totalPages: 1 }),
    actions: (d) => [{ name: "edit", label: "Edit", icon: "pencil" }, { name: "toggle", label: d.status === "paused" ? "Activate" : "Pause", icon: d.status === "paused" ? "play" : "pause" }, { name: "delete", label: "Delete", icon: "trash-2", danger: true }],
    onAction: act,
    empty: () => ({ icon: "ticket-percent", title: "No discount codes yet", level: 3, action: { label: "Create Code", name: "create", variant: "btn-gold" } })
  });
  delegate($("#page"), "click", "[data-create], [data-action='create']", () => openForm());
}

init();
