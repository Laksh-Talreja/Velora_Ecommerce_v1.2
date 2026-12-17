import { get, post } from "./client.js";
export const reviewsApi = {
  list: (productId, query) => get(`/products/${encodeURIComponent(productId)}/reviews`, query),
  create: (productId, data) => post(`/products/${encodeURIComponent(productId)}/reviews`, data)
};
