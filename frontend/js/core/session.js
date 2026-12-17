// Guest session ID and login tokens. Works even when localStorage is blocked.
import { CONFIG } from "../config.js";

const memory = {};

export const storage = {
  get(key) {
    try { return localStorage.getItem(key) ?? memory[key] ?? null; } catch { return memory[key] ?? null; }
  },
  set(key, value) {
    memory[key] = value;
    try { localStorage.setItem(key, value); } catch { /* keep it in memory only */ }
  },
  remove(key) {
    delete memory[key];
    try { localStorage.removeItem(key); } catch { /* ignore */ }
  }
};

function randomHex(length) {
  const bytes = crypto.getRandomValues(new Uint8Array(length / 2));
  return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
}

export function getSessionId() {
  let id = storage.get(CONFIG.SESSION_KEY);
  if (!id) {
    id = "s_" + randomHex(16);
    storage.set(CONFIG.SESSION_KEY, id);
  }
  return id;
}

export const getToken = () => storage.get(CONFIG.TOKEN_KEY);
export const setToken = (token) => storage.set(CONFIG.TOKEN_KEY, token);
export const clearToken = () => storage.remove(CONFIG.TOKEN_KEY);
// The owner token lives in sessionStorage, so closing the tab or browser signs the owner out.
storage.remove(CONFIG.ADMIN_TOKEN_KEY); // forget logins saved by the older version
export const getAdminToken = () => {
  try { return sessionStorage.getItem(CONFIG.ADMIN_TOKEN_KEY); } catch { return null; }
};
export const setAdminToken = (token) => {
  try { sessionStorage.setItem(CONFIG.ADMIN_TOKEN_KEY, token); } catch { /* storage blocked: login can't be kept */ }
};
export const clearAdminToken = () => {
  try { sessionStorage.removeItem(CONFIG.ADMIN_TOKEN_KEY); } catch { /* ignore */ }
};
