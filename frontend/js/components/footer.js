// Store footer (Section 4.5).
import { $, html, icon, render, page } from "../core/dom.js";
import { contentApi } from "../api/content.js";
import { email } from "../core/validators.js";
import { handleForm } from "./forms.js";
import { toast } from "./toast.js";
import { contactItems, itemText } from "./contactLinks.js";

export function socialLinks(contact) {
  const shown = [["instagram", "Instagram", "instagram"], ["facebook", "Facebook", "facebook"], ["tiktok", "TikTok", "music-2"]].filter(([key]) => contact?.[key] && contact[key] !== "#");
  if (!shown.length) return "";
  return html`<div class="socials">${shown.map(([key, label, glyph]) =>
    html`<a class="btn-icon" href="${contact[key]}" aria-label="${label}" title="${label}" target="_blank" rel="noopener noreferrer">${icon(glyph)}</a>`)}</div>`;
}

const link = (href, label) => html`<li><a href="${page(href)}">${label}</a></li>`;

export function renderFooter(config, categories) {
  const root = $("#app-footer");
  if (!root) return;
  const contact = config.contact || {};
  render(root, html`<footer class="site-footer"><div class="container">
    <div class="footer-cols">
      <div><a href="${page("index.html")}" class="logo"><img src="${page("assets/logo/velora-logo-light.svg")}" alt="${config.storeName}" width="137" height="28"></a>
        <p>Quiet luxury in clothing, watches, fragrance and footwear.<br>Fewer pieces, better made.</p>${socialLinks(contact)}</div>
      <nav aria-label="Shop"><h4>Shop</h4><ul>${categories.map((c) => link(`catalog.html?category=${c.id}`, c.name))}
        ${link("catalog.html?isNew=1", "New Arrivals")}${link("catalog.html?sale=1", "Sale")}</ul></nav>
      <nav aria-label="Help"><h4>Help</h4><ul>${link("shipping-returns.html", "Shipping & Returns")}${link("faq.html", "FAQ")}${link("about.html", "About Us")}${link("contact.html", "Contact")}</ul></nav>
      <div><h4>Newsletter</h4>
        <form id="newsletter-form"><div class="field" data-field="email"><label for="newsletter-email" class="sr-only">Email address</label>
          <div class="input-group"><input class="input" id="newsletter-email" name="email" type="email" placeholder="Your email" autocomplete="email">
          <button type="submit" class="btn btn-outline-light">Subscribe</button></div></div></form>
        <address>${contactItems(contact).map((item) => html`<span>${icon(item.glyph, 18)} ${itemText(item)}</span>`)}</address></div>
    </div>
    <div class="footer-bottom"><span>© 2026 ${config.storeName}. All rights reserved.</span>
      <span><span class="pay-badge">COD</span><span class="pay-badge">Easypaisa</span><span class="pay-badge">JazzCash</span></span></div>
  </div></footer>`);
  const form = root.querySelector("#newsletter-form");
  handleForm(form, { email: (v) => (email(v) ? "" : "Enter a valid email address.") }, async (values) => {
    await contentApi.newsletter(values.email.trim());
    form.reset();
    toast.success("Thanks for subscribing.");
  });
}
