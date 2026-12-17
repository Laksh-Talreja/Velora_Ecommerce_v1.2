// MOCK ONLY: a small router that imitates the C++ backend (same routes and JSON shapes).
import { loadDb, saveDb } from "./db.js";
import { MockError } from "./helpers.js";
import { shopRoutes } from "./shopRoutes.js";
import { cartRoutes } from "./cartRoutes.js";
import { accountRoutes } from "./accountRoutes.js";
import { adminRoutes } from "./adminRoutes.js";
import { authRoutes, isAdminSession } from "./authRoutes.js";
import { salesRoutes } from "./salesRoutes.js";
import { analyticsRoutes } from "./analyticsRoutes.js";

const routes = [...shopRoutes, ...cartRoutes, ...accountRoutes, ...authRoutes, ...adminRoutes, ...salesRoutes, ...analyticsRoutes];
const wait = () => new Promise((resolve) => setTimeout(resolve, 200 + Math.random() * 200));
const errorResult = (code, message, field = null, status = 500) => ({ status, envelope: { ok: false, error: { code, message, field, details: null } } });

export const mockApi = {
  async handle(method, path, { query = {}, body = {}, headers = {} } = {}) {
    await wait();
    try {
      const db = await loadDb();
      const route = routes.find(([m, pattern]) => m === method && pattern.test(path));
      if (!route) return errorResult("NOT_FOUND", "Unknown route " + path, null, 404);

      const token = (headers.Authorization || "").replace("Bearer ", "");
      const isAdmin = path.startsWith("/admin/");
      if (isAdmin && path !== "/admin/login" && !isAdminSession(db, token)) return errorResult("UNAUTHORIZED", "Your session expired. Please sign in again.", null, 401);
      let customer = null;
      if (!isAdmin && token) {
        customer = db.customers.find((c) => "mock_c_" + c.id === token);
        if (!customer) return errorResult("UNAUTHORIZED", "Your session expired.", null, 401);
      }
      const ctx = {
        db, headers, customer, owner: customer?.id || headers["X-Session-Id"] || "anonymous",
        query: Object.fromEntries(Object.entries(query || {}).filter(([, v]) => v !== undefined && v !== null && v !== "")),
        body: JSON.parse(JSON.stringify(body || {})),
        params: path.match(route[1]).slice(1)
      };
      const data = await route[2](ctx);
      saveDb();
      if (data.csv !== undefined) return { status: 200, csv: data.csv };
      return { status: 200, envelope: { ok: true, data: JSON.parse(JSON.stringify(data)) } };
    } catch (error) {
      if (error instanceof MockError) return errorResult(error.code, error.message, error.field, error.status);
      console.warn("Mock API error", error);
      return errorResult("SERVER_ERROR", "Something went wrong. Please try again.");
    }
  }
};
