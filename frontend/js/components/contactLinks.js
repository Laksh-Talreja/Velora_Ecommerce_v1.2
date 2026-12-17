// Turns the store's configured contact details into links. Nothing is invented: empty values are skipped.
import { html, icon } from "../core/dom.js";

const clean = (x) => String(x ?? "").trim();
export const phoneDigits = (x) => clean(x).replace(/[^\d]/g, "");
/** wa.me wants the number in international form without + or spaces; a Pakistani 03xx number becomes 923xx. */
export function whatsappDigits(x) {
  let d = phoneDigits(x);
  if (/^0\d{10}$/.test(d)) d = "92" + d.slice(1);
  return d;
}

export function contactItems(contact = {}) {
  const items = [];
  const email = clean(contact.email), phone = clean(contact.phone), whatsapp = clean(contact.whatsapp);
  const address = clean(contact.address), hours = clean(contact.hours);
  if (address) items.push({ key: "address", glyph: "map-pin", title: "Address", text: address });
  if (phone) items.push({ key: "phone", glyph: "phone", title: "Phone", text: phone, href: `tel:${(phone.startsWith("+") ? "+" : "") + phoneDigits(phone)}` });
  if (email) items.push({ key: "email", glyph: "mail", title: "Email", text: email, href: `mailto:${email}` });
  if (whatsapp && whatsappDigits(whatsapp)) {
    items.push({ key: "whatsapp", glyph: "message-circle", title: "WhatsApp", text: "Chat on WhatsApp", href: `https://wa.me/${whatsappDigits(whatsapp)}`, external: true });
  }
  if (hours) items.push({ key: "hours", glyph: "clock", title: "Opening hours", text: hours });
  return items;
}

export const itemText = (item) => (item.href
  ? (item.external
    ? html`<a class="link" href="${item.href}" target="_blank" rel="noopener noreferrer" data-contact="${item.key}">${item.text}</a>`
    : html`<a class="link" href="${item.href}" data-contact="${item.key}">${item.text}</a>`)
  : html`<span data-contact="${item.key}">${item.text}</span>`);

export const iconFor = (item, size) => icon(item.glyph, size);
