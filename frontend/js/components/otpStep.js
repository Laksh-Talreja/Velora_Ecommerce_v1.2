// Second step of customer login and registration: enter the 6-digit code.
// The code is only ever delivered by email (or SMS) and is never shown on the page.
import { $, html, icon, render, page } from "../core/dom.js";
import { CONFIG } from "../config.js";
import { authApi } from "../api/auth.js";
import { countdown, mmss } from "../core/countdown.js";
import { field, handleForm, formBanner } from "./forms.js";
import { finishLogin } from "./authForm.js";
import { toast } from "./toast.js";

let stopResend = () => {};
let stopLock = () => {};

/** Turns an OTP error into a clear sentence (attempts left, expiry, lock-out). */
export function otpErrorMessage(error) {
  if (error.code === "OTP_EXPIRED") return "This code has expired. Please request a new one.";
  if (error.code === "TOO_MANY_ATTEMPTS" || error.code === "RATE_LIMITED") {
    return error.retryAfter ? `Too many attempts. Try again in ${mmss(error.retryAfter)}.` : error.message;
  }
  const left = error.details?.attemptsLeft;
  if (error.code === "OTP_INVALID" || error.code === "INVALID_OTP") {
    return Number.isFinite(left) ? `That code is incorrect. ${left} attempt${left === 1 ? "" : "s"} left.` : "That code is incorrect.";
  }
  return error.message;
}

export function showOtpStep(root, challenge, successMessage) {
  stopResend(); stopLock();
  const sms = challenge.channel === "sms";
  render(root, html`<a class="logo" href="${page("index.html")}"><img src="${page("assets/logo/velora-logo.svg")}" alt="Velora" width="176" height="36"></a>
    <h1 class="center">Verify it's you</h1>
    <p class="center">We sent a 6-digit code to your ${sms ? "phone" : "email"}<br><strong>${challenge.sentTo}</strong></p>
    <form id="otp-form" novalidate>${field({ name: "code", label: "Verification code", required: true, autocomplete: "one-time-code" })}
      <button type="submit" class="btn btn-gold btn-block btn-lg">Verify</button></form>
    <div class="stack center" style="margin-top:16px">
      <button type="button" class="btn btn-ghost" data-resend disabled>Resend code</button>
      ${CONFIG.SMS_OTP ? html`<button type="button" class="btn btn-ghost" data-switch>Send by ${sms ? "email" : "SMS"} instead</button>` : ""}
      <button type="button" class="btn btn-ghost" data-back>Start again</button></div>`);

  const form = $("#otp-form", root), resend = $("[data-resend]", root), submit = form.querySelector('[type="submit"]');
  form.code.inputMode = "numeric";
  form.code.maxLength = 6;
  form.code.focus();

  const startResend = (seconds) => {
    stopResend();
    stopResend = countdown(seconds, (left) => {
      resend.disabled = left > 0;
      resend.textContent = left > 0 ? `Resend code in ${left}s` : "Resend code";
    });
  };
  startResend(challenge.resendAfterSeconds ?? 30);

  // Keeps focus in the code box, so its error message doesn't vanish and move a button mid-click.
  resend.parentElement.addEventListener("mousedown", (event) => event.preventDefault());

  const lock = (error) => {
    stopLock();
    stopLock = countdown(error.retryAfter, (left) => {
      formBanner(form, left > 0 ? `Too many attempts. Try again in ${mmss(left)}.` : "");
      submit.disabled = left > 0;
    });
  };

  const again = async (channel) => {
    try {
      showOtpStep(root, await authApi.resendOtp({ challengeId: challenge.challengeId, channel }), successMessage);
      toast.success("A new code was sent");
    } catch (error) {
      if (error.code === "OTP_WAIT" && error.retryAfter) startResend(error.retryAfter);
      toast.error(otpErrorMessage(error));
    }
  };
  resend.addEventListener("click", () => again(challenge.channel));
  $("[data-switch]", root)?.addEventListener("click", () => again(sms ? "email" : "sms"));
  $("[data-back]", root).addEventListener("click", () => location.reload());

  handleForm(form, { code: (x) => (/^\d{6}$/.test(x.trim()) ? "" : "Enter the 6-digit code.") }, async (values) => {
    try {
      const data = await authApi.verifyOtp({ challengeId: challenge.challengeId, code: values.code.trim() });
      stopResend();
      await finishLogin(data, successMessage || `Welcome, ${data.customer.name.split(" ")[0]}`);
    } catch (error) {
      if (!["OTP_INVALID", "INVALID_OTP", "OTP_EXPIRED", "TOO_MANY_ATTEMPTS", "RATE_LIMITED"].includes(error.code)) throw error;
      const message = otpErrorMessage(error);
      error.message = message;
      if (error.retryAfter) setTimeout(() => lock(error), 0);
      else { error.field = "code"; }
      throw error;
    }
  });
}
