// Checkout step 2: payment (Section 5.9). Card and wallet numbers never leave the browser.
import { $, html, render, page, delegate } from "../core/dom.js";
import * as v from "../core/validators.js";
import { initHeader } from "../components/header.js";
import { cartApi } from "../api/cart.js";
import { ordersApi } from "../api/orders.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { field, checkbox, setupValidation, setLoading, formBanner } from "../components/forms.js";
import { steps, orderSummaryCard, readSaved, save, forget, CHECKOUT_ERROR_KEY } from "../components/checkoutParts.js";
import { toast } from "../components/toast.js";

const root = $("#payment");
const PROVIDER = { easypaisa: "Easypaisa", jazzcash: "JazzCash" };
const online = (m) => m.key in PROVIDER;
const DESCRIPTIONS = {
  cod: "Pay in cash when your order arrives.",
  easypaisa: "You will be redirected to the official Easypaisa page to pay securely. Your account number or PIN is never entered on Velora.",
  jazzcash: "You will be redirected to the official JazzCash page to pay securely. Your account number or PIN is never entered on Velora.",
  card_demo: "Simulated payment. No real charge is made.",
  wallet_demo: "Simulated wallet payment. No real charge is made."
};

const cardForm = () => html`<div class="pay-form" data-form-for="card_demo" hidden>
  <div class="banner banner-gold">Demo mode: card details are never stored or sent anywhere.</div>
  <div class="form-grid">${field({ name: "cardNumber", label: "Card number", required: true, placeholder: "0000 0000 0000 0000", className: "span-2" })}
    ${field({ name: "cardName", label: "Name on card", required: true, className: "span-2" })}
    ${field({ name: "cardExpiry", label: "Expiry (MM/YY)", required: true, placeholder: "MM/YY" })}
    ${field({ name: "cardCvv", label: "CVV", type: "password", required: true, placeholder: "123" })}</div></div>`;

const walletForm = () => html`<div class="pay-form" data-form-for="wallet_demo" hidden>
  <div class="row">${checkbox("wallet", "Easypaisa", true, "easypaisa", "radio")}${checkbox("wallet", "JazzCash", false, "jazzcash", "radio")}</div>
  ${field({ name: "walletNumber", label: "Mobile account number", type: "tel", required: true, placeholder: "03001234567" })}
  <p class="small muted">In a real store you would receive a payment prompt on this number.</p></div>`;

function draw({ cart, saved, methods }) {
  const { customer, address } = saved;
  const first = methods.find((m) => m.enabled !== false) || methods[0];
  render(root, html`<div data-error></div><div class="two-col"><form id="pay" class="stack" novalidate>
    <section class="card"><div class="row-between"><h3>Delivery</h3><a class="link" href="${page("checkout.html")}">Edit</a></div>
      <p style="margin:0"><strong>${customer.name}</strong><br>${customer.phone}<br>${address.line}, ${address.city} ${address.postalCode}</p></section>
    <fieldset class="panel-group"><legend class="field-label">Payment method</legend>${methods.map((m) => html`<div class="pay-option ${m === first ? "is-selected" : ""} ${m.enabled === false ? "is-disabled" : ""}" data-option="${m.key}" ${m.enabled === false ? 'aria-disabled="true"' : ""}>
      ${m.enabled === false
        ? html`<label class="check"><input type="radio" name="method" value="${m.key}" disabled><span><strong>${m.label}</strong><br><span class="small muted">${DESCRIPTIONS[m.key] || ""}</span><br><span class="pay-note" data-pay-note="${m.key}">${m.note || "Pending merchant configuration. Not available yet."}</span></span></label>`
        : checkbox("method", html`<strong>${m.label}</strong><br><span class="small muted">${DESCRIPTIONS[m.key] || ""}</span>${m.mode === "sandbox" ? html`<br><span class="pay-note" data-pay-note="${m.key}"><strong>SANDBOX:</strong> test payments only, no real money moves.</span>` : ""}`, m === first, m.key, "radio")}
      ${m.key === "card_demo" ? cardForm() : m.key === "wallet_demo" ? walletForm() : ""}</div>`)}</fieldset>
    <div class="field" data-field="terms"><label class="check"><input type="checkbox" name="terms" required><span>I agree to the <a class="link" href="${page("shipping-returns.html")}" target="_blank" rel="noopener">Shipping &amp; Returns</a> policy <span class="req">*</span></span></label></div>
    <div class="row-between"><a class="btn btn-ghost" href="${page("checkout.html")}">Back to Delivery</a><button type="submit" class="btn btn-gold btn-lg">Place Order</button></div>
  </form><aside class="card sticky-card">${orderSummaryCard(cart, first.label)}</aside></div>`);
  bind($("#pay"), saved, methods);
}

