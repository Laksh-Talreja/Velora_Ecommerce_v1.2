// Checkout step 1: delivery details (Section 5.8).
import { $, html, render, page } from "../core/dom.js";
import { CITIES } from "../core/format.js";
import * as v from "../core/validators.js";
import { initHeader } from "../components/header.js";
import { cartApi } from "../api/cart.js";
import { authApi } from "../api/auth.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { field, handleForm, showFieldError, focusField, updateCounters } from "../components/forms.js";
import { steps, orderSummaryCard, readSaved, save, forget, CHECKOUT_ERROR_KEY } from "../components/checkoutParts.js";

const root = $("#checkout");

const RULES = {
  "customer.name": (x) => (v.lengthBetween(x, 2, 60) ? "" : "Please enter your full name."),
  "customer.phone": (x) => (v.pkPhone(x) ? "" : "Enter a valid mobile number, like 0300 1234567."),
  "customer.email": (x) => (v.email(x) ? "" : "Enter a valid email address."),
  "address.city": (x) => (v.required(x) ? "" : "Please enter your city."),
  "address.postalCode": (x) => (v.postalCode(x) ? "" : "Postal code must be 5 digits."),
  "address.line": (x) => (v.lengthBetween(x, 10, 200) ? "" : "Please enter your full delivery address."),
  "address.note": (x) => (v.maxLength(x, 200) ? "" : "Note is too long.")
};

function draw({ cart, customer }) {
  if (!cart.items.length) { location.replace(page("cart.html")); return; }
  const saved = readSaved() || {};
  const who = { ...customer, ...saved.customer, email: customer.email }, where = saved.address || {};
  render(root, html`${cart.hasIssues ? html`<div class="banner banner-danger" role="alert">Some items in your bag have a stock problem. <a class="link" href="${page("cart.html")}">Review your cart</a></div>` : ""}
    <div class="two-col"><form class="card" id="delivery" novalidate><div class="form-grid">
      ${field({ name: "customer.name", label: "Full name", required: true, value: who.name || "", autocomplete: "name" })}
      ${field({ name: "customer.phone", label: "Phone", type: "tel", required: true, value: who.phone || "", placeholder: "0300 1234567", autocomplete: "tel" })}
      ${field({ name: "customer.email", label: "Email", type: "email", required: true, value: who.email, readonly: true, hint: "From your account", className: "span-2" })}
      ${field({ name: "address.city", label: "City", required: true, value: where.city || "" })}
      ${field({ name: "address.postalCode", label: "Postal code (optional)", value: where.postalCode || "" })}
      ${field({ name: "address.line", label: "Address", type: "textarea", required: true, value: where.line || "", className: "span-2" })}
      ${field({ name: "address.note", label: "Delivery note (optional)", type: "textarea", value: where.note || "", counter: 200, className: "span-2" })}
      </div><datalist id="cities">${CITIES.map((c) => html`<option value="${c}"></option>`)}</datalist>
      <div class="row-between"><a class="btn btn-ghost" href="${page("cart.html")}">Back to Cart</a><button type="submit" class="btn btn-gold btn-lg" ${cart.hasIssues ? "disabled" : ""}>Continue to Payment</button></div>
    </form><aside class="card sticky-card">${orderSummaryCard(cart)}</aside></div>`);
  const form = $("#delivery");
  form.elements["address.city"].setAttribute("list", "cities");
  handleForm(form, RULES, async (values) => {
    const trim = (key) => values[key].trim();
    save({
      customer: { name: trim("customer.name"), phone: v.cleanPhone(values["customer.phone"]), email: trim("customer.email") },
      address: { line: trim("address.line"), city: trim("address.city"), postalCode: trim("address.postalCode"), note: trim("address.note") }
    });
    location.href = page("payment.html");
  });
  updateCounters(form);
  // A field the backend rejected on the payment step is highlighted here.
  const rejected = readSaved(CHECKOUT_ERROR_KEY);
  if (rejected) {
    forget(CHECKOUT_ERROR_KEY);
    showFieldError(form, rejected.field, rejected.message);
    focusField(form, rejected.field);
  }
}

async function init() {
  await initHeader({ requireLogin: true, hideTray: true });
  render($("#steps"), steps(1));
  loadInto(root, {
    skeleton: skeletons.fields(),
    errorTitle: "Couldn't load your bag",
    load: async () => {
      const [cart, me] = await Promise.all([cartApi.get(), authApi.me()]);
      return { cart, customer: me.customer };
    },
    show: draw
  });
}

init();
