// Display-only formatting helpers.
export const formatPKR = (n) => "PKR " + Number(n || 0).toLocaleString("en-PK");

const dateOptions = { day: "numeric", month: "short", year: "numeric" };
export const formatDate = (iso) => (iso ? new Date(iso).toLocaleDateString("en-GB", dateOptions) : "—");
export const formatDateTime = (iso) =>
  iso ? new Date(iso).toLocaleString("en-GB", { ...dateOptions, hour: "numeric", minute: "2-digit", hour12: true }) : "—";

export const titleCase = (text) => String(text || "").replace(/(^|_)(\w)/g, (m, a, b) => (a ? " " : "") + b.toUpperCase());

export function timeAgo(iso) {
  const minutes = Math.max(0, Math.round((Date.now() - new Date(iso)) / 60000));
  if (minutes < 60) return `${minutes} min`;
  if (minutes < 1440) return `${Math.floor(minutes / 60)} h`;
  return `${Math.floor(minutes / 1440)} d`;
}

export const plural = (n, word) => `${n} ${word}${n === 1 ? "" : "s"}`;

export const PAYMENT_LABELS = { cod: "Cash on Delivery", easypaisa: "Easypaisa", jazzcash: "JazzCash", card_demo: "Card (demo)", wallet_demo: "Easypaisa / JazzCash (demo)" };

export const PAYMENT_STATUS_LABELS = {
  pay_on_delivery: "Pay on delivery", awaiting_payment: "Awaiting payment", paid: "Paid",
  failed: "Payment failed", cancelled: "Payment cancelled", paid_demo: "Paid (demo)"
};
export const paymentStatusLabel = (status) => PAYMENT_STATUS_LABELS[status] || "Pay on delivery";

/** One line describing how the order is paid and where that payment stands. The data always comes from the order. */
export function paymentLine(order) {
  const method = PAYMENT_LABELS[order.paymentMethod] || titleCase(order.paymentMethod || "cod");
  if (order.paymentMethod === "cod") return "Cash on Delivery — pay when delivered";
  return `${method} — ${paymentStatusLabel(order.paymentStatus)}`;
}

export const CITIES = ["Karachi", "Lahore", "Islamabad", "Rawalpindi", "Faisalabad", "Multan", "Peshawar", "Quetta"];

