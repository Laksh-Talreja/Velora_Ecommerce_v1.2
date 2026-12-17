# Velora — Changes report (v1.2 completion)

Targeted changes on top of the supplied combined project. Design (black & gold), page layout, the C++ architecture, build/run
scripts, folder structure and **all eight DSA implementations** (product_array, cart_list, action_stack, order_queue,
hash_table, price_bst, product_graph, sorting) are unchanged. The DSA Insight page and manager connections still work.

## What was changed
1. **Real e-mail OTP everywhere.** Registration, customer login, forgot/reset password, admin login, admin forgot/reset and admin
   e-mail/password change use 6-digit e-mailed codes (5 min, single use, 5 tries, resend after 30 s, hashed storage).
   `demoCode` was removed from every response and the UI. No SMS/phone OTP.
   Default `mail_mode=smtp` (Gmail/Brevo via curl). `mail_mode=console` exists for development only. The server prints a WARNING at start-up if SMTP is not configured.
2. **Admin security.** Admin login = password + e-mailed code; passwords hashed (PBKDF2) server-side; all `/admin/*` routes checked by the backend
   (verified by a sweep that calls every admin route anonymously and as a customer); lock-out after 5 wrong passwords with
   doubling time, `429` + `Retry-After` header; the frontend countdown is driven by that value (no hard-coded timer).
3. **Products.** Description as Paragraph or Bullet points; category-based variants (Clothing: colours + XS–XXL; Watches: colours,
   each with its own images; Perfumes: 30/50/100 ml; others: free options); per-colour image galleries; real multi-image **upload**
   (`POST /api/admin/uploads`: admin only, jpeg/png/webp only, magic-number check, 5 MB, random file names, SVG rejected, rate-limited);
   form validation keeps what the admin typed; **Unarchive** fixed (`POST /admin/products/{id}/unarchive`).
4. **Cart / stock.** Quantity limit = real stock of the selected variant (or the owner's optional per-order limit); the old fixed cap of 10 was removed.
   *About the "7" you saw:* it was most likely stock split across variants (e.g. 21 pieces = 3 variants x 7). Stock is per variant, so the page shows the selected variant's stock.
   Stock is deducted once at admin confirm, returned once on cancel; double confirm/cancel cannot change it twice (tested).
5. **Contact Us.** Email, phone and WhatsApp are set by the owner in Admin; no invented contact details are shipped (seed values blanked);
   they render as `mailto:`, `tel:` and `wa.me` links; phone numbers are normalised to +92.
6. **Payments.** COD fully working. Easypaisa and JazzCash integration prepared (secure server-side credentials, hash/signature, return handlers,
   server-side status inquiry, idempotent state machine, admin "verify payment", sandbox label). **Not verified against the real providers** — see README_PAYMENTS.md.
7. **Robustness.** The global lock is released during provider network calls so a slow provider cannot freeze the shop; large uploads
   are rejected after authentication and before the body is read; six simultaneous checkouts create exactly one order.
8. **Docs/tests.** `docs/API_CHANGES_v1.2.md`, `config/secrets.ini.example`, README updates, new test suites (`run_feature_tests.py`, `ui_check*.py`), DSA tests extended (AES, base64, variant ids).

## Bugs found by testing and fixed
* Phone/WhatsApp saved empty (input aliasing in `normalizePhoneValue`).
* Missing include / declaration compile errors in the upload code.
* Early upload rejection made the browser see a connection reset instead of 401/413 (now drained and answered properly).
* `variantType: "color"` was refused.
* The payment page did not label an enabled provider as sandbox.
* The global lock was held while waiting for the provider (could freeze all requests) — fixed.
* The old UI test depended on the removed demo code and was rewritten.

## Not done / limitations (stated openly)
* Easypaisa/JazzCash have **not** been run against real provider systems; owner must obtain merchant credentials and test in the provider sandbox.
* Real e-mail delivery to an inbox was **not** tested (no SMTP account here); the SMTP code path and message format are only exercised in console mode.
* The Windows (MSYS2/MinGW) build was **not** built or run here; the sources were compiled on Linux g++. `build.bat` globs all `src/**` folders so new files are included, and Windows branches (`_WIN32`) exist for the new curl/secrets code but are untested.
* The old `frontend/js/api/mock/*` mock mode is not maintained for the new features; keep `USE_MOCK:false`.
* Not built (optional): customer "my account" page, audit-log viewer in the UI, colour swatches on catalog cards.
* Online-payment stock rule: stock is deducted at admin confirm, so the last item can be paid for twice (the second confirm is refused; refund in the provider portal).
* Discount code in the seed data is `VELORA10` (the task text said VELARO10).