function bind(form, saved, methods) {
  const method = () => form.querySelector('[name="method"]:checked').value;
  const when = (key, test, message) => (x) => (method() !== key || test(x) ? "" : message);
  const validator = setupValidation(form, {
    cardNumber: when("card_demo", v.cardNumber, "Card number must be 16 digits."),
    cardName: when("card_demo", (x) => v.lengthBetween(x, 2, 60), "Enter the name on the card."),
    cardExpiry: when("card_demo", (x) => v.cardExpiry(x), "Use MM/YY with a date that has not passed."),
    cardCvv: when("card_demo", v.cvv, "CVV must be 3 digits."),
    walletNumber: when("wallet_demo", (x) => /^03\d{9}$/.test(v.cleanPhone(x)), "Enter an 11-digit mobile account number."),
    terms: (x) => (x ? "" : "Please accept the Shipping & Returns policy.")
  });
  const showForm = () => {
    form.querySelectorAll("[data-form-for]").forEach((n) => { n.hidden = n.dataset.formFor !== method(); });
    form.querySelectorAll("[data-option]").forEach((n) => n.classList.toggle("is-selected", n.dataset.option === method()));
    root.querySelector("[data-method]").textContent = methods.find((m) => m.key === method()).label;
  };
  delegate(form, "change", '[name="method"]', showForm);
  showForm();
  // Auto-spacing for the card number and expiry.
  form.addEventListener("input", (event) => {
    const input = event.target;
    if (input.name === "cardNumber") input.value = input.value.replace(/\D/g, "").slice(0, 16).replace(/(.{4})(?=.)/g, "$1 ");
    if (input.name === "cardExpiry" && event.inputType !== "deleteContentBackward") input.value = input.value.replace(/\D/g, "").slice(0, 4).replace(/^(\d{2})(\d)/, "$1/$2");
    if (input.name === "cardCvv") input.value = input.value.replace(/\D/g, "").slice(0, 3);
  });

  let busy = false;
  form.addEventListener("submit", async (event) => {
    event.preventDefault();
    if (busy || !validator.validate()) return;
    busy = true;
    const button = form.querySelector('[type="submit"]');
    setLoading(button, true);
    // Only the method (and wallet provider) is sent. Never card, CVV or wallet numbers.
    const chosen = methods.find((m) => m.key === method());
    const body = { customer: saved.customer, address: saved.address, paymentMethod: method() };
    if (method() === "wallet_demo") body.paymentProvider = form.querySelector('[name="wallet"]:checked').value;
    try {
      const { order, payment } = await ordersApi.create(body);
      form.reset();
      forget();
      if (payment?.redirectUrl) {
        // The customer pays on the provider's own page; the server verifies the result afterwards.
        button.textContent = `Redirecting to ${PROVIDER[order.paymentMethod] || chosen?.label || "the payment page"}…`;
        setLoading(button, true);
        location.href = payment.redirectUrl;
        return;
      }
      location.href = page(`confirmation.html?order=${encodeURIComponent(order.id)}`);
    } catch (error) {
      busy = false;
      setLoading(button, false);
      handleError(form, error);
    }
  });
}

function handleError(form, error) {
  if (error.code === "LOGIN_REQUIRED") return;
  if (error.code === "CART_EMPTY") { location.href = page("cart.html"); return; }
  if (error.code === "INSUFFICIENT_STOCK" || error.code === "OUT_OF_STOCK") {
    render(root.querySelector("[data-error]"), html`<div class="banner banner-danger" role="alert">Some items are no longer available <a class="btn btn-sm btn-outline-danger" href="${page("cart.html")}">Review cart</a></div>`);
    root.scrollIntoView({ behavior: "smooth" });
    return;
  }
  if (error.code === "VALIDATION_ERROR" && /^(customer|address)\./.test(error.field || "")) {
    save({ field: error.field, message: error.message }, CHECKOUT_ERROR_KEY);
    location.href = page("checkout.html");
    return;
  }
  formBanner(form, error.message);
  toast.error(error.message);
}

async function init() {
  const shell = initHeader({ requireLogin: true, hideTray: true });
  const saved = readSaved();
  if (!saved) { location.replace(page("checkout.html")); return; }
  const { config } = await shell;
  render($("#steps"), steps(2));
  loadInto(root, {
    skeleton: skeletons.fields(),
    errorTitle: "Couldn't load your bag",
    load: () => cartApi.get(),
    show(cart) {
      if (!cart.items.length) { location.replace(page("cart.html")); return; }
      // Online providers that are not configured stay visible but cannot be chosen; demo methods only when offered and on.
      const methods = (config.paymentMethods || []).filter((m) => !m.demo || m.enabled);
      draw({ cart, saved, methods: methods.some((m) => m.enabled !== false) ? methods : [{ key: "cod", label: "Cash on Delivery", enabled: true }, ...methods.filter((m) => m.key !== "cod")] });
    }
  });
}

init();
