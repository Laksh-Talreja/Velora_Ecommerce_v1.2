# Velora API changes (v1.2) — additions on top of Integration Contract v1.1

Everything in Contract v1.1 stays valid unless listed here as **changed**. All routes keep the
`{ ok, data }` / `{ ok:false, error:{ code, message, field, details } }` envelope.

## 1. Email codes (OTP)
* **Changed:** the server never returns `demoCode`. The code only travels by email.
* Challenge shape: `{ otpRequired:true, challengeId, channel:"email", sentTo:"a***@x.com", resendAfterSeconds:30 }`.
* Codes: 6 digits, valid 5 minutes, single use, 5 wrong tries destroy the challenge, resend after 30 s
  (max 5 sends per challenge, 10 mails/hour per address, 30/hour per IP).
* Customer forgot/reset (already in v1.1): `POST /auth/forgot {email}` → `{sent, challengeId, resendAfterSeconds}`,
  `POST /auth/reset {challengeId, code, newPassword}` → `{reset:true}`; resend with `POST /auth/otp/resend`.

## 2. Admin login with email code (new, on by default: `admin_login_otp=true`)
1. `POST /admin/login {username,password}` → Challenge (**no token**). If `admin_login_otp=false` it still returns `{token, admin}`.
2. `POST /admin/otp/verify {challengeId, code}` → `{ token, admin }`   (no auth header)
3. `POST /admin/otp/resend {challengeId}` — **changed:** works without a token for a *login* challenge; for
   other admin challenges (account change) the admin token is still required.
4. Lockout: 5 wrong passwords in 15 min lock the username (and 20 per IP) for 60 s, doubling to 15 min.
   Answer: HTTP 429 `TOO_MANY_ATTEMPTS`, header `Retry-After: <s>` and `error.details.retryAfterSeconds` (same number).
   `OTP_WAIT` (resend too early) also carries `details.retryAfterSeconds`.
5. Forgot/reset (already in v1.1): `POST /admin/forgot {username}`, `POST /admin/reset {challengeId, code, newPassword}`.
6. Account change (already in v1.1): `PUT /admin/account {currentPassword, username?, newPassword?, email?}` →
   Challenge (code goes to the **current** admin email) → `PUT /admin/account {challengeId, code}` → `{changed:true}` (all admin sessions end).

## 3. Products
New fields on every Product (public and admin lists/details) and in create/update requests:

| field | meaning |
|---|---|
| `descriptionFormat` | `"paragraph"` (default) or `"bullets"` |
| `descriptionItems` | `string[]` — the bullet items (empty array for paragraphs). Request: when format is `bullets`, send `descriptionItems` (1–20 items, 2–200 chars each); the server stores `description` = items joined with `\n` and returns both |
| `colors` | `[{ name, hex, images: string[] }]` — up to 8 colours, each up to 5 images (relative paths from uploads). `hex` is `#RRGGBB` or `""` |
| `maxPerOrder` | integer ≥ 0. `0` = no extra limit (the limit is the stock). Replaces the old fixed limit of 10 |
| `variants[]` | `{ id, label, sku, stock, color, option }`. `color` is one of `colors[].name` or `""`; `option` is the size / volume / option text or `""`. `label` is computed by the server: `"Black / M"`, `"Black"` or `"M"`. **Request:** send `color` and `option` (+ `stock`, optional `sku`); a legacy variant with only `label` is treated as `option` |
| limits | up to 60 variants; (color, option) must be unique; if the product has colours every variant needs a colour |

`images` is still the general gallery (1–8 paths, required). When a colour has images, the product page shows the
colour's own images when that colour is selected; otherwise the general images.
Image paths must be relative, end in `.jpg .jpeg .png .webp` (or `.svg` for the old seed files) and contain no `..`.

* Catalog `variantLabels` and the `size` filter use `option` (falling back to `label`), so "Black / M" never shows up as a filter value.
* **Unarchive:** `POST /admin/products/{id}/unarchive` → `{ product }` (status becomes `active`). `POST .../archive` is unchanged.
  Archived/draft products are never returned by the public catalog, product page, cart or search.

## 4. Image upload (new)
`POST /api/admin/uploads` — admin token required, body = **raw image bytes** (not JSON, not multipart).
Headers: `Content-Type: image/jpeg | image/png | image/webp`, optional `X-Filename` (display only).
Max 5 MB; the bytes must really be that image type (magic number check); the server picks a random file name.
Response `{ path:"assets/uploads/u-<random>.jpg", size, type }`. Errors: `PAYLOAD_TOO_LARGE` 413, `VALIDATION_ERROR` 400 (field `file`),
`UNAUTHORIZED` 401, `RATE_LIMITED` 429 (60 uploads/hour). Use the returned `path` in `images[]` / `colors[].images[]`.

