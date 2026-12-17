// Store owner login (Section 6.2): password, then a code emailed to the owner.
import { $, html, icon, render, page } from "../../core/dom.js";
import { setAdminToken, getAdminToken } from "../../core/session.js";
import { required } from "../../core/validators.js";
import { adminApi } from "../../api/admin.js";
import { countdown, mmss } from "../../core/countdown.js";
import { field, handleForm } from "../../components/forms.js";
import { showFlash, toast } from "../../components/toast.js";

const card = $("#login-card");
const dashboard = () => location.replace(page("admin/index.html"));
const logo = html`<div class="logo"><img src="${page("assets/logo/velora-logo-light.svg")}" alt="Velora" width="176" height="36"></div>`;
const banner = (message) => html`<div class="banner banner-danger" role="alert">${icon("circle-alert", 18)} ${message}</div>`;
let stopTimers = [];
const clearTimers = () => { stopTimers.forEach((stop) => stop()); stopTimers = []; };

/** Shows a live lock-out countdown that comes only from the server's Retry-After. */
function lockOut(form, target, seconds) {
  const button = form.querySelector('[type="submit"]');
  stopTimers.push(countdown(seconds, (left) => {
    if (left > 0) render(target, banner(`Too many attempts. Try again in ${mmss(left)}.`));
    else target.innerHTML = "";
    button.disabled = left > 0;
    button.dataset.locked = left > 0 ? "1" : "";
  }));
}

function draw() {
  clearTimers();
  render(card, html`${logo}<h1 class="center" style="font-size:1.5rem">Store Owner Login</h1>
    <form id="admin-login" novalidate>${field({ name: "username", label: "Username", required: true, autocomplete: "username" })}
      ${field({ name: "password", label: "Password", type: "password", required: true, autocomplete: "current-password" })}
      <p class="field-hint" style="text-align:right;margin:-8px 0 12px"><a class="link" href="${page("admin/forgot.html")}" data-testid="admin-forgot-link">Forgot password?</a></p>
      <div data-error></div><button type="submit" class="btn btn-gold btn-block btn-lg">Sign in</button></form>
    <p class="center"><a href="${page("index.html")}">← Back to store</a></p>`);
  const form = $("#admin-login");
  const error = form.querySelector("[data-error]");
  handleForm(form, {
    username: (x) => (required(x) ? "" : "Enter your username."),
    password: (x) => (x ? "" : "Enter your password.")
  }, async (values) => {
    error.innerHTML = "";
    try {
      const data = await adminApi.login({ username: values.username.trim(), password: values.password });
      if (data.token) { setAdminToken(data.token); dashboard(); return; }
      codeStep(data);
    } catch (problem) {
      if (problem.code === "TOO_MANY_ATTEMPTS" || problem.code === "RATE_LIMITED") {
        // handleForm re-enables the button after this handler, so lock it on the next tick.
        setTimeout(() => lockOut(form, error, problem.retryAfter || 60), 0);
        return;
      }
      if (problem.code !== "INVALID_CREDENTIALS") throw problem;
      render(error, banner(problem.message));
    }
  });
  form.username.focus();
}

function codeStep(challenge) {
  clearTimers();
  render(card, html`${logo}<h1 class="center" style="font-size:1.5rem">Check your email</h1>
    <p class="center muted">We sent a 6-digit code to <strong>${challenge.sentTo}</strong>. It expires in 5 minutes.</p>
    <form id="admin-otp" novalidate>${field({ name: "code", label: "Verification code", required: true, autocomplete: "one-time-code" })}
      <div data-error></div><button type="submit" class="btn btn-gold btn-block btn-lg">Verify and sign in</button></form>
    <div class="stack center" style="margin-top:16px">
      <button type="button" class="btn btn-ghost" data-resend disabled>Resend code</button>
      <button type="button" class="btn btn-ghost" data-back>← Back</button></div>`);
  const form = $("#admin-otp"), error = form.querySelector("[data-error]"), resend = $("[data-resend]", card);
  form.code.inputMode = "numeric";
  form.code.maxLength = 6;
  form.code.focus();

  let stopResend = () => {};
  const startResend = (seconds) => {
    stopResend();
    stopResend = countdown(seconds, (left) => {
      resend.disabled = left > 0;
      resend.textContent = left > 0 ? `Resend code in ${left}s` : "Resend code";
    });
    stopTimers.push(stopResend);
  };
  startResend(challenge.resendAfterSeconds ?? 30);
  $("[data-back]", card).addEventListener("click", draw);
  resend.addEventListener("click", async () => {
    try {
      const next = await adminApi.otpResend({ challengeId: challenge.challengeId });
      challenge = { ...challenge, ...next };
      startResend(next.resendAfterSeconds ?? 30);
      toast.success("A new code was sent");
    } catch (problem) {
      if (problem.code === "OTP_WAIT" && problem.retryAfter) startResend(problem.retryAfter);
      toast.error(problem.message);
    }
  });

  handleForm(form, { code: (x) => (/^\d{6}$/.test(x.trim()) ? "" : "Enter the 6-digit code.") }, async (values) => {
    error.innerHTML = "";
    try {
      const data = await adminApi.otpVerify({ challengeId: challenge.challengeId, code: values.code.trim() });
      setAdminToken(data.token);
      dashboard();
    } catch (problem) {
      if (problem.code === "TOO_MANY_ATTEMPTS" || problem.code === "RATE_LIMITED") {
        setTimeout(() => lockOut(form, error, problem.retryAfter || 60), 0);
        return;
      }
      if (problem.code === "OTP_EXPIRED") { render(error, banner("This code has expired. Please request a new one.")); return; }
      if (problem.code === "OTP_INVALID" || problem.code === "INVALID_OTP") {
        const left = problem.details?.attemptsLeft;
        render(error, banner(Number.isFinite(left) ? `That code is incorrect. ${left} attempt${left === 1 ? "" : "s"} left.` : "That code is incorrect."));
        return;
      }
      throw problem;
    }
  });
}

async function init() {
  if (getAdminToken()) {
    // A bad token is removed by the API client, which reloads this page.
    try { await adminApi.me(); dashboard(); return; } catch (error) { if (error.code === "UNAUTHORIZED") return; }
  }
  draw();
  showFlash("velora_admin_flash", "error");
}

init();
