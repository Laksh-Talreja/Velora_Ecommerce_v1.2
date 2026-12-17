// Every /api/admin/* call.
import { request, upload } from "./client.js";

const get = (path, query, extra) => request("GET", "/admin" + path, { query, admin: true, ...extra });
const post = (path, body) => request("POST", "/admin" + path, { body, admin: true });
const put = (path, body) => request("PUT", "/admin" + path, { body, admin: true });
const del = (path) => request("DELETE", "/admin" + path, { admin: true });
const id = encodeURIComponent;

export const adminApi = {
  login: (data) => post("/login", data),
  otpVerify: (data) => post("/otp/verify", data),
  otpResend: (data) => post("/otp/resend", data),
  forgot: (data) => post("/forgot", data),
  reset: (data) => post("/reset", data),
  upload: (file) => upload("/admin/uploads", file, { admin: true }),
  me: () => get("/me"),
  logout: () => post("/logout"),
  changeAccount: (data) => put("/account", data),
  dashboard: (query) => get("/dashboard", query),
  products: {
    list: (query) => get("/products", query),
    get: (pid) => get(`/products/${id(pid)}`),
    create: (data) => post("/products", data),
    update: (pid, data) => put(`/products/${id(pid)}`, data),
    archive: (pid) => post(`/products/${id(pid)}/archive`),
    unarchive: (pid) => post(`/products/${id(pid)}/unarchive`),
    delete: (pid) => del(`/products/${id(pid)}`),
    bulk: (data) => post("/products/bulk", data)
  },
  categories: {
    list: () => get("/categories"),
    create: (data) => post("/categories", data),
    update: (cid, data) => put(`/categories/${id(cid)}`, data)
  },
  inventory: {
    list: (query) => get("/inventory", query),
    adjust: (data) => post("/inventory/adjust", data),
    history: (query) => get("/inventory/history", query)
  },
  orders: {
    list: (query) => get("/orders", query),
    get: (oid) => get(`/orders/${id(oid)}`),
    setStatus: (oid, data) => post(`/orders/${id(oid)}/status`, data),
    verifyPayment: (oid) => post(`/orders/${id(oid)}/payment/verify`),
    cancel: (oid, data) => post(`/orders/${id(oid)}/cancel`, data),
    relink: (oid, data) => post(`/orders/${id(oid)}/relink`, data),
    queue: () => get("/orders/queue"),
    processNext: () => post("/orders/process-next")
  },
  customers: {
    list: (query) => get("/customers", query),
    get: (cid) => get(`/customers/${id(cid)}`)
  },
  discounts: {
    list: () => get("/discounts"),
    create: (data) => post("/discounts", data),
    update: (did, data) => put(`/discounts/${id(did)}`, data),
    toggle: (did) => post(`/discounts/${id(did)}/toggle`),
    delete: (did) => del(`/discounts/${id(did)}`)
  },
  reviews: {
    list: (query) => get("/reviews", query),
    setVisibility: (rid, visible) => post(`/reviews/${id(rid)}/visibility`, { visible }),
    delete: (rid) => del(`/reviews/${id(rid)}`)
  },
  messages: {
    list: (query) => get("/messages", query),
    setRead: (mid, read) => post(`/messages/${id(mid)}/read`, { read }),
    delete: (mid) => del(`/messages/${id(mid)}`)
  },
  content: {
    get: () => get("/content"),
    save: (section, body) => put(`/content/${section}`, body)
  },
  analytics: {
    get: (report, query) => get(`/analytics/${report}`, query),
    checkAbandoned: () => post("/analytics/check-abandoned")
  },
  exportReport: (query) => get("/reports/export", query, { blob: true }),
  dsaInsight: (query) => get("/dsa/insight", query),
  settings: {
    get: () => get("/settings"),
    save: (data) => put("/settings", data)
  }
};
