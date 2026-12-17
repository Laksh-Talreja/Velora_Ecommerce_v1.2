import { get, post } from "./client.js";
import { state } from "../core/state.js";

async function apply(promise) {
  const data = await promise;
  if (data.wishlistIds) state.set("wishlistIds", data.wishlistIds);
  if (data.cart) state.setCart(data.cart);
  return data;
}

export const wishlistApi = {
  get: () => apply(get("/wishlist")),
  add: (productId) => apply(post("/wishlist/add", { productId })),
  remove: (productId) => apply(post("/wishlist/remove", { productId })),
  moveToCart: (data) => apply(post("/wishlist/move-to-cart", data)),
  moveAllToCart: () => apply(post("/wishlist/move-all-to-cart")),
  clear: () => apply(post("/wishlist/clear"))
};
