// MOCK ONLY: owner login, changing the owner login, and customer verification codes.
// A real backend must do all of this on the server. Code running in a browser can't be truly secure.
import { saveDb } from "./db.js";
import { fail, check } from "./helpers.js";

const DEFAULT_PASSWORD = "admin123";
const HOUR = 3600000;

const randomHex = (bytes = 16) => Array.from(crypto.getRandomValues(new Uint8Array(bytes)), (b) => b.toString(16).padStart(2, "0")).join("");
const randomCode = () => String(100000 + (crypto.getRandomValues(new Uint32Array(1))[0] % 900000));

async function hash(text) {
  if (!crypto.subtle) { // only missing when the site is opened over plain http on a network address
    let h = 5381;
    for (const c of text) h = ((h * 33) ^ c.charCodeAt(0)) >>> 0;
    return "weak-" + h;
  }
  const bytes = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text));
  return Array.from(new Uint8Array(bytes), (b) => b.toString(16).padStart(2, "0")).join("");
}

async function account(db) {
  if (!db.adminAccount) {
    const salt = randomHex(8);
    db.adminAccount = { username: "admin", salt, passwordHash: await hash(salt + DEFAULT_PASSWORD), isDefault: true };
  }
  return db.adminAccount;
}

const publicAdmin = (a) => ({ username: a.username, displayName: "Store Owner", usingDefaultPassword: a.isDefault });

/** Blocks a login for one minute after five wrong passwords. */
function guard(db, key) {
  const entry = ((db.failedLogins ||= {})[key] ||= { count: 0, until: 0 });
  if (entry.until > Date.now()) fail("TOO_MANY_ATTEMPTS", "Too many wrong attempts. Wait one minute and try again.", null, 429);
  return {
    wrong() { if (++entry.count >= 5) Object.assign(entry, { count: 0, until: Date.now() + 60000 }); saveDb(); },
    right() { delete db.failedLogins[key]; }
  };
}

export function isAdminSession(db, token) {
  return Boolean(token && db.adminSessions?.[token] > Date.now());
}

async function adminLogin({ db, body }) {
  const a = await account(db), attempt = guard(db, "admin");
  if (body.username !== a.username || (await hash(a.salt + body.password)) !== a.passwordHash) {
    attempt.wrong();
    fail("INVALID_CREDENTIALS", "Incorrect username or password.", null, 401);
  }
  attempt.right();
  const token = "mock_a_" + randomHex();
  (db.adminSessions ||= {})[token] = Date.now() + 8 * HOUR;
  return { token, admin: publicAdmin(a) };
}

async function changeAccount({ db, body }) {
  const a = await account(db);
  const username = String(body.username || "").trim(), next = String(body.newPassword || "");
  check((await hash(a.salt + body.currentPassword)) === a.passwordHash, "currentPassword", "Current password is incorrect.");
  check(/^[A-Za-z0-9._-]{4,20}$/.test(username), "username", "Use 4 to 20 letters, numbers, dots, dashes or underscores.");
  check(/^(?=.*[A-Za-z])(?=.*\d).{8,}$/.test(next), "newPassword", "Use at least 8 characters with a letter and a number.");
  check(next !== DEFAULT_PASSWORD && next !== body.currentPassword, "newPassword", "Choose a different password.");
  const salt = randomHex(8);
  db.adminAccount = { username, salt, passwordHash: await hash(salt + next), isDefault: false };
  db.adminSessions = {}; // everyone signs in again
  return { changed: true };
}

// ---------- customer verification codes ----------
const maskEmail = (email) => email.replace(/^(.).*(@.*)$/, "$1***$2");
const maskPhone = (phone) => phone.slice(0, 4) + "*****" + phone.slice(-2);

function send(challenge, channel) {
  Object.assign(challenge, { channel, code: randomCode(), expiresAt: Date.now() + 300000, sentAt: Date.now(), attempts: 0, sends: (challenge.sends || 0) + 1 });
}

const challengeView = (id, c) => ({
  otpRequired: true, challengeId: id, channel: c.channel, sentTo: c.channel === "sms" ? maskPhone(c.phone) : maskEmail(c.email),
  resendAfterSeconds: 30,
  demoCode: c.code // DEMO ONLY: nothing is really sent. A real backend never returns the code.
});

/** Starts a verification step. data is { email, phone, customerId } or { email, phone, newCustomer }. */
export function startChallenge(db, data) {
  const id = "otp_" + randomHex(12);
  const challenge = { ...data };
  send(challenge, "email");
  (db.challenges ||= {})[id] = challenge;
  return challengeView(id, challenge);
}

function findChallenge(db, id) {
  return db.challenges?.[id] || fail("OTP_EXPIRED", "This verification has ended. Please start again.", null, 400);
}

function resend({ db, body }) {
  const c = findChallenge(db, body.challengeId);
  const channel = body.channel === "sms" ? "sms" : "email";
  if (channel === c.channel && Date.now() - c.sentAt < 30000) fail("OTP_WAIT", "Please wait a few seconds before asking for another code.", null, 429);
  if (c.sends >= 5) { delete db.challenges[body.challengeId]; saveDb(); fail("OTP_EXPIRED", "Too many codes requested. Please start again.", null, 400); }
  send(c, channel);
  return challengeView(body.challengeId, c);
}

/** Checks the code. Returns the challenge once it is correct. */
export function useChallenge(db, id, code) {
  const c = findChallenge(db, id);
  if (c.expiresAt < Date.now()) fail("OTP_INVALID", "This code has expired. Ask for a new one.", "code", 400);
  if (c.code !== String(code || "").trim()) {
    c.attempts++;
    if (c.attempts >= 5) { delete db.challenges[id]; saveDb(); fail("OTP_EXPIRED", "Too many wrong codes. Please start again.", null, 400); }
    saveDb();
    fail("OTP_INVALID", `That code isn't correct. ${5 - c.attempts} attempts left.`, "code", 400);
  }
  delete db.challenges[id];
  return c;
}

export { guard };

export const authRoutes = [
  ["POST", /^\/admin\/login$/, adminLogin],
  ["GET", /^\/admin\/me$/, async ({ db }) => ({ admin: publicAdmin(await account(db)) })],
  ["POST", /^\/admin\/logout$/, ({ db, headers }) => { delete db.adminSessions?.[(headers.Authorization || "").replace("Bearer ", "")]; return { loggedOut: true }; }],
  ["PUT", /^\/admin\/account$/, changeAccount],
  ["POST", /^\/auth\/otp\/resend$/, resend]
];
