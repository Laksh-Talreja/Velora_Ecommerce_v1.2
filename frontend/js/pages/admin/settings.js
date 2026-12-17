// Settings (Section 6.14). Each card saves only its own group.
import { $, html, render } from "../../core/dom.js";
import * as v from "../../core/validators.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin } from "../../components/adminSidebar.js";
import { loadInto, skeletons } from "../../components/skeleton.js";
import { field, checkbox, handleForm, showFieldError } from "../../components/forms.js";
import { toast } from "../../components/toast.js";
import { securityCard, bindSecurity } from "../../components/accountSecurity.js";

const box = $("#page");
const input = (name, label, value, extra = {}) => field({ name, label, value: value ?? "", ...extra });
const need = (x) => (v.required(x) ? "" : "This field is required.");
const whole = (min, max) => (x) => (v.wholeNumber(x, min, max) ? "" : `Enter a whole number${max ? ` from ${min} to ${max}` : ` of at least ${min}`}.`);

function cards(s) {
  const st = s.store, sh = s.shipping, an = s.analytics;
  return [
    { key: "store", title: "Store profile",
      body: html`${input("store.name", "Store name", st.name, { required: true })}${input("logoPath", "Logo path", st.logoPath)}${input("email", "Email", st.email, { hint: "Shown to customers as a mailto: link. Leave empty to hide." })}
        ${input("phone", "Phone", st.phone, { hint: "Shown as a tap-to-call link. Leave empty to hide." })}
        ${input("whatsapp", "WhatsApp", st.whatsapp, { hint: "Customers can open a WhatsApp chat with this number. Leave empty to hide." })}${input("address", "Address", st.address)}${input("hours", "Opening hours", st.hours)}${input("currency", "Currency", "PKR", { readonly: true })}`,
      rules: {
        "store.name": need,
        email: (x) => (!x.trim() || v.email(x) ? "" : "Enter a valid email address."),
        phone: (x) => (!x.trim() || /^\+?[0-9 ()-]{7,20}$/.test(x.trim()) ? "" : "Enter a phone number such as 0300 1234567 or +92 300 1234567."),
        whatsapp: (x) => (!x.trim() || /^\+?[0-9 ()-]{10,20}$/.test(x.trim()) ? "" : "Enter a WhatsApp number such as 03001234567 or +923001234567.")
      },
      read: (x) => ({ name: x["store.name"].trim(), logoPath: x.logoPath.trim(), email: x.email.trim(), phone: x.phone.trim(), whatsapp: x.whatsapp.trim(), address: x.address.trim(), hours: x.hours.trim(), currency: "PKR" }) },
    { key: "shipping", title: "Shipping",
      body: html`${input("shippingFee", "Flat delivery fee (PKR)", sh.shippingFee, { required: true })}${input("freeShippingThreshold", "Free-shipping threshold (PKR)", sh.freeShippingThreshold, { required: true })}${input("estimatedDelivery", "Estimated delivery text", sh.estimatedDelivery, { required: true })}`,
      rules: { shippingFee: whole(0), freeShippingThreshold: whole(0), estimatedDelivery: need },
      read: (x) => ({ shippingFee: Number(x.shippingFee), freeShippingThreshold: Number(x.freeShippingThreshold), estimatedDelivery: x.estimatedDelivery.trim() }) },
    { key: "inventory", title: "Inventory",
      body: input("lowStockThreshold", "Low-stock threshold", s.inventory.lowStockThreshold, { required: true, hint: "Default 5" }),
      rules: { lowStockThreshold: whole(0) }, read: (x) => ({ lowStockThreshold: Number(x.lowStockThreshold) }) },
    { key: "payments", title: "Payment methods",
      body: html`<div class="field switch" data-field="payments"><input type="hidden" name="payments">${s.payments.map((p) => html`<div class="pay-setting" data-pay="${p.key}">${paymentToggle(p)}<div class="small ${p.configured || p.demo || p.key === "cod" ? "muted" : "danger-text"}" data-pay-status="${p.key}">${paymentStatus(p)}</div></div>`)}</div>
        <p class="small muted">Online payments are verified with the provider before an order is marked paid. See README_PAYMENTS.md for the credentials each provider needs.</p>`,
      rules: {}, read: (x) => s.payments.map((p) => ({ key: p.key, label: p.label, enabled: canToggle(p) ? !!x[`pay.${p.key}`] : false })),
      validate: (list) => (list.some((p) => p.enabled) ? "" : "At least one payment method must stay on.") },
    { key: "analytics", title: "Analytics",
      body: html`<p class="field-label">Recommendation weights</p><div class="form-grid">${input("view", "Views", an.weights.view)}${input("cartAdd", "Cart adds", an.weights.cartAdd)}${input("purchase", "Purchases", an.weights.purchase)}
        ${input("highViewsMin", "High-views minimum", an.highViewsMin)}${input("lowConversionPct", "Low-conversion limit %", an.lowConversionPct)}${input("abandonedMinutes", "Abandoned cart after (minutes)", an.abandonedMinutes)}</div>`,
      rules: { view: whole(0), cartAdd: whole(0), purchase: whole(0), highViewsMin: whole(1), lowConversionPct: whole(1, 100), abandonedMinutes: whole(1) },
      read: (x) => ({ weights: { view: Number(x.view), cartAdd: Number(x.cartAdd), purchase: Number(x.purchase) }, highViewsMin: Number(x.highViewsMin), lowConversionPct: Number(x.lowConversionPct), abandonedMinutes: Number(x.abandonedMinutes) }) }
  ];
}

/** Online providers can only be switched on when their credentials are configured on the server. */
const canToggle = (p) => p.key === "cod" || p.demo || p.configured !== false;
const paymentToggle = (p) => (canToggle(p)
  ? checkbox(`pay.${p.key}`, p.label, p.enabled)
  : html`<label class="check"><input type="checkbox" name="pay.${p.key}" disabled><span>${p.label}</span></label>`);
function paymentStatus(p) {
  if (p.demo) return "Demo – no real money";
  if (p.key === "cod") return "Ready";
  if (p.configured === false) return p.note || "Pending merchant configuration — see README_PAYMENTS.md";
  return p.mode === "live" ? "Ready (live)" : "Ready (sandbox)";
}

const backup = html`<section class="card"><h3>Backup</h3>
  <div class="row-between"><button type="button" class="btn btn-outline" disabled>Backup and restore</button><span class="badge badge-out">Coming soon</span></div></section>`;

function draw({ settings, admin }) {
  const list = cards(settings);
  render(box, html`<div class="grid grid-2">${list.map((c) => html`<section class="card"><h3>${c.title}</h3><form id="form-${c.key}" novalidate>${c.body}<button type="submit" class="btn btn-primary">Save</button></form></section>`)}${securityCard(admin.username)}${backup}</div>`);
  bindSecurity($("#form-account"));
  list.forEach((c) => {
    const form = $(`#form-${c.key}`);
    handleForm(form, c.rules, async (values) => {
      const group = c.read(values);
      const problem = c.validate?.(group);
      if (problem) { showFieldError(form, c.key, problem); return; }
      await adminApi.settings.save({ [c.key]: group });
      toast.success(`${c.title} saved`);
    });
  });
}

async function init() {
  await initAdmin({ title: "Settings", active: "settings" });
  loadInto(box, { skeleton: skeletons.rows(6), load: async () => {
    const [settings, { admin }] = await Promise.all([adminApi.settings.get(), adminApi.me()]);
    return { settings, admin };
  }, show: draw });
}

init();
