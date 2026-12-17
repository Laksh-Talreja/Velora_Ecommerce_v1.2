# Velora backend: security and email verification requirements

For the backend developer. These are additions to Section 12 of the frontend specification.
The API routes are listed in `README.md` under "Login and verification".
Nothing here is implemented yet: the current mock only imitates it in the browser.

## 1. Only the right person can change a login
- `PUT /api/admin/account` requires a valid owner token **and** the current password.
- After a change, cancel every owner session and email the owner a notice.
- No other route can create, change or reset the owner login. No customer token works on `/api/admin/*`.
- No built-in `admin123`. Read the first owner password from a server setting and force a change.
- A customer token gives access only to that customer's own data. Take the customer ID from the token,
  never from the request body or address.
- The dashboard can never read or change customer passwords.
- Customer "change password" and "forgot password" do not exist in the frontend yet. Add them later,
  confirmed by an emailed code, on both sides.

## 2. Passwords and sessions
- Store only salted password hashes made with a password-hashing algorithm (Argon2id or bcrypt).
- Tokens are long random values, checked on every request, with an expiry. Logout cancels them.
- Owner: 8 hours at most. Customer: 7 days.
- Block for a while after 5 wrong passwords (per account and per IP address).

## 3. Email verification codes (login and registration)
- The server creates a random 6-digit code and stores only its hash.
- Expires after 5 minutes, works once, 5 wrong tries at most.
- Resend only after 30 seconds, 5 sends at most; also limit codes per email address and IP per day.
- Create a new account only after the code is correct.
- **Never** return the code (`demoCode`) in a response and never write it to logs.
- Always answer `channel: "email"` for now. SMS can be added later (`SMS_OTP` in `js/config.js`).

## 4. Sending the email
Send through SMTP from the server (in C++, libcurl supports SMTP). Options with no monthly fee:
- A separate Gmail account for the store, with 2-Step Verification and an App Password.
  Google limits sending to about 500 emails a day, and does not recommend App Passwords where
  "Sign in with Google" is possible.
- Brevo's free plan, listed at 300 emails a day. Confirm that this covers SMTP/transactional email.

Keep the email password in an environment variable on the server. Never put it in the frontend or in Git.

## 5. General
- HTTPS only.
- The server calculates prices, discounts, stock and totals, and validates every input.
- Never store card numbers or CVV.
- Data files, settings and logs must not be downloadable from the website.
- Take regular backups.
