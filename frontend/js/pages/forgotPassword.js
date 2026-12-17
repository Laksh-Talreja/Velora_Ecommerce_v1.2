// Customer: forgot / reset password.
import { html, page } from "../core/dom.js";
import { $ } from "../core/dom.js";
import * as v from "../core/validators.js";
import { initHeader } from "../components/header.js";
import { authApi } from "../api/auth.js";
import { mountResetFlow } from "../components/resetFlow.js";

mountResetFlow($("#auth"), {
  api: { forgot: authApi.forgot, reset: authApi.reset, resend: authApi.resendOtp },
  identity: { name: "email", label: "Email", type: "email", autocomplete: "email", validate: v.email, message: "Enter a valid email address." },
  loginHref: page("login.html"),
  header: html`<a class="logo" href="${page("index.html")}"><img src="${page("assets/logo/velora-logo.svg")}" alt="Velora" width="176" height="36"></a>`,
  intro: "Enter your account email and we'll send you a code to set a new password."
});
initHeader({ hideTray: true });
