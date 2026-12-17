import { get, post } from "./client.js";
export const productsApi = {
  list: (query) => get("/products", query),
  suggest: (q, signal) => get("/products/suggest", { q }, { signal }),
  get: (id, { track = true } = {}) => get(`/products/${encodeURIComponent(id)}`, track ? {} : { track: 0 }),
  trackEvent: (event) => post("/events", event)
};
