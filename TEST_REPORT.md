# Test report — only tests that were actually executed

Environment: Linux, g++ (C++17, `-Wall -Wextra`), headless Chromium via Playwright, in a sandbox without internet.
Every suite starts its own temporary copy of the server/data; results below are from the final build.

| Suite | Result (final run) |
|---|---|
| Build `make` | 0 errors, 0 warnings |
| `velora_server --selftest` | all passed (includes AES-128 FIPS-197 vector, base64, e-mail validation, hashing) |
| `make dsa_tests` (all 8 DSA modules + crypto/variant checks) | 56 passed, 0 failed |
| `tests/run_api_tests.py` (original API suite, adapted to e-mailed OTP) | 172 passed, 0 failed |
| `tests/run_feature_tests.py` (new features, security, payments) | 259 passed, 0 failed |
| `tests/ui_check.py` (regression sweep: 15 public pages, search, compare, wishlist, register+OTP, login, cart, Undo, VELORA10, COD checkout, 13 admin pages, Process Next Order, DSA Insight buttons, 6 mobile pages) | 53 steps ok, 0 problems |
| `tests/ui_check_v12.py` (new features in the real UI) | 41 steps ok, 0 problems |
| `tests/ui_check_payments.py` (online-payment redirect, stubbed provider) | all ok, 0 problems |

(One earlier full run of the UI suites was before the final lock-release edit; `ui_check_v12` and `ui_check_payments` were re-run after it, and the complete set above was re-run on the final build.)

## What the feature suite covers
Admin login code challenge (no token before verification, one-time code, resend, forgot/reset, tokenless resend), lock-out with
`Retry-After` equal to `details.retryAfterSeconds` and decreasing; upload rules (auth before body, png ok; svg, fake png, wrong type,
html, >5 MB rejected); bullet descriptions, colours, variants, validation; unarchive; cart limits (stock 21 → 21 allowed, 22 refused,
owner limit, per-variant, out of stock); stock life-cycle (confirm deducts once, double confirm/cancel no double effect, cancel restores);
contact settings and +92 normalisation, no invented contact data; payment methods "pending configuration"; COD flow;
JazzCash/Easypaisa state machines (forged hash, pending, amount mismatch, paid, replay idempotency, failed→retry→paid, cancel, late payment note,
`PAYMENT_NOT_VERIFIED`); Easypaisa AES hash decrypted with an independent library; secrets absent from config/CSV/log; persistence across restart;
responsiveness during a slow provider call; sensitive-file/path-traversal requests refused; every `/admin/*` route refused for anonymous and customer users;
6 simultaneous checkouts → exactly one order; no negative stock.

## NOT tested (do not assume these work)
* **Real JazzCash / Easypaisa** — only a local test double written from documentation. Needs merchant credentials and sandbox testing.
* **Real e-mail delivery** (Gmail/Brevo) — no SMTP account; only console mode was exercised.
* **Windows build and run** (MinGW-w64, Winsock, CNG, `curl.exe` on Windows).
* Real mobile devices (only a 390 px emulated viewport: no horizontal overflow on 6 pages) and browsers other than Chromium.
* Load testing beyond the small concurrency checks above; AddressSanitizer was not re-run on the final build.
* Google Fonts could not load in the sandbox (network blocked) — ignored in UI tests; fonts load normally with internet.
