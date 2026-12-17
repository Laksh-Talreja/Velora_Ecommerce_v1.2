// Global settings. To use the real C++ backend, set USE_MOCK to false.
export const CONFIG = {
  USE_MOCK: false,        // true = js/api/mock/*, false = real C++ backend
  API_BASE: "/api",      // relative, same origin as the C++ server
  PAGE_SIZE: 12,         // catalog products per page
  ADMIN_PAGE_SIZE: 10,   // admin table rows per page
  LOW_STOCK_DEFAULT: 5,
  SMS_OTP: false,        // verification codes go by email; true also offers SMS (paid service)
  SESSION_KEY: "velora_session_id",
  TOKEN_KEY: "velora_token",        // customer login token
  ADMIN_TOKEN_KEY: "velora_admin_token"
};
