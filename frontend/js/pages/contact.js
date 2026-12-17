// Contact page (Section 5.11).
import { $, html, icon, render } from "../core/dom.js";
import * as v from "../core/validators.js";
import { initHeader } from "../components/header.js";
import { contentApi } from "../api/content.js";
import { field, handleForm } from "../components/forms.js";
import { socialLinks } from "../components/footer.js";
import { contactItems, itemText } from "../components/contactLinks.js";
import { toast } from "../components/toast.js";

const box = $("#contact-form-box");

function info(contact) {
  const items = contactItems(contact);
  const card = (item) => html`<div class="card info-card">${icon(item.glyph, 24)}<div><h4>${item.title}</h4><p>${itemText(item)}</p></div></div>`;
  render($("#contact-info"), html`${items.length ? items.map(card) : html`<p class="muted" data-testid="no-contact">Contact details have not been set up yet.</p>`}${socialLinks(contact)}`);
}

function showForm() {
  render(box, html`<h2>Send us a message</h2><form id="contact-form" novalidate>
    ${field({ name: "name", label: "Name", required: true, autocomplete: "name" })}
    ${field({ name: "email", label: "Email", type: "email", required: true, autocomplete: "email" })}
    ${field({ name: "subject", label: "Subject", type: "select", options: ["Order enquiry", "Product question", "Feedback", "Other"].map((s) => [s, s]) })}
    ${field({ name: "message", label: "Message", type: "textarea", required: true, counter: 1000 })}
    <button type="submit" class="btn btn-gold btn-lg">Send Message</button></form>`);
  handleForm($("#contact-form"), {
    name: (x) => (v.lengthBetween(x, 2, 60) ? "" : "Please enter your name (2–60 characters)."),
    email: (x) => (v.email(x) ? "" : "Enter a valid email address."),
    message: (x) => (v.lengthBetween(x, 10, 1000) ? "" : "Your message must be 10 to 1000 characters.")
  }, async (values) => {
    const name = values.name.trim();
    await contentApi.contact({ name, email: values.email.trim(), subject: values.subject, message: values.message.trim() });
    toast.success("Message sent. We'll get back to you soon.");
    render(box, html`<div class="empty-state"><span class="empty-icon">${icon("circle-check", 28)}</span><h2>Thanks, ${name}. We'll get back to you soon.</h2>
      <button type="button" class="link" data-again>Send another message</button></div>`);
    box.querySelector("[data-again]").addEventListener("click", showForm);
  });
}

async function init() {
  showForm();
  const { config } = await initHeader();
  info(config.contact || {});
}

init();
