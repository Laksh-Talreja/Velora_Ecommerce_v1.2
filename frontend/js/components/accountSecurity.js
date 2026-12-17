// Settings card where the store owner changes the dashboard username, password or email.
// Every change must be confirmed with a code sent to the CURRENT owner email.
import { $, html, render, page } from "../core/dom.js";
import { clearAdminToken } from "../core/session.js";
import * as v from "../core/validators.js";
import { adminApi } from "../api/admin.js";
import { countdown, mmss } from "../core/countdown.js";
import { field, handleForm } from "./forms.js";
import { toast } from "./toast.js";

export const securityCard = (username) => html`<section class="card" id="security"><h3>Owner login</h3>
  <p class="small muted">Change the username, email or password used to open this dashboard. We email a confirmation code to your current owner email first. You will sign in again afterwards.</p>
  <form id="form-account" novalidate>${field({ name: "username", label: "Username", required: true, value: username, autocomplete: "username" })}
    ${field({ name: "email", label: "New owner email (optional)", type: "email", hint: "Leave empty to keep the current email.", autocomplete: "email" })}
    ${field({ name: "currentPassword", label: "Current password", type: "password", required: true, autocomplete: "current-password" })}
    ${field({ name: "newPassword", label: "New password (optional)", type: "password", hint: "At least 8 characters with a letter and a number", autocomplete: "new-password" })}
    ${field({ name: "confirm", label: "Confirm new password", type: "password", autocomplete: "new-password" })}
    <button type="submit" class="btn btn-primary">Send confirmation code</button></form>
  <div id="account-otp" hidden></div></section>`;

const done = () => {
  clearAdminToken();
  try { sessionStorage.setItem("velora_admin_flash", "Owner login changed. Sign in with your new details."); } catch { /* ignore */ }
  location.replace(page("admin/login.html"));
};

export function bindSecurity(form) {
  const box = $("#account-otp");
  let stop = () => {};

  const otpStep = (challenge) => {
    stop();
    form.hidden = true;
    box.hidden = false;
    render(box, html`<p>Enter the 6-digit code we sent to <strong>${challenge.sentTo || "your current owner email"}</strong>.</p>
      <form id="form-account-otp" novalidate>${field({ name: "code", label: "Confirmation code", required: true, autocomplete: "one-time-code" })}
        <button type="submit" class="btn btn-primary">Confirm change</button>
        <button type="button" class="btn btn-ghost" data-resend disabled>Resend code</button>
        <button type="button" class="btn btn-ghost" data-cancel>Cancel</button></form>`);
    const otp = $("#form-account-otp", box), resend = $("[data-resend]", box);
    otp.code.inputMode = "numeric";
    otp.code.maxLength = 6;
    otp.code.focus();
    const startResend = (seconds) => {
      stop();
      stop = countdown(seconds, (left) => {
        resend.disabled = left > 0;
        resend.textContent = left > 0 ? `Resend code in ${left}s` : "Resend code";
      });
    };
    startResend(challenge.resendAfterSeconds ?? 30);
    $("[data-cancel]", box).addEventListener("click", () => { stop(); box.hidden = true; form.hidden = false; });
    resend.addEventListener("click", async () => {
      try {
        const next = await adminApi.otpResend({ challengeId: challenge.challengeId });
        startResend(next.resendAfterSeconds ?? 30);
        toast.success("A new code was sent");
      } catch (error) {
        if (error.code === "OTP_WAIT" && error.retryAfter) startResend(error.retryAfter);
        toast.error(error.message);
      }
    });
    handleForm(otp, { code: (x) => (/^\d{6}$/.test(x.trim()) ? "" : "Enter the 6-digit code.") }, async (values) => {
      try {
        await adminApi.changeAccount({ challengeId: challenge.challengeId, code: values.code.trim() });
      } catch (error) {
        if (error.code === "OTP_EXPIRED") error.message = "This code has expired. Press Resend code or Cancel and start again.";
        else if (error.retryAfter) error.message = `Too many attempts. Try again in ${mmss(error.retryAfter)}.`;
        else if ((error.code === "OTP_INVALID" || error.code === "INVALID_OTP") && Number.isFinite(error.details?.attemptsLeft)) {
          error.message = `That code is incorrect. ${error.details.attemptsLeft} attempts left.`;
        }
        if (error.code === "OTP_INVALID" || error.code === "INVALID_OTP") error.field = "code";
        throw error;
      }
      stop();
      done();
    });
  };

  handleForm(form, {
    username: (x) => (/^[A-Za-z0-9._-]{4,20}$/.test(x.trim()) ? "" : "Use 4 to 20 letters, numbers, dots, dashes or underscores."),
    email: (x) => (!x.trim() || v.email(x) ? "" : "Enter a valid email address."),
    currentPassword: (x) => (x ? "" : "Enter your current password."),
    newPassword: (x) => (!x || /^(?=.*[A-Za-z])(?=.*\d).{8,}$/.test(x) ? "" : "Use at least 8 characters with a letter and a number."),
    confirm: (x, all) => (x === (all.newPassword || "") ? "" : "Passwords don't match.")
  }, async (values) => {
    const body = { username: values.username.trim(), currentPassword: values.currentPassword };
    if (values.newPassword) body.newPassword = values.newPassword;
    if (values.email.trim()) body.email = values.email.trim();
    const data = await adminApi.changeAccount(body);
    if (data.challengeId) otpStep(data);
    else done();
  });
}
