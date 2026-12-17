// Store owner: forgot / reset password.
import { html, page, $ } from "../../core/dom.js";
import { required } from "../../core/validators.js";
import { adminApi } from "../../api/admin.js";
import { mountResetFlow } from "../../components/resetFlow.js";

mountResetFlow($("#login-card"), {
  api: { forgot: adminApi.forgot, reset: adminApi.reset, resend: adminApi.otpResend },
  identity: { name: "username", label: "Username", type: "text", autocomplete: "username", validate: required, message: "Enter your username." },
  loginHref: page("admin/login.html"),
  header: html`<div class="logo"><img src="${page("assets/logo/velora-logo-light.svg")}" alt="Velora" width="176" height="36"></div>`,
  intro: "Enter your owner username. A code will be emailed to the owner email on file."
});
