// Tiny shared store: cartCount, wishlistIds, compareIds, customer.
const data = { cartCount: 0, wishlistIds: [], compareIds: [], customer: null };
const listeners = {};

const EVENTS = { cartCount: "cart:updated", wishlistIds: "wishlist:updated", compareIds: "compare:updated" };

export const state = {
  get: (key) => data[key],
  set(key, value, detail) {
    data[key] = value;
    (listeners[key] || []).forEach((fn) => fn(value));
    if (EVENTS[key]) window.dispatchEvent(new CustomEvent(EVENTS[key], { detail: detail ?? value }));
  },
  subscribe(key, fn) {
    (listeners[key] ||= []).push(fn);
    fn(data[key]);
  },
  setSummary(summary) {
    this.set("customer", summary.customer || null);
    this.set("cartCount", summary.cartCount || 0, null);
    this.set("wishlistIds", summary.wishlistIds || []);
    this.set("compareIds", summary.compareIds || []);
  },
  setCart(cart) { this.set("cartCount", cart.itemCount, cart); }
};
