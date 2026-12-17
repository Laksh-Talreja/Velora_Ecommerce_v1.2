#!/usr/bin/env python3
"""Tests for the v1.2 features: admin login code, lockout, uploads, product description/colours/variants, unarchive,
stock-based cart limits, contact settings and the payment state machine.

IMPORTANT about payments: the Easypaisa / JazzCash servers are replaced by a LOCAL TEST DOUBLE (a tiny Python HTTP
server answering the provider "inquiry" calls). These tests prove OUR logic (signature check, amount check, paid only after
the provider says so, idempotency). They do NOT prove that the real providers accept our requests.
Usage: python3 tests/run_feature_tests.py [path-to-velora_server]"""
import base64, hashlib, hmac, json, os, re, shutil, subprocess, sys, tempfile, threading, time, urllib.parse, urllib.request, urllib.error
from http.server import BaseHTTPRequestHandler, HTTPServer
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives import padding

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin", "velora_server")
PORT, MOCK_PORT = 18090, 18091
tmp = tempfile.mkdtemp(prefix="velora_feat_")
for d in ("data", "config", "frontend"): shutil.copytree(os.path.join(ROOT, d), os.path.join(tmp, d))
p = os.path.join(tmp, "config/settings.ini")
ini = open(p).read().replace("port=8080", "port=%d" % PORT).replace("mail_mode=smtp", "mail_mode=console").replace("pay_jazzcash=false", "pay_jazzcash=true").replace("pay_easypaisa=false", "pay_easypaisa=true")
open(p, "w").write(ini)
ADMIN_EMAIL = "owner@example.com"
env = dict(os.environ, VELORA_ADMIN_PASSWORD="Owner12345")
subprocess.run([BIN, "--setup-admin"], cwd=tmp, env=env, input="owner1\nStore Owner\n%s\n" % ADMIN_EMAIL, text=True, capture_output=True)
LOGFILE = os.path.join(tmp, "server.log"); log = open(LOGFILE, "w")

# ---------- local test double for the provider inquiry APIs ----------
MOCK = {"jazz": {}, "easy": {}}      # txnRef -> response dict (default: pending)
MOCK_CALLS = []
SLOW = set()      # references for which the provider test double answers after 3 seconds
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()
        MOCK_CALLS.append((self.path, body, dict(self.headers)))
        if any(r in body for r in SLOW): time.sleep(3)
        if self.path.startswith("/jazz"):
            f = dict(urllib.parse.parse_qsl(body)); r = MOCK["jazz"].get(f.get("pp_TxnRefNo"), {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "124", "pp_Status": "Pending"})
        else:
            f = json.loads(body); r = MOCK["easy"].get(f.get("orderId"), {"responseCode": "0000", "transactionStatus": "PENDING"})
        out = json.dumps(r).encode(); self.send_response(200); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(out))); self.end_headers(); self.wfile.write(out)
mock = HTTPServer(("127.0.0.1", MOCK_PORT), H); threading.Thread(target=mock.serve_forever, daemon=True).start()

SALT = "test-salt-123"; HASHKEY = "0123456789abcdef"
senv = dict(os.environ, VELORA_PUBLIC_BASE_URL="http://127.0.0.1:%d" % PORT,
            VELORA_JAZZCASH_MODE="sandbox", VELORA_JAZZCASH_MERCHANT_ID="MC1234", VELORA_JAZZCASH_PASSWORD="jpass", VELORA_JAZZCASH_INTEGRITY_SALT=SALT,
            VELORA_JAZZCASH_INQUIRY_URL="http://127.0.0.1:%d/jazz" % MOCK_PORT,
            VELORA_EASYPAISA_MODE="sandbox", VELORA_EASYPAISA_STORE_ID="9999", VELORA_EASYPAISA_HASH_KEY=HASHKEY, VELORA_EASYPAISA_ACCOUNT_NUM="0300000000",
            VELORA_EASYPAISA_USERNAME="euser", VELORA_EASYPAISA_PASSWORD="epass", VELORA_EASYPAISA_INQUIRY_URL="http://127.0.0.1:%d/easy" % MOCK_PORT)
srv = None
def start(with_creds):
    global srv
    srv = subprocess.Popen([BIN], cwd=tmp, stdout=log, stderr=log, env=(senv if with_creds else {k: v for k, v in os.environ.items() if not k.startswith("VELORA_")}))
    time.sleep(1.5)
BASE = "http://127.0.0.1:%d" % PORT
passed = failed = 0

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a, **k): return None
opener = urllib.request.build_opener(NoRedirect)

def call(method, path, body=None, token=None, sid=None, headers=None, raw=None, ctype="application/json"):
    h = {"Content-Type": ctype}
    if token: h["Authorization"] = "Bearer " + token
    if sid: h["X-Session-Id"] = sid
    h.update(headers or {})
    data = raw if raw is not None else (json.dumps(body).encode() if body is not None else None)
    req = urllib.request.Request(BASE + path, data=data, method=method, headers=h)
    try: r = opener.open(req, timeout=20); status, text, hd = r.status, r.read(), r.headers
    except urllib.error.HTTPError as e: status, text, hd = e.code, e.read(), e.headers
    try: js = json.loads(text)
    except Exception: js = None
    return status, js, text, hd
def api(method, path, body=None, **kw): return call(method, "/api" + path, body, **kw)
def code(js): return (js or {}).get("error", {}).get("code")
def check(name, cond, extra=""):
    global passed, failed
    if cond: passed += 1
    else: failed += 1; print("FAIL:", name, str(extra)[:400])

def otp(to):
    for _ in range(30):
        txt = open(LOGFILE, errors="replace").read()
        for blk in reversed(txt.split("===== SIMULATED EMAIL =====")):
            if ("To: " + to + "\n") in blk:
                m = re.search(r"\b(\d{6})\b", blk)
                if m: return m.group(1)
        time.sleep(0.1)
    return "000000"
