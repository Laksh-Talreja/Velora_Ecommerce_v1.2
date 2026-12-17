// Form validation rules. The backend validates again and has the final word.
const text = (v) => String(v ?? "").trim();

export const required = (v) => text(v).length > 0;
export const minLength = (v, n) => text(v).length >= n;
export const maxLength = (v, n) => text(v).length <= n;
export const lengthBetween = (v, min, max) => minLength(v, min) && maxLength(v, max);
export const email = (v) => /^[^\s@]+@[^\s@]+\.[^\s@]{2,}$/.test(text(v));
export const cleanPhone = (v) => text(v).replace(/[\s-]/g, "");
export const pkPhone = (v) => /^(03\d{9}|\+923\d{9})$/.test(cleanPhone(v));
export const postalCode = (v) => text(v) === "" || /^\d{5}$/.test(text(v));
export function wholeNumber(v, min = 0, max = Number.MAX_SAFE_INTEGER) {
  if (!/^-?\d+$/.test(text(v))) return false;
  return Number(v) >= min && Number(v) <= max;
}
export const priceBelow = (sale, price) => Number(sale) < Number(price);
export const cardNumber = (v) => /^\d{16}$/.test(text(v).replace(/\s/g, ""));
export function cardExpiry(v, now = new Date()) {
  const match = /^(0[1-9]|1[0-2])\/(\d{2})$/.exec(text(v));
  if (!match) return false;
  const endOfMonth = new Date(2000 + Number(match[2]), Number(match[1]), 1);
  return endOfMonth > now;
}
export const cvv = (v) => /^\d{3}$/.test(text(v));
export const slugCode = (v) => /^[A-Z0-9]{4,20}$/.test(text(v));
export const dateOrder = (start, end) => !start || !end || end >= start;
export const password = (v) => v.length >= 8 && /[A-Za-z]/.test(v) && /\d/.test(v);
