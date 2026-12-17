# Velora — Frontend

Online store and owner dashboard built with plain HTML, CSS and JavaScript (ES modules).
There is no build step and nothing to install.

## Run it

The pages use JavaScript modules, so open them through a small local server
(double-clicking an HTML file will not work).

    cd frontend
    python -m http.server 8000      # use python3 on macOS/Linux

- Store: http://localhost:8000/
- Owner dashboard: http://localhost:8000/admin/login.html

The store has no link to the dashboard. Type `/admin/` after the address to open it.
Hiding the link is not security: real protection comes from the backend login.

VS Code's "Live Server" extension also works.

## Demo logins

| Who      | Login                                                        | Password    |
|----------|--------------------------------------------------------------|-------------|
| Owner    | admin                                                        | admin123 (change it in Settings) |
| Customer | ayesha@example.com, bilal@example.com, sana@example.com      | velora123   |

Discount codes: `VELORA10`, `WELCOME500`, `EXPIRED20` (shows the "expired" message).

## Login and verification

- The owner changes the dashboard username and password in **Settings > Owner login**.
- The owner is signed out when the tab is closed, after 15 minutes of inactivity, or after 8 hours.
- Customers enter a 6-digit code after login or registration. **In demo mode the code is shown
  on screen: no email or SMS is sent.**
- Forgot the owner password while testing? `resetMockData()` restores the demo logins.
- **This is not real security.** The mock runs in the browser and can be bypassed with developer tools.

### What the backend must provide (additions to Section 12 of the specification)

| Route | Body | Returns |
|---|---|---|
| `POST /api/auth/login`, `/register` | as before | `{otpRequired, challengeId, channel, sentTo, resendAfterSeconds}` |
| `POST /api/auth/otp/verify` | `{challengeId, code}` | `{token, expiresAt, customer, cart}` |
| `POST /api/auth/otp/resend` | `{challengeId, channel: "email" or "sms"}` | same as login |
| `PUT /api/admin/account` | `{currentPassword, username, newPassword}` | `{changed: true}` |
| `GET /api/admin/me` | | `{admin: {username, displayName, usingDefaultPassword}}` |

Full requirements for the backend developer: **`BACKEND_SECURITY.md`**.

Error codes: `INVALID_CREDENTIALS`, `TOO_MANY_ATTEMPTS`, `OTP_INVALID` (field `code`), `OTP_EXPIRED`, `OTP_WAIT`.
The backend must hash passwords, check every token, limit attempts, send codes through an email or SMS
service and never return `demoCode`.

## Mock data

The mock API (`js/api/mock/`) saves its data in your browser's localStorage.
To start fresh, run `resetMockData()` in the browser console and reload.

## Connecting the C++ backend

Set `USE_MOCK: false` in `js/config.js`. The pages call the same functions in `js/api/`,
which then send real requests to `/api` (serve this folder from the same server).
Test each page against the real backend, because only the mock has been tested.

## Folders

    *.html, admin/*.html   one file per page
    css/                   design tokens, shared styles, customer, admin, print
    js/core/               small helpers (DOM, formatting, validation, session)
    js/api/                every request to the backend; js/api/mock/ is the stand-in
    js/components/         reusable pieces of the interface
    js/pages/              one script per page
    assets/                logo, images, fonts, vendor libraries

## Things to know

- The theme is dark black and gold. All colours are in `css/tokens.css`.
- The promo banner percentage and its discount code are kept equal from the dashboard.
- `assets/vendor/chart.js` is a small chart script written for this project, not the
  official Chart.js. It accepts the same format for line and bar charts, so you can
  replace it with Chart.js 4 (`chart.umd.js`) under the same file name.
- `assets/vendor/lucide.js` contains only the Lucide-style icons this project uses.
- Fonts load from Google Fonts. Offline, the system font is used.
- Product pictures are placeholder artwork. Replace them with real photos.
- Payments: Cash on Delivery works fully. Easypaisa and JazzCash send the customer to the provider's own page and the
  backend verifies the result; they stay disabled ("Pending merchant configuration") until credentials are set on the
  server (see README_PAYMENTS.md). Card/wallet demo methods only exist when the backend offers them. Card and wallet
  numbers are never stored or sent.
- Sign-in codes (customer, owner login, password reset) are emailed by the backend and never shown on the page. Without
  SMTP configured the backend prints the simulated email in its console.
- Product photos are uploaded from the admin product form (JPEG/PNG/WebP, 5 MB each) and saved by the backend under
  `assets/uploads/`; colours can have their own photo gallery.
- Contact details (email, phone, WhatsApp, address, hours) come from Admin > Settings; empty ones are hidden.
- Backup and Staff & Permissions are marked "Coming soon".
