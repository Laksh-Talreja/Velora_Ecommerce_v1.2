# Velora E-Commerce Backend (C++17, Windows)

One program, `velora_server.exe`, serves the frontend (`frontend/`) and the JSON API (`/api`) on **http://localhost:8080**.
No third-party libraries: only the C++ standard library, Winsock, Windows CNG (bcrypt) and `curl.exe` (only for real e-mail).

## 1. Requirements (Windows)
- **MinGW-w64 g++ 9 or newer, POSIX-threads variant** (MSYS2 `mingw-w64-ucrt-x86_64-gcc` or WinLibs "posix"). The win32-threads variant has no `std::thread`/`std::mutex` and will not compile.
- `curl.exe` (ships with Windows 10/11) - only needed for `mail_mode=smtp` / `brevo_api`.

## 2. Build, create the admin, run
```
build.bat                      :: builds bin\velora_server.exe  (warning-free with -Wall -Wextra)
setup-admin.bat                :: asks for admin username, e-mail and password (typed hidden)
run.bat                        :: starts the server
```
Open http://localhost:8080/ (shop) and http://localhost:8080/admin/login.html (admin).
Demo customers (password `velora123`): ayesha@example.com, bilal@example.com, sana@example.com.
There is **no default admin password**: until you run `setup-admin.bat`, admin login answers 503 ADMIN_NOT_CONFIGURED.

**E-mail codes are never shown on the website.** By default (`mail_mode=smtp`) they are really e-mailed, so configure SMTP first (section 5). For local development only, set `mail_mode=console` in `config/settings.ini`: the e-mails (with their codes) are then printed in the server window as `===== SIMULATED EMAIL =====`. Never use console mode in production. Without SMTP the server starts but prints a WARNING and nobody can receive codes.
The admin account **must have a valid e-mail** (`setup-admin.bat` asks for it) because admin sign-in uses an e-mailed code.

## 3. Folders
| Folder | What |
|---|---|
| `src/dsa` | **Data structures only** (no HTTP/JSON): product_array (dynamic array), cart_list (linked list), action_stack (stack/undo), order_queue (queue), hash_table, price_bst (BST), product_graph (+BFS), sorting (bubble/insertion/merge/quick) |
| `src/managers` | Business logic that *uses* the DSA (products, cart, orders, inventory, analytics, recommendations, auth, content, storage) |
| `src/api` | HTTP route handlers + route table (one function per endpoint) |
| `src/infra` | HTTP server, JSON, CSV/INI files, crypto, rate limiter, mail sender, secrets loader, curl HTTP client |
| `data/` | CSV database (created/updated by the server, atomic saves) |
| `config/settings.ini`, `config/content.ini` | settings and editable store content |
| `frontend/` | the finished frontend; only change: `js/config.js` -> `USE_MOCK:false` |
| `tests/` | `dsa_tests.cpp`, `run_api_tests.py`, `run_feature_tests.py`, `ui_check*.py` |
| `tools/make_seed.py` | regenerates the demo data from the frontend mock JSON |

## 4. Console commands
`velora_server.exe --setup-admin | --reset-admin | --check-config | --selftest | --send-test-mail you@mail.com | --refresh-demo-dates 30`

## 5. Real e-mail (OTP / password recovery) and secrets
Copy `config/secrets.ini.example` to `config/secrets.ini` (git-ignored, never served) and fill in the SMTP values - or set the same `VELORA_*` names as real environment variables (those win).
* **Gmail:** turn on 2-step verification, create an *App password*; host `smtp.gmail.com`, port `465`, user = your Gmail, pass = the app password.
* **Brevo:** host `smtp-relay.brevo.com`, port `587`, user = Brevo login, pass = Brevo SMTP key.
Check with `velora_server.exe --check-config`, then `--send-test-mail you@mail.com`. Payment credentials go in the same file - see **README_PAYMENTS.md**.
For production set `app_mode=production` (hides demo payment methods) and keep `admin_login_otp=true`, `admin_account_otp=true`.

## 6. Security summary
PBKDF2-HMAC-SHA256 password hashes (random salt, >=100k iterations, Windows CNG); random 256-bit session tokens (only their SHA-256 is stored); admin tokens expire after 2 h / 15 min idle; OTP 6 digits, salted hash, 5 min, single use, 5 tries; login lockout and rate limits (429 + Retry-After); owner of cart/orders always comes from the token; prices, totals and statuses are recomputed on the server; CSV formula-injection guard; path-traversal-safe static files; strict security headers; request size/time limits; CORS off unless `allowed_origin` is set; `public_demo_mode=true` blocks admin when reached through a tunnel.

## 7. Tests (run on Linux; details and honest limits in TEST_REPORT.md)
```
make && ./bin/velora_server --selftest        # on Windows: build.bat, then bin\velora_server.exe --selftest
make dsa_tests                                 # Windows: run_dsa_tests.bat
python3 tests/run_api_tests.py                 # existing API suite
python3 tests/run_feature_tests.py             # new features: OTP, uploads, variants, stock, payments, security
python3 tests/ui_check.py ; python3 tests/ui_check_v12.py ; python3 tests/ui_check_payments.py   # Chromium (playwright)
```
All of them start their own temporary copy of the server; your `data/` is not touched.

## 8. More documents
`CHANGES_REPORT.md` (what changed and why) - `TEST_REPORT.md` - `README_PAYMENTS.md` - `docs/API_CHANGES_v1.2.md` (new/changed endpoints) - `frontend/README.md`.
