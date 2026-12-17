import { get, post } from "./client.js";
export const recommendationsApi = {
  get: (query) => get("/recommendations", query),
  clearRecentlyViewed: () => post("/recently-viewed/clear")
};
