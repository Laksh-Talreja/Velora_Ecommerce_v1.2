import { get, post } from "./client.js";
export const ordersApi = {
  create: (data) => post("/orders", data),
  get: (id) => get(`/orders/${encodeURIComponent(id)}`),
  mine: (query) => get("/orders", query),
  pay: (id) => post(`/orders/${encodeURIComponent(id)}/pay`),
  refreshPayment: (id) => post(`/orders/${encodeURIComponent(id)}/payment/refresh`),
  cancelMine: (id, reason) => post(`/orders/${encodeURIComponent(id)}/cancel`, { reason })
};
