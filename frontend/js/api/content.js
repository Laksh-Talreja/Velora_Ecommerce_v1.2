// Store configuration, page content, summary, contact and newsletter.
import { get, post } from "./client.js";
export const contentApi = {
  config: () => get("/config"),
  summary: () => get("/summary"),
  categories: () => get("/categories"),
  home: () => get("/content/home"),
  page: (slug) => get(`/pages/${slug}`),
  contact: (data) => post("/contact", data),
  newsletter: (email) => post("/newsletter", { email })
};