def adminlogin(user="owner1", pw="Owner12345"):
    s, j, _, _ = api("POST", "/admin/login", {"username": user, "password": pw})
    if s != 200 or not j["data"].get("otpRequired"): return s, j
    return api("POST", "/admin/otp/verify", {"challengeId": j["data"]["challengeId"], "code": otp(ADMIN_EMAIL)})[:2]
def customer(email, pw="velora123", sid=None):
    sid = sid or "s_" + hashlib.md5(email.encode()).hexdigest()[:16]
    s, j, _, _ = api("POST", "/auth/login", {"email": email, "password": pw}, sid=sid); assert s == 200, (s, j)
    s, j, _, _ = api("POST", "/auth/otp/verify", {"challengeId": j["data"]["challengeId"], "code": otp(email)}, sid=sid); assert s == 200, (s, j)
    return j["data"]["token"]

PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==")
ORDER = {"customer": {"name": "Ayesha K", "phone": "03001234567", "email": "a@a.com"}, "address": {"city": "Karachi", "line": "House 12 Street 4 DHA", "postalCode": "75500"}}
def jazz_hash(fields):
    msg = SALT + "".join("&" + v for k, v in sorted(fields.items()) if k != "pp_SecureHash" and v != "")
    return hmac.new(SALT.encode(), msg.encode(), hashlib.sha256).hexdigest().upper()

