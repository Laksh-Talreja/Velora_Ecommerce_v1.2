// Customer login (Section 5.14).
import { $, html, render, icon, page } from "../core/dom.js";
import * as v from "../core/validators.js";
import { initHeader } from "../components/header.js";
import { authApi } from "../api/auth.js";
import { field, handleForm } from "../components/forms.js";
import { authCard, finishLogin, redirectIfLoggedIn } from "../components/authForm.js";
import { showOtpStep } from "../components/otpStep.js";

async function init() {
  if (redirectIfLoggedIn()) return;
  const form = authCard($("#auth"), {
    title: "Welcome back", submit: "Log in", switchText: "New to Velora?", switchLabel: "Create an account", switchPage: "register.html",
    fields: html`${field({ name: "email", label: "Email", type: "email", required: true, autocomplete: "email" })}
      ${field({ name: "password", label: "Password", type: "password", required: true, autocomplete: "current-password" })}
      <p class="field-hint" style="text-align:right;margin:-8px 0 12px"><a class="link" href="${page("forgot-password.html")}" data-testid="forgot-link">Forgot password?</a></p>`
  });
  const above = form.querySelector("[data-above-button]");
  handleForm(form, {
    email: (x) => (v.email(x) ? "" : "Enter a valid email address."),
    password: (x) => (x ? "" : "Enter your password.")
  }, async (values) => {
    above.innerHTML = "";
    try {
      const data = await authApi.login({ email: values.email.trim(), password: values.password });
      if (data.otpRequired) showOtpStep($("#auth"), data);
      else await finishLogin(data, `Welcome back, ${data.customer.name.split(" ")[0]}`);
    } catch (error) {
      if (!["INVALID_CREDENTIALS", "TOO_MANY_ATTEMPTS"].includes(error.code)) throw error;
      render(above, html`<div class="banner banner-danger" role="alert">${icon("circle-alert", 18)} ${error.message}</div>`);
    }
  });
  await initHeader({ hideTray: true });
}

init();
