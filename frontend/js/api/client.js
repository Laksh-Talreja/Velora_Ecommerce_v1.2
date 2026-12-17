// The only place that talks to the backend (or the mock).
import { CONFIG } from "../config.js";
import { ROOT } from "../core/dom.js";
import { buildQuery, goToLogin } from "../core/router.js";
import { getSessionId, getToken, clearToken, getAdminToken, clearAdminToken } from "../core/session.js";

export const MESSAGES = {
  VALIDATION_ERROR: "Please check the highlighted fields.",
  NOT_FOUND: "We couldn't find what you were looking for.",
  OUT_OF_STOCK: "This item is out of stock.",
  INSUFFICIENT_STOCK: "Not enough stock available for the quantity you chose.",
  VARIANT_REQUIRED: "Please select a size or option.",
  CART_EMPTY: "Your bag is empty.",
  NOTHING_TO_UNDO: "Nothing to undo.",
  INVALID_DISCOUNT: "This code isn't valid.",
  DISCOUNT_EXPIRED: "This code has expired.",
  DISCOUNT_MIN_ORDER: "Your order doesn't reach the minimum for this code.",
  DISCOUNT_USED_UP: "This code is no longer available.",
  COMPARE_LIMIT: "You can compare up to 3 products.",
  COMPARE_CATEGORY_MISMATCH: "You can only compare products from the same category.",
  REVIEW_ALREADY_SUBMITTED: "You've already reviewed this product.",
  UNAUTHORIZED: "Your session expired. Please sign in again.",
  LOGIN_REQUIRED: "Please log in to continue.",
  INVALID_CREDENTIALS: "Incorrect username or password.",
  EMAIL_TAKEN: "An account with this email already exists.",
  DUPLICATE_SKU: "This SKU is already used.",
  DUPLICATE_CODE: "This code already exists.",
  PRODUCT_IN_ORDERS: "This product appears in past orders. Archive it instead.",
  INVALID_STATUS_TRANSITION: "This status change isn't allowed.",
  QUEUE_EMPTY: "No orders are waiting.",
  ADMIN_DISABLED_PUBLIC: "The admin area is disabled on this public demo.",
  SERVER_ERROR: "Something went wrong. Please try again.",
  PAYMENT_UNAVAILABLE: "This payment method is not available right now.",
  PAYMENT_NOT_VERIFIED: "This online order has not been paid yet.",
  OTP_INVALID: "That code is incorrect.",
  OTP_EXPIRED: "This code has expired. Please request a new one.",
  OTP_WAIT: "Please wait before requesting another code.",
  TOO_MANY_ATTEMPTS: "Too many attempts. Please try again later.",
  RATE_LIMITED: "Too many requests. Please slow down.",
  EMAIL_SEND_FAILED: "We couldn't send the email. Please try again.",
  PAYLOAD_TOO_LARGE: "That file or request is too large.",
  ADMIN_NOT_CONFIGURED: "The store owner account has not been set up yet.",
  NETWORK_ERROR: "Cannot reach the server. Please check that the backend is running."
};

export class ApiError extends Error {
  constructor({ code, message, field = null, status = 0, details = null, retryAfter = null }) {
    super(message || MESSAGES[code] || MESSAGES.SERVER_ERROR);
    this.name = "ApiError";
    // Seconds to wait: the Retry-After header if present, else the number in details.
    const fromDetails = Number(details?.retryAfterSeconds);
    Object.assign(this, { code, field, status, details, retryAfter: retryAfter ?? (Number.isFinite(fromDetails) && fromDetails > 0 ? fromDetails : null) });
  }
}

/** Sends one request and returns { status, envelope } (or { status, blob }). */
async function send(method, path, { query, body, headers, signal, blob }) {
  if (CONFIG.USE_MOCK) {
    const { mockApi } = await import("./mock/mockApi.js");
    const result = await mockApi.handle(method, path, { query, body, headers });
    signal?.throwIfAborted();
    if (blob && result.csv !== undefined) return { status: 200, blob: new Blob([result.csv], { type: "text/csv" }) };
    return { status: result.status, envelope: result.envelope };
  }
  let response;
  try {
    response = await fetch(CONFIG.API_BASE + path + buildQuery(query), {
      method, headers, signal, body: body ? JSON.stringify(body) : undefined
    });
  } catch (error) {
    if (error.name === "AbortError") throw error;
    throw new ApiError({ code: "NETWORK_ERROR" });
  }
  if (blob && response.ok) return { status: response.status, blob: await response.blob() };
  const header = Number(response.headers.get("Retry-After"));
  try {
    return { status: response.status, envelope: await response.json(), retryAfter: Number.isFinite(header) && header > 0 ? header : null };
  } catch {
    throw new ApiError({ code: "SERVER_ERROR", status: response.status });
  }
}

export async function request(method, path, { query, body, admin = false, signal, blob = false } = {}) {
  const headers = { Accept: "application/json" };
  if (body) headers["Content-Type"] = "application/json";
  const token = admin ? getAdminToken() : getToken();
  if (token) headers.Authorization = `Bearer ${token}`;
  else if (!admin) headers["X-Session-Id"] = getSessionId();
  // Login, register and code check also send the guest session so the guest cart merges.
  if (["/auth/login", "/auth/register", "/auth/otp/verify"].includes(path)) headers["X-Session-Id"] = getSessionId();

  const result = await send(method, path, { query, body, headers, signal, blob });
  if (result.blob) return result.blob;
  const { envelope, status, retryAfter } = result;
  if (envelope.ok) return envelope.meta ? { ...envelope.data, meta: envelope.meta } : envelope.data;

  const error = new ApiError({ ...envelope.error, status, retryAfter });
  if (error.code === "UNAUTHORIZED") {
    if (admin) {
      clearAdminToken();
      try { sessionStorage.setItem("velora_admin_flash", MESSAGES.UNAUTHORIZED); } catch { /* ignore */ }
      location.href = ROOT + "admin/login.html";
    } else if (token) {
      clearToken();                                   // continue as a guest
      return request(method, path, { query, body, signal, blob });
    }
  }
  if (error.code === "LOGIN_REQUIRED") {
    clearToken();
    goToLogin();
  }
  throw error;
}

export const get = (path, query, options) => request("GET", path, { query, ...options });
export const post = (path, body, options) => request("POST", path, { body, ...options });

/** Uploads one file as raw bytes (admin only). Returns { path, size, type }. */
export async function upload(path, file, { admin = true } = {}) {
  const headers = { Accept: "application/json", "Content-Type": file.type || "application/octet-stream", "X-Filename": encodeURIComponent(file.name || "image") };
  const token = admin ? getAdminToken() : getToken();
  if (token) headers.Authorization = `Bearer ${token}`;
  let response;
  try {
    response = await fetch(CONFIG.API_BASE + path, { method: "POST", headers, body: file });
  } catch {
    throw new ApiError({ code: "NETWORK_ERROR" });
  }
  let envelope;
  try { envelope = await response.json(); } catch { throw new ApiError({ code: "SERVER_ERROR", status: response.status }); }
  if (envelope.ok) return envelope.data;
  const header = Number(response.headers.get("Retry-After"));
  const error = new ApiError({ ...envelope.error, status: response.status, retryAfter: header > 0 ? header : null });
  if (error.code === "UNAUTHORIZED" && admin) {
    clearAdminToken();
    try { sessionStorage.setItem("velora_admin_flash", MESSAGES.UNAUTHORIZED); } catch { /* ignore */ }
    location.href = ROOT + "admin/login.html";
  }
  throw error;
}
