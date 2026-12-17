# Payments — what works, what is pending, what you must configure

## Status (honest summary)
| Method | State in this package |
|---|---|
| **Cash on Delivery** | Fully working end-to-end (order → queue → admin confirm → delivery). Tested. |
| **JazzCash** | Integration code written and tested **only against a local test double** that I wrote from public documentation. **Never run against the real JazzCash sandbox or live system** (no credentials were available). Shown to customers as "Pending configuration" and disabled until you configure it. |
| **Easypaisa** | Same as JazzCash (Easypay hosted checkout). Never run against the real Easypay system. |

Before going live you MUST run a test payment in the provider's own sandbox and compare the field names, hash rules and
URLs with the documentation the provider gives you. All provider URLs can be overridden by environment variables so you
can correct them without touching code. Field names/hash formats in the code follow the public documentation as I know it;
providers do change these, so treat the integration as "prepared, needs sandbox verification".

## What you need from the providers (merchant onboarding)
* **JazzCash:** a JazzCash merchant account → Merchant ID, Password, Integrity Salt (sandbox first, then live), and your
  return URL registered (`<PUBLIC_BASE_URL>/api/payments/jazzcash/return`).
* **Easypaisa:** an Easypay merchant account → Store ID, Hash Key (16 chars), Account Number, API username/password for the
  inquiry API, and your post-back URL registered (`<PUBLIC_BASE_URL>/api/payments/easypaisa/return`).
* A **public HTTPS address** for the store (`VELORA_PUBLIC_BASE_URL`). `localhost` cannot receive the provider's return.
* Fees: Easypaisa/JazzCash charge merchant fees; nothing here is free to process — ask your provider for the rate card.

## How to configure (never in frontend files)
1. Copy `config/secrets.ini.example` to `config/secrets.ini` (git-ignored) **or** set real environment variables.
2. Fill the `VELORA_JAZZCASH_*` / `VELORA_EASYPAISA_*` values, start with `MODE=sandbox`.
3. Run `bin\velora_server.exe --check-config`, start the server, log in to Admin → Settings → Payments and switch the provider on
   (the switch is refused while credentials are missing).
4. In sandbox mode the payment page shows a "SANDBOX — test payments only, no real money moves" note.

## Safety rules implemented
* An order is **Paid only after the server itself verified it** with the provider (status inquiry API; JazzCash
  `signed_return` mode additionally accepts a correctly signed return). The browser's redirect/success page alone never marks an order paid.
* Amount in the provider's answer must equal the order total; mismatch → not paid.
* Transaction references are unique per attempt; a Paid payment is immutable; replays of the same return are no-ops;
  one order cannot be paid twice; late payment after cancel is flagged for manual refund.
* Online-payment orders sit as "awaiting payment" and are **not** put in the processing queue (and take no stock) until verified paid.
* Secrets are only read from env/`secrets.ini`; they never appear in the frontend, API answers, logs or CSV files (test-verified).
* Admin can "Verify payment" manually per order (asks the provider again; never marks paid by hand).

## Known limits
* Only PKR, no partial refunds, no automatic refunds (refund in the provider portal).
* Stock for online orders is checked at checkout and deducted when the admin confirms the order, so two customers can
  both pay for the last item; the second confirm is refused and must be refunded.
* Verification uses `curl` (present on Windows 10/11).