try:
    start(False)       # ---------------- run 1: NO payment credentials ----------------
    # ---- admin login with e-mailed code ----
    s, j, _, _ = api("POST", "/admin/login", {"username": "owner1", "password": "wrongpass1"}); check("admin wrong password", s == 401)
    s, j, _, _ = api("POST", "/admin/login", {"username": "owner1", "password": "Owner12345"})
    check("login gives a challenge, NOT a token", s == 200 and j["data"]["otpRequired"] and "token" not in j["data"] and "demoCode" not in json.dumps(j), j)
    cid = j["data"]["challengeId"]
    s, j2, _, _ = api("POST", "/admin/otp/resend", {"challengeId": cid}); check("resend too soon (no token needed for login challenge)", s == 429 and code(j2) == "OTP_WAIT", j2)
    s, j2, _, _ = api("POST", "/admin/otp/verify", {"challengeId": cid, "code": "000000" if otp(ADMIN_EMAIL) != "000000" else "111111"}); check("wrong admin code", s == 400 and code(j2) == "OTP_INVALID", j2)
    s, j2, _, _ = api("POST", "/admin/otp/verify", {"challengeId": cid, "code": otp(ADMIN_EMAIL)}); check("right admin code -> token", s == 200 and j2["data"]["token"], j2)
    AT = j2["data"]["token"]
    s, j2, _, _ = api("POST", "/admin/otp/verify", {"challengeId": cid, "code": otp(ADMIN_EMAIL)}); check("admin code is one-time", s == 400, j2)
    s, j2, _, _ = api("POST", "/auth/otp/verify", {"challengeId": api("POST", "/admin/login", {"username": "owner1", "password": "Owner12345"})[1]["data"]["challengeId"], "code": otp(ADMIN_EMAIL)})
    check("admin challenge cannot be used on the customer endpoint", s == 400, j2)
    # ---- admin forgot / reset ----
    s, j, _, _ = api("POST", "/admin/forgot", {"username": "owner1"}); check("admin forgot", s == 200 and j["data"]["challengeId"], j)
    s, j3, _, _ = api("POST", "/admin/forgot", {"username": "nobody"}); check("admin forgot same shape for unknown user", s == 200 and set(j["data"]) == set(j3["data"]), j3)
    fc = j["data"]["challengeId"]
    s, j2, _, _ = api("POST", "/admin/otp/resend", {"challengeId": fc}); check("tokenless resend works for reset challenge (rate limited)", s in (200, 429), j2)
    s, j2, _, _ = api("POST", "/admin/reset", {"challengeId": fc, "code": otp(ADMIN_EMAIL), "newPassword": "weak"}); check("admin reset weak password", s == 400, j2)
    s, j2, _, _ = api("POST", "/admin/reset", {"challengeId": fc, "code": otp(ADMIN_EMAIL), "newPassword": "Reset12345"}); check("admin reset ok", s == 200, j2)
    s, j2 = adminlogin("owner1", "Owner12345"); check("old admin password dead after reset", s == 401, j2)
    s, j2 = adminlogin("owner1", "Reset12345"); check("new admin password works", s == 200, j2); AT = j2["data"]["token"]
    # ---- upload ----
    s, j, _, _ = api("POST", "/admin/uploads", raw=b"x" * 1000, ctype="image/png"); check("upload without login 401", s == 401)
    s, j, _, _ = api("POST", "/admin/uploads", raw=b"x" * 1_000_000, ctype="image/png"); check("1 MB unauthenticated upload rejected BEFORE reading", s == 401, s)
    tk = customer("ayesha@example.com")
    s, j, _, _ = api("POST", "/admin/uploads", raw=PNG, ctype="image/png", token=tk); check("customer cannot upload", s == 401)
    s, j, _, _ = api("POST", "/admin/uploads", raw=PNG, ctype="image/png", token=AT); check("png upload ok", s == 201 and re.fullmatch(r"assets/uploads/u-[0-9a-f]{16,}\.png", j["data"]["path"]), j)
    up = j["data"]["path"]
    s, _, t, h = call("GET", "/" + up); check("uploaded image is served", s == 200 and t[:4] == b"\x89PNG" and "image/png" in h.get("Content-Type", ""), h.get("Content-Type"))
    s, j, _, _ = api("POST", "/admin/uploads", raw=b"<svg xmlns='http://www.w3.org/2000/svg'><script>alert(1)</script></svg>", ctype="image/svg+xml", token=AT); check("svg upload rejected", s == 400)
    s, j, _, _ = api("POST", "/admin/uploads", raw=b"this is not an image at all", ctype="image/png", token=AT); check("fake png (text) rejected by magic bytes", s == 400, j)
    s, j, _, _ = api("POST", "/admin/uploads", raw=PNG, ctype="image/jpeg", token=AT); check("content-type/bytes mismatch rejected", s == 400, j)
    s, j, _, _ = api("POST", "/admin/uploads", raw=PNG, ctype="text/html", token=AT); check("html type rejected", s == 400)
    s, j, _, _ = api("POST", "/admin/uploads", raw=PNG + b"\0" * (5 * 1024 * 1024), ctype="image/png", token=AT); check("over 5MB rejected 413", s == 413, s)
    # ---- products: bullets, colours, variants ----
    base = {"sku": "VL-W-900", "name": "Test Watch", "category": "watches", "shortDescription": "A test", "price": 25000, "status": "active", "images": [up], "specs": [], "relatedIds": []}
    watch = dict(base, descriptionFormat="bullets", descriptionItems=["Sapphire glass", "Water resistant to 50m", "  ", "Leather strap"], variantType="color",
                 colors=[{"name": "Black", "hex": "#111111", "images": [up]}, {"name": "Gold", "hex": "#C9A24D", "images": [up, up]}],
                 variants=[{"color": "Black", "option": "", "stock": 21}, {"color": "Gold", "option": "", "stock": 3}])
    s, j, _, _ = api("POST", "/admin/products", watch, token=AT); check("create bullet+colour product", s == 201, j)
    P = j["data"]["product"]; pid = P["id"]
    check("bullets stored as separate items (blank ignored)", P["descriptionFormat"] == "bullets" and P["descriptionItems"] == ["Sapphire glass", "Water resistant to 50m", "Leather strap"], P)
    check("colours keep their own images", [c["name"] for c in P["colors"]] == ["Black", "Gold"] and len(P["colors"][1]["images"]) == 2, P["colors"])
    check("variant labels built from colour/option", sorted(v["label"] for v in P["variants"]) == ["Black", "Gold"], P["variants"])
    vid = {v["color"]: v["id"] for v in P["variants"]}
    s, j, _, _ = api("GET", "/products/" + pid + "?track=0"); check("public product shows bullets+colours", s == 200 and j["data"]["product"]["descriptionItems"][0] == "Sapphire glass" and len(j["data"]["product"]["colors"]) == 2, j)
    s, j, _, _ = api("PUT", "/admin/products/" + pid, dict(watch, name="Test Watch 2"), token=AT); check("edit keeps bullets/colours", s == 200 and j["data"]["product"]["descriptionItems"] == ["Sapphire glass", "Water resistant to 50m", "Leather strap"] and len(j["data"]["product"]["colors"]) == 2, j)
    s, j, _, _ = api("GET", "/admin/products/" + pid, token=AT); check("admin get returns bullet format for the form", s == 200 and j["data"]["product"]["descriptionFormat"] == "bullets", j)
    for name, body, field in [("no bullets", dict(watch, sku="VL-W-901", descriptionItems=["", " "]), "descriptionItems"),
                              ("short paragraph", dict(watch, sku="VL-W-902", descriptionFormat="paragraph", description="too short"), "description"),
                              ("unknown colour in variant", dict(watch, sku="VL-W-903", variants=[{"color": "Pink", "stock": 1}]), "variants[0].color"),
                              ("negative stock", dict(watch, sku="VL-W-904", variants=[{"color": "Black", "stock": -1}]), "variants[0].stock"),
                              ("bad price", dict(watch, sku="VL-W-905", price=0), "price"),
                              ("path traversal image", dict(watch, sku="VL-W-906", images=["../config/settings.ini"]), "images[0]"),
                              ("html image", dict(watch, sku="VL-W-907", images=["assets/x.html"]), "images[0]"),
                              ("bad colour code", dict(watch, sku="VL-W-908", colors=[{"name": "Black", "hex": "red", "images": []}]), "colors[0].hex")]:
        s, j, _, _ = api("POST", "/admin/products", body, token=AT)
        check("validation: " + name, s in (400, 422) and (j["error"].get("field") or "").startswith(field.split("[")[0]), j)
    s, j, _, _ = api("POST", "/admin/products", dict(watch, sku="VL-W-910", name="Para", descriptionFormat="paragraph", description="A plain paragraph description long enough to pass.", descriptionItems=[], colors=[{"name": "Black", "hex": "", "images": []}], variants=[{"color": "Black", "stock": 2}]), token=AT)
    check("paragraph product ok", s == 201 and j["data"]["product"]["descriptionFormat"] == "paragraph", j)
    s, j, _, _ = api("POST", "/admin/products", dict(base, sku="VL-C-900", name="Tee", category="clothing", description="A cotton tee for everyday wear, soft and light.", variantType="size", colors=[{"name": "Black", "hex": "#000000", "images": [up]}, {"name": "White", "hex": "#ffffff", "images": [up]}],
        variants=[{"color": "Black", "option": s_, "stock": 5} for s_ in ("M", "L")] + [{"color": "White", "option": "M", "stock": 0}]), token=AT)
    check("clothing: colour x size variants", s == 201 and sorted(v["label"] for v in j["data"]["product"]["variants"]) == ["Black / L", "Black / M", "White / M"], j)
    tee = j["data"]["product"]
    s, j, _, _ = api("GET", "/products?category=clothing&size=M&pageSize=100"); check("size filter still works with colour variants", s == 200, j)
    # ---- archive / unarchive ----
    s, j, _, _ = api("POST", "/admin/products/%s/archive" % pid, {}, token=AT); check("archive", s == 200)
    s, j, _, _ = api("GET", "/products/" + pid); check("archived hidden from storefront", s == 404)
    s, j, _, _ = api("GET", "/products?pageSize=100"); check("archived not in listing", all(p["id"] != pid for p in j["data"]["items"]))
    s, j, _, _ = api("POST", "/admin/products/%s/unarchive" % pid, {}, token=AT); check("unarchive", s == 200 and j["data"]["product"]["status"] == "active", j)
    s, j, _, _ = api("GET", "/products/" + pid + "?track=0"); check("unarchived product visible again", s == 200)
    s, j, _, _ = api("POST", "/admin/products/%s/unarchive" % pid, {}, token=tk); check("customer cannot unarchive", s == 401)
    # ---- cart limits: stock, not 7 / 10 ----
    G = "s_" + "f" * 16
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": vid["Black"], "quantity": 21}, sid=G); check("stock 21 -> can add 21", s == 200, j)
    cart = j["data"].get("cart", j["data"]); it = cart["items"][0]
    check("cart line max = stock (21), colour image used", it["maxQuantity"] == 21 and it["quantity"] == 21 and it.get("color") == "Black" and it["image"] == up, it)
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": vid["Black"], "quantity": 1}, sid=G); check("22nd unit rejected (INSUFFICIENT_STOCK)", s == 422 and code(j) == "INSUFFICIENT_STOCK", j)
    s, j, _, _ = api("POST", "/cart/update", {"productId": pid, "variantId": vid["Black"], "quantity": 22}, sid=G); check("update to 22 rejected", s == 422, j)
    s, j, _, _ = api("POST", "/cart/update", {"productId": pid, "variantId": vid["Black"], "quantity": 12}, sid=G); check("update to 12 ok (no fixed cap of 10)", s == 200, j)
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": vid["Gold"], "quantity": 3}, sid=G); check("each variant has its own stock (Gold 3)", s == 200, j)
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": vid["Gold"], "quantity": 1}, sid=G); check("Gold 4th rejected", s == 422, j)
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": "nonexistent", "quantity": 1}, sid=G); check("unknown variant rejected", s in (400, 404, 422), j)
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": vid["Black"], "quantity": 0}, sid=G); check("zero quantity rejected", s in (400, 422))
    s, j, _, _ = api("POST", "/cart/add", {"productId": tee["id"], "variantId": [v["id"] for v in tee["variants"] if v["label"] == "White / M"][0], "quantity": 1}, sid=G); check("out-of-stock variant rejected", s == 422 and code(j) in ("OUT_OF_STOCK", "INSUFFICIENT_STOCK"), j)
    s, j, _, _ = api("PUT", "/admin/products/" + pid, dict(watch, maxPerOrder=5), token=AT); check("owner purchase limit saved", s == 200 and j["data"]["product"]["maxPerOrder"] == 5, j)
    G2 = "s_" + "9" * 16
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": vid["Black"], "quantity": 6}, sid=G2); check("limit 5: 6 rejected", s in (400, 422) and j["error"]["field"] == "quantity", j)
    s, j, _, _ = api("POST", "/cart/add", {"productId": pid, "variantId": vid["Black"], "quantity": 5}, sid=G2); check("limit 5: 5 ok, maxQuantity 5", s == 200 and (j["data"].get("cart", j["data"]))["items"][0]["maxQuantity"] == 5, j)
    # ---- contact settings ----
    s, j, _, _ = api("GET", "/config"); c = j["data"]["contact"]
    check("no invented contact details by default", c.get("email", "") == "" and c.get("phone", "") == "" and c.get("whatsapp", "") == "", c)
    s, j, _, _ = api("GET", "/admin/settings", token=AT); st = j["data"]
    s, j, _, _ = api("PUT", "/admin/settings", dict(st, store=dict(st["store"], email="shop@example.com", phone="0300 1112233", whatsapp="0300-1112233")), token=AT); check("owner saves contact", s == 200, j)
    s, j, _, _ = api("GET", "/config"); c = j["data"]["contact"]; check("config shows contact, whatsapp canonical +92", c["email"] == "shop@example.com" and c["whatsapp"] == "+923001112233" and c["phone"] == "+923001112233", c)
    s, j, _, _ = api("PUT", "/admin/settings", dict(st, store=dict(st["store"], whatsapp="abc")), token=AT); check("bad whatsapp rejected", s == 400, j)
    s, j, _, _ = api("PUT", "/admin/settings", dict(st, store=dict(st["store"], email="not-an-email")), token=AT); check("bad store email rejected", s == 400, j)
    s, j, _, _ = api("PUT", "/admin/settings", st, token=tk); check("customer cannot change settings", s == 401)
    s, j, _, _ = api("PUT", "/admin/settings", dict(st, payments=[dict(m, enabled=True) for m in st["payments"]]), token=AT); check("owner cannot switch on an unconfigured provider", s == 400, j)
    # ---- payments with NO credentials ----
    pm = {m["key"]: m for m in api("GET", "/config")[1]["data"]["paymentMethods"]}
    check("COD ready", pm["cod"]["enabled"] and pm["cod"]["configured"], pm)
    check("Easypaisa/JazzCash pending configuration (not enabled)", not pm["easypaisa"]["enabled"] and not pm["easypaisa"]["configured"] and not pm["jazzcash"]["enabled"] and "Pending configuration" in pm["jazzcash"]["note"], pm)
    check("demo methods are off by default", "card_demo" not in pm and "wallet_demo" not in pm, list(pm))
    tk = customer("ayesha@example.com")
    api("POST", "/cart/add", {"productId": tee["id"], "variantId": [v["id"] for v in tee["variants"] if v["label"] == "Black / M"][0], "quantity": 1}, token=tk)
    for meth in ("easypaisa", "jazzcash"):
        s, j, _, _ = api("POST", "/orders", dict(ORDER, paymentMethod=meth), token=tk); check(meth + " order refused without credentials", s == 422 and code(j) == "PAYMENT_UNAVAILABLE", j)
    s, j, _, _ = api("POST", "/orders", dict(ORDER, paymentMethod="card_demo"), token=tk); check("demo card refused when off", s in (400, 422), j)
    s, j, _, _ = api("POST", "/orders", dict(ORDER, paymentMethod="cod"), token=tk)
    o = j["data"]["order"]; check("COD order: Pending / pay_on_delivery, no payment redirect", s == 201 and o["status"] == "new" and o["paymentStatus"] == "pay_on_delivery" and not o["canPay"] and not j["data"].get("payment"), j)
    s, j, _, _ = api("GET", "/admin/orders/queue", token=AT); check("COD order is in the processing queue", any(x["id"] == o["id"] for x in j["data"]["items"]))
    s, j, _, _ = api("POST", "/orders/%s/pay" % o["id"], {}, token=tk); check("cannot 'pay' a COD order", s == 422)
    s, j, _, _ = api("POST", "/payments/jazzcash/return", raw=b"pp_TxnRefNo=NOPE&pp_ResponseCode=000", ctype="application/x-www-form-urlencoded"); check("return for unknown ref changes nothing (303 to error)", s == 303)
    # ---- lockout: Retry-After header equals details.retryAfterSeconds ----
    for i in range(5): s, j, _, h = api("POST", "/admin/login", {"username": "owner1", "password": "bad%d" % i})
    s, j, _, h = api("POST", "/admin/login", {"username": "owner1", "password": "Reset12345"})
    ra = int(h.get("Retry-After", "0")); check("lockout: 429 TOO_MANY_ATTEMPTS", s == 429 and code(j) == "TOO_MANY_ATTEMPTS", j)
    check("lockout: Retry-After header present and equals details.retryAfterSeconds", ra > 0 and abs(ra - j["error"]["details"]["retryAfterSeconds"]) <= 1, (ra, j))
    time.sleep(2)
    s, j, _, h = api("POST", "/admin/login", {"username": "owner1", "password": "Reset12345"}); ra2 = int(h.get("Retry-After", "0"))
    check("lockout countdown decreases with real time (server-driven)", 0 < ra2 < ra, (ra, ra2))
    srv.terminate(); srv.wait(); time.sleep(0.5)

    # ---------------- run 2: WITH (test) credentials + provider test double ----------------
    start(True)
    s, j = adminlogin("owner1", "Reset12345"); check("admin login after restart (lockout is per-run memory)", s == 200, j); AT = j["data"]["token"]
    s, j, _, _ = api("GET", "/admin/settings", token=AT); st = j["data"]
    pm = {m["key"]: m for m in api("GET", "/config")[1]["data"]["paymentMethods"]}
    check("configured but switched OFF -> not offered to customers", not pm["jazzcash"]["enabled"] and pm["jazzcash"]["configured"], pm)
    s, j, _, _ = api("PUT", "/admin/settings", dict(st, payments=[dict(m, enabled=(m["key"] in ("cod", "easypaisa", "jazzcash"))) for m in st["payments"]]), token=AT); check("owner switches providers on", s == 200, j)
    pm = {m["key"]: m for m in api("GET", "/config")[1]["data"]["paymentMethods"]}
    check("providers configured -> shown as sandbox", pm["jazzcash"]["configured"] and pm["jazzcash"]["mode"] == "sandbox" and "SANDBOX" in pm["jazzcash"]["note"], pm)
    check("config never leaks credentials", all(x not in json.dumps(pm) for x in ("jpass", SALT, HASHKEY, "epass")))
    s, j, _, _ = api("GET", "/admin/settings", token=AT); check("admin settings never leak credentials", all(x not in json.dumps(j) for x in ("jpass", SALT, HASHKEY, "epass")))
    tk = customer("ayesha@example.com"); tk2 = customer("bilal@example.com")
    tee_v = [v["id"] for v in tee["variants"] if v["label"] == "Black / M"][0]
    def place(method, token=tk, qty=1):
        api("POST", "/cart/clear", {}, token=token); api("POST", "/cart/add", {"productId": tee["id"], "variantId": tee_v, "quantity": qty}, token=token)
        return api("POST", "/orders", dict(ORDER, paymentMethod=method), token=token)
    s, j, _, _ = place("jazzcash"); check("jazzcash order created awaiting_payment", s == 201 and j["data"]["order"]["paymentStatus"] == "awaiting_payment" and j["data"]["order"]["canPay"], j)
    o = j["data"]["order"]; oid = o["id"]; red = j["data"]["payment"]["redirectUrl"]; ref = o["paymentReference"]
    check("redirect url is local, one-time, ref <= 20 alnum", red.startswith("/api/payments/%s/go?t=" % ref) and re.fullmatch(r"[A-Z0-9]{1,20}", ref), (red, ref))
    s, j, _, _ = api("GET", "/admin/orders/queue", token=AT); check("unpaid online order NOT in queue", all(x["id"] != oid for x in j["data"]["items"]))
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % oid, {"status": "confirmed"}, token=AT); check("cannot confirm unpaid online order (PAYMENT_NOT_VERIFIED)", s == 422 and code(j) == "PAYMENT_NOT_VERIFIED", j)
    s, j, _, _ = api("POST", "/admin/orders/process-next", {}, token=AT)
    check("process-next does not take the unpaid order", not (s == 200 and j["data"]["order"]["id"] == oid), j)
    s, _, t, h = call("GET", red.replace("t=", "t=x")); check("wrong redirect token rejected", s == 404)
    s, _, t, h = call("GET", red); html = t.decode()
    fields = dict(re.findall(r'name="([^"]+)" value="([^"]*)"', html))
    check("redirect page: form to sandbox JazzCash, labelled SANDBOX", s == 200 and 'action="https://sandbox.jazzcash.com.pk/' in html and "SANDBOX" in html, html[:300])
    check("redirect page: own CSP only allows the provider as form target", "form-action https://sandbox.jazzcash.com.pk" in h.get("Content-Security-Policy", ""), h.get("Content-Security-Policy"))
    check("redirect form: amount in paisa, return url, correct secure hash", fields.get("pp_Amount") == str(o["total"] * 100) and fields["pp_ReturnURL"].endswith("/api/payments/jazzcash/return") and fields["pp_SecureHash"] == jazz_hash(fields), fields)
    check("redirect page: no password/salt in the browser form except what the provider form needs", SALT not in html)
    s, _, t, h = call("GET", red); check("redirect link is single use", s == 410)
    def jret(extra, ref_=ref, amount=None):
        f = {"pp_TxnRefNo": ref_, "pp_Amount": str(amount if amount is not None else o["total"] * 100), "pp_ResponseCode": "000", "pp_ResponseMessage": "Thank you"}; f.update(extra)
        f["pp_SecureHash"] = extra.get("pp_SecureHash") or jazz_hash(f)
        return call("POST", "/api/payments/jazzcash/return", raw=urllib.parse.urlencode(f).encode(), ctype="application/x-www-form-urlencoded")
    def order_state(oid_=oid): return api("GET", "/admin/orders/" + oid_, token=AT)[1]["data"]["order"]
    s, _, _, h = jret({"pp_SecureHash": "DEADBEEF"}); check("forged return (bad hash) -> error, order untouched", s == 303 and "pay=error" in h["Location"] and order_state()["paymentStatus"] == "awaiting_payment", h.get("Location"))
    s, _, _, h = jret({}); check("signed success return but provider inquiry says PENDING -> still not paid", s == 303 and "pay=pending" in h["Location"] and order_state()["paymentStatus"] == "awaiting_payment", h.get("Location"))
    MOCK["jazz"][ref] = {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "000", "pp_Status": "Completed", "pp_Amount": "1"}
    s, _, _, h = jret({}); check("inquiry amount mismatch -> NOT paid", s == 303 and order_state()["paymentStatus"] != "paid", h.get("Location"))
    s, _, _, h = jret({}, amount=100); check("return amount mismatch -> NOT paid", order_state()["paymentStatus"] != "paid", h.get("Location"))
    MOCK["jazz"][ref] = {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "000", "pp_Status": "Completed", "pp_Amount": str(o["total"] * 100)}
    s, _, _, h = jret({}); st_ = order_state()
    check("signed return + provider-confirmed + amount ok -> PAID", s == 303 and "pay=paid" in h["Location"] and "order=" + oid in h["Location"] and st_["paymentStatus"] == "paid", (h.get("Location"), st_["paymentStatus"]))
    s, _, _, h = jret({}); jret({}); check("replayed return is idempotent", "pay=paid" in h["Location"] and order_state()["paymentStatus"] == "paid")
    hist = [x for x in order_state()["statusHistory"] if "Payment verified" in x["note"]]; check("exactly one 'Payment verified' history entry", len(hist) == 1, hist)
    s, j, _, _ = api("GET", "/admin/orders/queue", token=AT); check("paid order enters queue exactly once", sum(1 for x in j["data"]["items"] if x["id"] == oid) == 1)
    s, j, _, _ = api("GET", "/orders/" + oid, token=tk); check("customer sees paid, canPay false", j["data"]["order"]["paymentStatus"] == "paid" and not j["data"]["order"]["canPay"] and j["data"]["order"]["paymentReference"] == ref, j)
    s, j, _, _ = api("POST", "/orders/%s/pay" % oid, {}, token=tk); check("paid order cannot be paid again", s == 422)
    MOCK["jazz"][ref] = {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "999", "pp_Status": "Failed"}
    jret({"pp_ResponseCode": "999"}); check("paid is terminal: a later failure report cannot undo it", order_state()["paymentStatus"] == "paid")
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % oid, {"status": "confirmed"}, token=AT); check("verified-paid order can be confirmed", s == 200, j)
    # failed -> retry -> paid
    s, j, _, _ = place("jazzcash"); o2 = j["data"]["order"]; ref2 = o2["paymentReference"]; call("GET", j["data"]["payment"]["redirectUrl"])
    MOCK["jazz"][ref2] = {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "101", "pp_Status": "Failed"}
    f = {"pp_TxnRefNo": ref2, "pp_Amount": str(o2["total"] * 100), "pp_ResponseCode": "101", "pp_ResponseMessage": "Declined"}; f["pp_SecureHash"] = jazz_hash(f)
    s, _, _, h = call("POST", "/api/payments/jazzcash/return", raw=urllib.parse.urlencode(f).encode(), ctype="application/x-www-form-urlencoded")
    st2 = order_state(o2["id"]); check("failed payment -> failed, can retry", "pay=failed" in h["Location"] and st2["paymentStatus"] == "failed" and st2["canPay"], (h.get("Location"), st2["paymentStatus"]))
    s, j, _, _ = api("POST", "/orders/%s/pay" % o2["id"], {}, token=tk2); check("another customer cannot start payment for my order", s == 404)
    s, j, _, _ = api("POST", "/orders/%s/payment/refresh" % o2["id"], {}, token=tk2); check("another customer cannot refresh my payment", s == 404)
    s, j, _, _ = api("POST", "/orders/%s/pay" % o2["id"], {}, token=tk); red2 = j["data"]["payment"]["redirectUrl"]; ref2b = j["data"]["order"]["paymentReference"]
    check("retry creates a NEW reference", s == 200 and ref2b != ref2 and j["data"]["order"]["paymentStatus"] == "awaiting_payment", j)
    call("GET", red2)      # the customer is sent to the provider (attempt becomes 'pending')
    MOCK["jazz"][ref2b] = {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "000", "pp_Status": "Completed", "pp_Amount": str(o2["total"] * 100)}
    s, j, _, _ = api("POST", "/orders/%s/payment/refresh" % o2["id"], {}, token=tk); check("customer 'check payment status' verifies with provider -> paid", s == 200 and j["data"]["order"]["paymentStatus"] == "paid", j)
    # pending then admin verify; customer cancel
    s, j, _, _ = place("jazzcash"); o3 = j["data"]["order"]; ref3 = o3["paymentReference"]
    s, j, _, _ = api("POST", "/admin/orders/%s/payment/verify" % o3["id"], {}, token=AT); check("admin verify with provider still pending", s == 200 and j["data"]["order"]["paymentStatus"] == "awaiting_payment", j)
    s, j, _, _ = api("POST", "/admin/orders/%s/payment/verify" % o3["id"], {}, token=tk); check("customer cannot call admin verify", s == 401)
    s, j, _, _ = api("POST", "/orders/%s/cancel" % o3["id"], {"reason": "changed my mind"}, token=tk); check("customer cancels unpaid online order", s == 200 and j["data"]["order"]["paymentStatus"] == "cancelled", j)
    s, j, _, _ = api("POST", "/orders/%s/pay" % o3["id"], {}, token=tk); check("cancelled order cannot be paid", s == 422)
    MOCK["jazz"][ref3] = {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "000", "pp_Status": "Completed", "pp_Amount": str(o3["total"] * 100)}
    s, j, _, _ = api("POST", "/admin/orders/%s/payment/verify" % o3["id"], {}, token=AT)
    late = order_state(o3["id"]); check("late payment after cancellation is recorded with a refund-required note", late["paymentStatus"] == "paid" and late["status"] == "cancelled" and any("refund required" in x["note"] for x in late["statusHistory"]), late["statusHistory"])
    s, j, _, _ = api("GET", "/admin/orders/queue", token=AT); check("cancelled order not queued", all(x["id"] != o3["id"] for x in j["data"]["items"]))
    # Easypaisa
    s, j, _, _ = place("easypaisa"); e = j["data"]["order"]; eref = e["paymentReference"]; ered = j["data"]["payment"]["redirectUrl"]
    s, _, t, h = call("GET", ered); html = t.decode(); ef = dict(re.findall(r'name="([^"]+)" value="([^"]*)"', html))
    dec = Cipher(algorithms.AES(HASHKEY.encode()), modes.ECB()).decryptor(); raw = dec.update(base64.b64decode(ef["merchantHashedReq"])) + dec.finalize()
    un = padding.PKCS7(128).unpadder(); plain = (un.update(raw) + un.finalize()).decode()
    exp = "&".join("%s=%s" % (k, v) for k, v in sorted((k, v) for k, v in ef.items() if k != "merchantHashedReq"))
    check("Easypaisa form: stage URL + AES-128-ECB hash decrypts (independent library) to the sorted parameter string", 'action="https://easypaystg.easypaisa.com.pk/easypay/Index.jsf"' in html and plain == exp, (plain, exp))
    check("Easypaisa params: amount N.0, our reference, return url", ef["amount"] == "%d.0" % e["total"] and ef["orderRefNum"] == eref and ef["postBackURL"].endswith("/api/payments/easypaisa/return") and ef["storeId"] == "9999", ef)
    check("Easypaisa hash key is not in the page", HASHKEY not in html)
    s, _, _, h = call("GET", "/api/payments/easypaisa/return?orderRefNumber=%s&status=0000&desc=ok" % eref)
    check("Easypaisa 'success' redirect alone does NOT mark paid (inquiry pending)", s == 303 and "pay=pending" in h["Location"] and order_state(e["id"])["paymentStatus"] == "awaiting_payment", h.get("Location"))
    s, _, _, h = call("GET", "/api/payments/easypaisa/return?auth_token=abc123&orderRefNumber=%s" % eref)
    check("Easypaisa auth_token step is forwarded to Confirm.jsf", s == 303 and "Confirm.jsf?auth_token=abc123" in h["Location"] and "postBackURL=" in h["Location"], h.get("Location"))
    MOCK["easy"][eref] = {"responseCode": "0000", "transactionStatus": "PAID", "transactionAmount": "%d.0" % e["total"]}
    s, _, _, h = call("GET", "/api/payments/easypaisa/return?orderRefNumber=%s&status=0000" % eref)
    check("Easypaisa inquiry PAID + amount ok -> paid", "pay=paid" in h["Location"] and order_state(e["id"])["paymentStatus"] == "paid", h.get("Location"))
    inq = [c for c in MOCK_CALLS if c[0].startswith("/easy")][-1]
    check("Easypaisa inquiry sends Credentials header (base64 user:pass)", base64.b64decode(inq[2].get("Credentials", "")).decode() == "euser:epass", inq[2])
    s, _, _, h = call("GET", "/api/payments/easypaisa/return?orderRefNumber=UNKNOWN&status=0000"); check("Easypaisa unknown ref -> error", s == 303 and "pay=error" in h["Location"])
    # cannot mark paid by tampering with the customer API
    s, j, _, _ = place("jazzcash"); o4 = j["data"]["order"]
    s, j, _, _ = api("PUT", "/orders/%s" % o4["id"], {"paymentStatus": "paid"}, token=tk); check("no customer route can set paymentStatus", s in (404, 405))
    s, j, _, _ = api("POST", "/orders/%s/cancel" % o4["id"], {"paymentStatus": "paid"}, token=tk); check("cancel ignores injected paymentStatus", j["data"]["order"]["paymentStatus"] == "cancelled")
    # ---- a slow provider must not freeze the shop (lock released during the inquiry) ----
    s, j, _, _ = place("jazzcash"); o5 = j["data"]["order"]; r5 = o5["paymentReference"]; call("GET", j["data"]["payment"]["redirectUrl"]); SLOW.add(r5)
    res = {}
    t = threading.Thread(target=lambda: res.update(r=api("POST", "/orders/%s/payment/refresh" % o5["id"], {}, token=tk))); t0 = time.time(); t.start(); time.sleep(0.5)
    t1 = time.time(); s, j, _, _ = api("GET", "/config"); fast = time.time() - t1
    s2, j2, _, _ = api("GET", "/products?pageSize=5"); fast2 = time.time() - t1
    t.join(); check("site stays responsive while a provider inquiry is slow (config %.2fs, products %.2fs, inquiry took %.1fs)" % (fast, fast2, time.time() - t0), s == 200 and s2 == 200 and fast2 < 1.0 and time.time() - t0 >= 2.5)
    check("slow inquiry still completes with a clean answer", res["r"][0] == 200 and res["r"][1]["data"]["order"]["paymentStatus"] == "awaiting_payment", res["r"][1])
    SLOW.clear()
    # ---- files that must never be served ----
    for path in ("/config/settings.ini", "/config/secrets.ini", "/data/payments.csv", "/data/customers.csv", "/../config/settings.ini", "/%2e%2e/config/settings.ini", "/..%2fconfig/settings.ini",
                 "/assets/uploads/../../config/settings.ini", "/server.log", "/src/main.cpp", "/js/../../data/admins.csv", "/assets/%2e%2e/%2e%2e/data/orders.csv", "/.git/config"):
        s, _, t, _ = call("GET", path); check("not served: " + path, s in (400, 403, 404) and b"VELORA_" not in t and b"password" not in t.lower()[:200], (s, t[:80]))
    s, _, t, h = call("GET", "/" + up); check("uploads are served with nosniff", h.get("X-Content-Type-Options") == "nosniff", dict(h))
    # ---- every admin route refuses anonymous callers and customers ----
    src = open(os.path.join(ROOT, "src/api/api_routes.cpp")).read()
    open_admin = {"/admin/login", "/admin/otp/verify", "/admin/otp/resend", "/admin/forgot", "/admin/reset"}
    routes = [(m, pth) for m, pth in re.findall(r'r\.add\("(GET|POST|PUT|PATCH|DELETE)", "(/admin/[^"]*)"', src) if pth not in open_admin]
    check("route sweep found the admin routes (%d)" % len(routes), len(routes) >= 40, len(routes))
    for m, pth in routes:
        concrete = re.sub(r"\{[^}]+\}", "x1", pth)
        for who, tok in (("anonymous", None), ("customer", tk)):
            if concrete == "/admin/uploads": s, _, _, _ = api(m, concrete, raw=PNG, ctype="image/png", token=tok)
            else: s, _, _, _ = api(m, concrete, {} if m != "GET" else None, token=tok)
            check("admin route %s %s refuses %s" % (m, pth, who), s == 401 or s == 403, s)
    # ---- double submit: two simultaneous checkouts of the same cart -> exactly one order, stock taken once ----
    before = len(api("GET", "/admin/orders?pageSize=100&sort=newest", token=AT)[1]["data"]["items"])
    api("POST", "/cart/clear", {}, token=tk2); api("POST", "/cart/add", {"productId": tee["id"], "variantId": tee_v, "quantity": 1}, token=tk2)
    out = []
    ths = [threading.Thread(target=lambda: out.append(api("POST", "/orders", dict(ORDER, paymentMethod="cod"), token=tk2)[0])) for _ in range(6)]
    [t.start() for t in ths]; [t.join() for t in ths]
    check("6 simultaneous checkouts of one cart create exactly one order", sorted(out).count(201) == 1, out)
    # ---- inventory: stock is only taken when the owner confirms, and never goes negative ----
    pr = api("GET", "/admin/products/" + tee["id"], token=AT)[1]["data"]["product"]
    check("no variant has negative stock", all(v["stock"] >= 0 for v in pr["variants"]), pr["variants"])
    # ---- inventory consistency across the order life-cycle ----
    def stock_of(variant): return [v["stock"] for v in api("GET", "/admin/products/" + tee["id"], token=AT)[1]["data"]["product"]["variants"] if v["id"] == variant][0]
    s0 = stock_of(tee_v)
    s, j, _, _ = place("cod", token=tk, qty=2); oc = j["data"]["order"]
    check("placing an order does not take stock yet", stock_of(tee_v) == s0, (s0, stock_of(tee_v)))
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % oc["id"], {"status": "confirmed"}, token=AT); check("confirm COD order", s == 200, j)
    check("confirm takes the stock exactly once", stock_of(tee_v) == s0 - 2, (s0, stock_of(tee_v)))
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % oc["id"], {"status": "confirmed"}, token=AT); check("confirming twice is refused or a no-op", s in (200, 400, 409, 422), j)
    check("double confirm does not take stock twice", stock_of(tee_v) == s0 - 2, (s0, stock_of(tee_v)))
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % oc["id"], {"status": "cancelled"}, token=AT); check("cancel confirmed order", s == 200, j)
    check("cancelling a confirmed order gives the stock back once", stock_of(tee_v) == s0, (s0, stock_of(tee_v)))
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % oc["id"], {"status": "cancelled"}, token=AT)
    check("cancelling twice does not give stock back twice", stock_of(tee_v) == s0, (s0, stock_of(tee_v)))
    big = stock_of(tee_v) + 1
    api("POST", "/cart/clear", {}, token=tk); s, j, _, _ = api("POST", "/cart/add", {"productId": tee["id"], "variantId": tee_v, "quantity": big}, token=tk); check("cannot put more than stock in the cart", s == 422, j)
    # persistence of payments across restart
    srv.terminate(); srv.wait(); time.sleep(0.5); start(True)
    s, j = adminlogin("owner1", "Reset12345"); AT = j["data"]["token"]
    st_ = order_state(oid); check("payment state persists across restart", st_["paymentStatus"] == "paid" and st_["paymentReference"] == ref, st_)
    s, j, _, _ = api("GET", "/admin/orders/queue", token=AT); check("queue rebuilt after restart: no unpaid online orders", all(x["id"] != o4["id"] for x in j["data"]["items"]))
    csv = open(os.path.join(tmp, "data/payments.csv")).read()
    check("payments.csv holds no merchant secrets", all(x not in csv for x in ("jpass", SALT, HASHKEY, "epass")))
    check("server log holds no merchant secrets", all(x not in open(LOGFILE, errors="replace").read() for x in ("jpass", SALT, HASHKEY, "epass")))
except Exception:
    import traceback; traceback.print_exc(); failed += 1
finally:
    if srv: srv.terminate()
    mock.shutdown()
    print("\nFEATURE TESTS PASSED %d  FAILED %d" % (passed, failed))
    shutil.copy(LOGFILE, "/tmp/feature_test_server.log")
    shutil.rmtree(tmp, ignore_errors=True)
    sys.exit(1 if failed else 0)
