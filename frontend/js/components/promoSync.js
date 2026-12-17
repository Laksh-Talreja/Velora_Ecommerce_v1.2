// Keeps the promo banner and its discount code showing the same number.
import { adminApi } from "../api/admin.js";

const PERCENT = /(\d+)\s*%/g;

/** All percentages written in a piece of text, e.g. "5% off" gives ["5"]. */
export const percentsIn = (text) => [...String(text).matchAll(PERCENT)].map((m) => m[1]);

export const withPercent = (text, value) => String(text).replace(PERCENT, `${value}%`);

/** Everything the backend needs to save a discount, with a new value. */
export const discountBody = (d, value) => ({
  name: d.name, code: d.code, type: d.type, value, minOrder: d.minOrder, startDate: d.startDate, endDate: d.endDate,
  usageLimit: d.usageLimit, appliesTo: d.appliesTo, active: d.status !== "paused"
});

/** After a code is edited on the Discounts page, rewrite the % in the promo banner that uses it. */
export async function syncPromoText(oldCode, discount) {
  const { promo } = await adminApi.content.get();
  if (promo.code !== oldCode) return;
  const next = { ...promo, code: discount.code };
  if (discount.type === "percent") {
    next.title = withPercent(promo.title, discount.value);
    next.text = withPercent(promo.text, discount.value);
  }
  await adminApi.content.save("promo", next);
}
