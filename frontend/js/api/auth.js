import { get, post } from "./client.js";
export const authApi = {
  register: (data) => post("/auth/register", data),
  login: (data) => post("/auth/login", data),
  verifyOtp: (data) => post("/auth/otp/verify", data),
  resendOtp: (data) => post("/auth/otp/resend", data),
  forgot: (data) => post("/auth/forgot", data),
  reset: (data) => post("/auth/reset", data),
  logout: () => post("/auth/logout"),
  me: () => get("/auth/me")
};
