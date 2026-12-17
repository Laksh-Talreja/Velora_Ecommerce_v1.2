import { get, post } from "./client.js";
import { state } from "../core/state.js";

async function apply(promise) {
  const data = await promise;
  state.set("compareIds", data.compareIds || [], data);
  return data;
}

export const compareApi = {
  get: () => apply(get("/compare")),
  add: (productId) => apply(post("/compare/add", { productId })),
  remove: (productId) => apply(post("/compare/remove", { productId })),
  clear: () => apply(post("/compare/clear"))
};
