// Every cart route returns the full Cart; the header badge updates from it.
import { get, post } from "./client.js";
import { state } from "../core/state.js";

async function apply(promise) {
  const cart = await promise;
  state.setCart(cart);
  return cart;
}

export const cartApi = {
  get: () => apply(get("/cart")),
  add: (data) => apply(post("/cart/add", data)),
  update: (data) => apply(post("/cart/update", data)),
  remove: (data) => apply(post("/cart/remove", data)),
  undo: () => apply(post("/cart/undo")),
  clear: () => apply(post("/cart/clear")),
  applyDiscount: (code) => apply(post("/cart/discount", { code })),
  removeDiscount: () => apply(post("/cart/discount/remove"))
};
