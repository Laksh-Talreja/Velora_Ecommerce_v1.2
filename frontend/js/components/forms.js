// Form building and validation behaviour (Section 7.1).
import { $, html, icon, render, raw, el } from "../core/dom.js";
import { toast } from "./toast.js";

/** field({ name, label, type, required, value, options, hint, max, attrs }) */
export function field({ name, label, type = "text", required = false, value = "", options = null, hint = "", counter = 0, autocomplete = "", placeholder = "", className = "", readonly = false }) {
  const id = "f-" + name.replace(/[^a-zA-Z0-9]/g, "-");
  const req = required ? raw('required aria-required="true"') : "";
  let control;
  if (type === "select") {
    control = html`<select class="select" id="${id}" name="${name}" ${req}>${options.map(([v, text]) =>
      html`<option value="${v}" ${String(v) === String(value) ? "selected" : ""}>${text}</option>`)}</select>`;
  } else if (type === "textarea") {
    control = html`<textarea class="textarea" id="${id}" name="${name}" placeholder="${placeholder}" ${req}>${value}</textarea>`;
  } else {
    const input = html`<input class="input" id="${id}" name="${name}" type="${type}" value="${value}" placeholder="${placeholder}" autocomplete="${autocomplete || "off"}" ${req} ${readonly ? "readonly" : ""}>`;
    control = type === "password"
      ? html`<div class="input-affix">${input}<button type="button" class="btn-icon" data-toggle-password aria-label="Show password">${icon("eye", 18)}</button></div>`
      : input;
  }
  return html`<div class="field ${className}" data-field="${name}">
    <label for="${id}">${label} ${required ? html`<span class="req" aria-hidden="true">*</span>` : ""}</label>${control}
    ${hint || counter ? html`<div class="field-hint"><span data-hint>${hint}</span>${counter ? html`<span data-counter="${name}" data-limit="${counter}">0/${counter}</span>` : ""}</div>` : ""}</div>`;
}

export const checkbox = (name, label, checked = false, value = "1", type = "checkbox") =>
  html`<label class="check"><input type="${type}" name="${name}" value="${value}" ${checked ? "checked" : ""}><span>${label}</span></label>`;

const control = (form, name) => form.querySelector(`[name="${CSS.escape(name)}"]`);
const wrapper = (input) => input.closest("[data-field]") || input.closest(".field") || input.parentElement;

export function showFieldError(form, name, message) {
  const input = control(form, name);
  if (!input) return false;
  const box = wrapper(input);
  box.classList.add("has-error");
  input.setAttribute("aria-invalid", "true");
  let note = box.querySelector(":scope > .field-error");
  if (!note) {
    note = el("div", { class: "field-error", role: "alert" });
    box.append(note);
  }
  render(note, html`${icon("circle-alert", 16)}<span>${message}</span>`);
  return true;
}

export function clearFieldError(form, name) {
  const input = control(form, name);
  if (!input) return;
  const box = wrapper(input);
  box.classList.remove("has-error");
  input.removeAttribute("aria-invalid");
  box.querySelector(":scope > .field-error")?.remove();
}

export function focusField(form, name) {
  const input = control(form, name);
  if (!input) return;
  const target = input.type === "hidden" ? wrapper(input).querySelector("button") : input;
  wrapper(input).scrollIntoView({ block: "center", behavior: "smooth" });
  target?.focus({ preventScroll: true });
}

/** Reads every named control into a plain object (checkboxes become true/false). */
export function formValues(form) {
  const values = {};
  for (const input of form.elements) {
    if (!input.name) continue;
    if (input.type === "checkbox") values[input.name] = input.checked;
    else if (input.type === "radio") { if (input.checked) values[input.name] = input.value; }
    else values[input.name] = input.value;
  }
  return values;
}

export function updateCounters(form) {
  form.querySelectorAll("[data-counter]").forEach((node) => {
    const input = control(form, node.dataset.counter);
    if (input) node.textContent = `${input.value.length}/${node.dataset.limit}`;
  });
}

export function setLoading(button, loading) {
  if (!button) return;
  if (loading) button.style.width = button.offsetWidth + "px";
  else button.style.width = "";
  button.classList.toggle("is-loading", loading);
  button.disabled = loading;
}

export function formBanner(form, message) {
  form.querySelector(":scope > [data-banner]")?.remove();
  if (!message) return;
  const banner = el("div", { class: "banner banner-danger", role: "alert", "data-banner": "" });
  render(banner, html`${icon("circle-alert", 18)}<span>${message}</span>`);
  form.prepend(banner);
}

/** Shows a backend error under its field, or in a banner and toast. */
export function applyApiError(form, error) {
  if (error.code === "LOGIN_REQUIRED") return;
  if (error.field && showFieldError(form, error.field, error.message)) {
    focusField(form, error.field);
    return;
  }
  formBanner(form, error.message);
  toast.error(error.message);
}

/**
 * Wires validation to a form.
 * rules: { fieldName: (value, allValues) => "error message" or "" }
 * Returns { validate } where validate() shows all errors and returns true when valid.
 */
export function setupValidation(form, rules) {
  const check = (name) => {
    if (!rules[name] || !control(form, name)) return "";
    const values = formValues(form);
    const message = rules[name](values[name] ?? "", values) || "";
    if (message) showFieldError(form, name, message);
    else clearFieldError(form, name);
    return message;
  };
  form.addEventListener("focusout", (event) => {
    const { name, value } = event.target;
    // Empty untouched fields are not flagged just for tabbing past them on the way to a link.
    if (name && (value !== "" || event.relatedTarget?.matches?.("input, select, textarea, button[type=submit]"))) check(name);
  });
  const recheck = (event) => {
    updateCounters(form);
    const name = event.target.name;
    if (name && wrapper(event.target).classList.contains("has-error")) check(name);
  };
  form.addEventListener("input", recheck);
  form.addEventListener("change", recheck);
  updateCounters(form);
  return {
    validate() {
      formBanner(form, "");
      const invalid = Object.keys(rules).filter((name) => check(name));
      if (invalid.length) focusField(form, invalid[0]);
      return invalid.length === 0;
    }
  };
}

/** Validation + loading button + backend errors for a normal submit form. */
export function handleForm(form, rules, onValid) {
  const validator = setupValidation(form, rules);
  form.noValidate = true;
  let busy = false;
  form.addEventListener("submit", async (event) => {
    event.preventDefault();
    if (busy || !validator.validate()) return;
    const button = form.querySelector('[type="submit"]') || document.querySelector(`[form="${form.id}"]`);
    busy = true;
    setLoading(button, true);
    try {
      await onValid(formValues(form));
    } catch (error) {
      applyApiError(form, error);
    } finally {
      busy = false;
      setLoading(button, false);
    }
  });
  return validator;
}

// Show/Hide password buttons work everywhere.
document.addEventListener("click", (event) => {
  const button = event.target.closest("[data-toggle-password]");
  if (!button) return;
  const input = $("input", button.parentElement);
  const show = input.type === "password";
  input.type = show ? "text" : "password";
  button.setAttribute("aria-label", show ? "Hide password" : "Show password");
  render(button, icon(show ? "eye-off" : "eye", 18));
});