## 5. Cart and stock (changed)
* `maxQuantity` (cart line) = the variant's stock, or `maxPerOrder` if the owner set one and it is lower. **No fixed 10.**
* `cart/add` and `cart/update` answer `INSUFFICIENT_STOCK` ("Only N left in stock.") when quantity > stock and
  `VALIDATION_ERROR` field `quantity` ("You can buy up to N of this item.") when quantity > `maxPerOrder`.
* Cart items also carry `color` and `option`; `image` is the selected colour's first image when it has one.

## 6. Contact (new / changed)
`config.contact` and `settings.store` carry `whatsapp` next to `email`, `phone`, `address`, `hours`, `instagram`, `facebook`, `tiktok`.
Values are exactly what the owner saved (empty string = not configured; the site must hide empty contact options).
`PUT /admin/settings { store:{ email, phone, whatsapp, ... } }` validates: email format, phone `+?[0-9 ()-]{7,20}`,
whatsapp must be a phone number (`03XXXXXXXXX`, `+92...` or another international number); it is stored in international form `+923001234567`.

## 7. Payments
Methods: `cod`, `easypaisa`, `jazzcash` (+ `card_demo` / `wallet_demo` only when `app_mode` is not production **and** the owner enabled them; they are simulations).

`GET /api/config` → `paymentMethods: [{ key, label, enabled, demo, configured, mode, note }]`
* `enabled` = can be chosen now. For `easypaisa`/`jazzcash`: `configured && owner toggle`.
* `configured:false` → the provider credentials are missing on the server: show the option disabled with `note` ("Pending merchant configuration").
* `mode`: `"sandbox"` or `"live"` for online providers, `null` otherwise. Never any credential.

`GET/PUT /api/admin/settings` → `payments: [{ key, label, enabled, demo, configured, mode, note }]` (same shape; PUT sends `{key, enabled}`).
At least one method that can really be used must stay enabled.

**Order fields (all order responses):** `paymentMethod` (`cod|easypaisa|jazzcash|card_demo|wallet_demo`), `paymentProvider`,
`paymentStatus` ∈ `pay_on_delivery | awaiting_payment | paid | failed | cancelled | paid_demo`, plus new `canPay` (bool),
`paymentReference` (latest transaction reference or null).

**Flow**
1. `POST /api/orders { customer, address, paymentMethod:"jazzcash" }` → `201 { order, payment }`.
   COD: `payment:null`. Online: the order exists with `paymentStatus:"awaiting_payment"`, **is not queued for processing and cannot be confirmed**,
   and `payment = { provider, redirectUrl }`. The browser must `location.href = redirectUrl` (a same-origin URL
   `/api/payments/{ref}/go?t=...`, valid 10 min, single use) which auto-submits to the provider's hosted page.
2. The provider sends the customer back to `/api/payments/jazzcash/return` (POST form) or `/api/payments/easypaisa/return` (GET).
   The server verifies the signature, asks the provider's inquiry API for the final status and only then marks the order `paid`.
   The browser is redirected (303) to `confirmation.html?order=ORD-xxxx&pay=paid|failed|pending|cancelled|error`
   — this query value is **only a hint for the message**; the real status is always read from `GET /api/orders/{id}`.
3. `POST /api/orders/{id}/pay` (customer, own order, `canPay:true`) → `{ order, payment }` — starts a new attempt (retry after failure/cancel/expiry).
4. `POST /api/orders/{id}/payment/refresh` (customer, own order) → `{ order, message }` — asks the provider again about unresolved attempts.
5. Admin: `POST /api/admin/orders/{id}/payment/verify` → `{ order, message }` (same check). There is **no** "mark as paid" action.
6. `changeStatus → confirmed` on an unpaid online order → `422 PAYMENT_NOT_VERIFIED` ("This online order has not been paid yet.").
   `Process Next` only sees paid online orders and COD orders.
7. Errors: `PAYMENT_UNAVAILABLE` 422 (method not configured / disabled), `PAYMENT_NOT_VERIFIED` 422.

## 8. Order status flow for online payments
`new + awaiting_payment` → (verified payment) `new + paid` → queue → `confirmed` … unchanged.
A customer may cancel an unpaid online order while it is `new`. A payment that arrives after cancellation is recorded as `paid`
with the history note "Payment received after cancellation — refund required".
