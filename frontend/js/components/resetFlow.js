// Forgot / reset password flow shared by customers and the store owner.
// Step 1: identify the account. Step 2: enter the emailed code and a new password.
import { $, html, render } from "../core/dom.js";
import * as v from "../core/validators.js";
import { field, handleForm, formBanner } from "./forms.js";
import { countdown, mmss } from "../core/countdown.js";
import { toast } from "./toast.js";

/**
 * options: { api: {forgot, reset, resend}, identity: {name,label,type,autocomplete,validate,message},
 *            loginHref, header (html), intro }
 */
export function mountResetFlow(root, options) {
  const { api, identity, loginHref, header = "", intro } = options;
  let stop = () => {};
  const back = html`<p class="center" style="margin-top:20px"><a class="link" href="${loginHref}">← Back to log in</a></p>`;

  const stepOne = () => {
    stop();
    render(root, html`${header}<h1 class="center" style="font-size:1.5rem">Forgot your password?</h1>
      <p class="center muted">${intro}</p>
      <form id="forgot-form" novalidate>${field({ name: identity.name, label: identity.label, type: identity.type, required: true, autocomplete: identity.autocomplete })}
        <button type="submit" class="btn btn-gold btn-block btn-lg">Send reset code</button></form>${back}`);
    const form = $("#forgot-form", root);
    form[identity.name].focus();
    handleForm(form, { [identity.name]: (x) => (identity.validate(x) ? "" : identity.message) }, async (values) => {
      const challenge = await api.forgot({ [identity.name]: values[identity.name].trim() });
      stepTwo(challenge, values[identity.name].trim());
    });
  };

  const stepTwo = (challenge, who) => {
    stop();
    render(root, html`${header}<h1 class="center" style="font-size:1.5rem">Enter your code</h1>
      <p class="center muted">If an account matches, we emailed a 6-digit code${challenge.sentTo ? html` to <strong>${challenge.sentTo}</strong>` : ""}. It expires in 5 minutes.</p>
      <form id="reset-form" novalidate>
        ${field({ name: "code", label: "Verification code", required: true, autocomplete: "one-time-code" })}
        ${field({ name: "newPassword", label: "New password", type: "password", required: true, hint: "At least 8 characters with a letter and a number.", autocomplete: "new-password" })}
        ${field({ name: "confirm", label: "Confirm new password", type: "password", required: true, autocomplete: "new-password" })}
        <button type="submit" class="btn btn-gold btn-block btn-lg">Reset password</button></form>
      <div class="stack center" style="margin-top:16px">
        <button type="button" class="btn btn-ghost" data-resend disabled>Resend code</button>
        <button type="button" class="btn btn-ghost" data-restart>Use a different ${identity.label.toLowerCase()}</button></div>${back}`);
    const form = $("#reset-form", root), resend = $("[data-resend]", root), submit = form.querySelector('[type="submit"]');
    form.code.inputMode = "numeric";
    form.code.maxLength = 6;
    form.code.focus();

    const startResend = (seconds) => {
      stop();
      stop = countdown(seconds, (left) => {
        resend.disabled = left > 0;
        resend.textContent = left > 0 ? `Resend code in ${left}s` : "Resend code";
      });
    };
    startResend(challenge.resendAfterSeconds ?? 30);
    $("[data-restart]", root).addEventListener("click", stepOne);
    resend.addEventListener("click", async () => {
      try {
        const next = await api.resend({ challengeId: challenge.challengeId });
        challenge = { ...challenge, ...next };
        startResend(next.resendAfterSeconds ?? 30);
        toast.success("A new code was sent");
      } catch (error) {
        if (error.code === "OTP_WAIT" && error.retryAfter) startResend(error.retryAfter);
        toast.error(error.message);
      }
    });

    handleForm(form, {
      code: (x) => (/^\d{6}$/.test(x.trim()) ? "" : "Enter the 6-digit code."),
      newPassword: (x) => (v.password(x) ? "" : "Use at least 8 characters with a letter and a number."),
      confirm: (x, all) => (x && x === all.newPassword ? "" : "Passwords don't match.")
    }, async (values) => {
      try {
        await api.reset({ challengeId: challenge.challengeId, code: values.code.trim(), newPassword: values.newPassword });
      } catch (error) {
        if (["OTP_INVALID", "INVALID_OTP", "OTP_EXPIRED", "TOO_MANY_ATTEMPTS", "RATE_LIMITED"].includes(error.code)) {
          const left = error.details?.attemptsLeft;
          error.message = error.code === "OTP_EXPIRED" ? "This code has expired. Please request a new one."
            : error.retryAfter ? `Too many attempts. Try again in ${mmss(error.retryAfter)}.`
            : Number.isFinite(left) ? `That code is incorrect. ${left} attempt${left === 1 ? "" : "s"} left.` : error.message;
          if (error.code === "OTP_INVALID" || error.code === "INVALID_OTP") error.field = "code";
        }
        throw error;
      }
      stop();
      render(root, html`${header}<h1 class="center" style="font-size:1.5rem">Password updated</h1>
        <p class="center">Your password was changed. You can now log in with the new password.</p>
        <a class="btn btn-gold btn-block btn-lg" href="${loginHref}" data-testid="back-to-login">Go to log in</a>`);
    });
    void who; void submit; void formBanner;
  };

  stepOne();
}
