// Create a customer account (Section 5.14).
import { $, html, el, page } from "../core/dom.js";
import * as v from "../core/validators.js";
import { initHeader } from "../components/header.js";
import { authApi } from "../api/auth.js";
import { field, handleForm, showFieldError, focusField } from "../components/forms.js";
import { authCard, finishLogin, redirectIfLoggedIn } from "../components/authForm.js";
import { showOtpStep } from "../components/otpStep.js";

const HINT = "At least 8 characters with a letter and a number";

async function init() {
  if (redirectIfLoggedIn()) return;
  const form = authCard($("#auth"), {
    title: "Create your account", submit: "Create account", switchText: "Already have an account?", switchLabel: "Log in", switchPage: "login.html",
    fields: html`${field({ name: "name", label: "Full name", required: true, autocomplete: "name" })}
      ${field({ name: "email", label: "Email", type: "email", required: true, autocomplete: "email" })}
      ${field({ name: "phone", label: "Phone", type: "tel", required: true, placeholder: "03001234567", autocomplete: "tel" })}
      ${field({ name: "password", label: "Password", type: "password", required: true, hint: HINT, autocomplete: "new-password" })}
      ${field({ name: "confirm", label: "Confirm password", type: "password", required: true, autocomplete: "new-password" })}`
  });
  const hint = form.querySelector('[data-field="password"] .field-hint');
  form.password.addEventListener("input", () => hint.classList.toggle("ok", v.password(form.password.value)));
  handleForm(form, {
    name: (x) => (v.lengthBetween(x, 2, 60) ? "" : "Please enter your full name."),
    email: (x) => (v.email(x) ? "" : "Enter a valid email address."),
    phone: (x) => (/^03\d{9}$/.test(v.cleanPhone(x)) ? "" : "Enter a valid mobile number, like 0300 1234567."),
    password: (x) => (v.password(x) ? "" : "Use at least 8 characters with a letter and a number."),
    confirm: (x, all) => (x && x === all.password ? "" : "Passwords don't match.")
  }, async (values) => {
    try {
      // "confirm" is checked in the browser only and never sent.
      const data = await authApi.register({ name: values.name.trim(), email: values.email.trim(), phone: v.cleanPhone(values.phone), password: values.password });
      if (data.otpRequired) showOtpStep($("#auth"), data, "Account created");
      else await finishLogin(data, "Account created");
    } catch (error) {
      if (error.code !== "EMAIL_TAKEN") throw error;
      showFieldError(form, "email", "An account with this email already exists.");
      form.querySelector('[data-field="email"] .field-error').append(" ", el("a", { class: "link", href: page("login.html"), text: "Log in instead" }));
      focusField(form, "email");
    }
  });
  await initHeader({ hideTray: true });
}

init();
