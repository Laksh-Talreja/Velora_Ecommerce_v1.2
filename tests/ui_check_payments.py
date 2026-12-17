#!/usr/bin/env python3
"""Browser test of the online-payment redirect using the REAL frontend and backend.
The provider's website and inquiry API are replaced by LOCAL TEST DOUBLES (Playwright route interception + a tiny HTTP server),
so this checks OUR behaviour (CSP, auto-submit page, return handling, confirmation page) - not the real Easypaisa/JazzCash."""
import base64, hashlib, hmac, json, os, re, shutil, subprocess, sys, tempfile, threading, time, urllib.parse, urllib.request
from http.server import BaseHTTPRequestHandler, HTTPServer
from playwright.sync_api import sync_playwright

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin", "velora_server")
PORT, MOCK = 18096, 18098
tmp = tempfile.mkdtemp(prefix="velora_uipay_")
for d in ("data", "config", "frontend"): shutil.copytree(os.path.join(ROOT, d), os.path.join(tmp, d))
p = os.path.join(tmp, "config/settings.ini")
txt = open(p).read().replace("port=8080", "port=%d" % PORT).replace("mail_mode=smtp", "mail_mode=console").replace("pay_jazzcash=false", "pay_jazzcash=true"); open(p, "w").write(txt)
subprocess.run([BIN, "--setup-admin"], cwd=tmp, env=dict(os.environ, VELORA_ADMIN_PASSWORD="Owner12345"), input="owner1\nOwner\nowner@example.com\n", text=True, capture_output=True)
LOG = os.path.join(tmp, "server.log"); SALT = "salt-xyz"
PAID = {}
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_POST(self):
        f = dict(urllib.parse.parse_qsl(self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()))
        r = PAID.get(f.get("pp_TxnRefNo"), {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "124", "pp_Status": "Pending"})
        o = json.dumps(r).encode(); self.send_response(200); self.send_header("Content-Length", str(len(o))); self.end_headers(); self.wfile.write(o)
mock = HTTPServer(("127.0.0.1", MOCK), H); threading.Thread(target=mock.serve_forever, daemon=True).start()
env = dict(os.environ, VELORA_PUBLIC_BASE_URL="http://127.0.0.1:%d" % PORT, VELORA_JAZZCASH_MERCHANT_ID="MC1", VELORA_JAZZCASH_PASSWORD="pw", VELORA_JAZZCASH_INTEGRITY_SALT=SALT,
           VELORA_JAZZCASH_INQUIRY_URL="http://127.0.0.1:%d/inq" % MOCK)
srv = subprocess.Popen([BIN], cwd=tmp, env=env, stdout=open(LOG, "w"), stderr=subprocess.STDOUT); time.sleep(2)
BASE = "http://127.0.0.1:%d" % PORT
steps, problems = [], []
def note(ok, what):
    steps.append((ok, what))
    if not ok: problems.append(what)
def otp(to):
    for _ in range(40):
        for blk in reversed(open(LOG, errors="replace").read().split("===== SIMULATED EMAIL =====")):
            if ("To: " + to + "\n") in blk:
                m = re.search(r"\b(\d{6})\b", blk)
                if m: return m.group(1)
        time.sleep(0.15)
def api(method, path, body=None, token=None):
    req = urllib.request.Request(BASE + "/api" + path, data=json.dumps(body).encode() if body is not None else None, method=method, headers={"Content-Type": "application/json", **({"Authorization": "Bearer " + token} if token else {})})
    try: return json.loads(urllib.request.urlopen(req).read())
    except urllib.error.HTTPError as e: return json.loads(e.read())
def jhash(f):
    msg = SALT + "".join("&" + v for k, v in sorted(f.items()) if k != "pp_SecureHash" and v != "")
    return hmac.new(SALT.encode(), msg.encode(), hashlib.sha256).hexdigest().upper()
try:
    # owner enables JazzCash through the API (the admin settings UI is covered elsewhere)
    r = api("POST", "/admin/login", {"username": "owner1", "password": "Owner12345"}); r = api("POST", "/admin/otp/verify", {"challengeId": r["data"]["challengeId"], "code": otp("owner@example.com")}); AT = r["data"]["token"]
    st = api("GET", "/admin/settings", token=AT)["data"]
    r = api("PUT", "/admin/settings", dict(st, payments=[dict(m, enabled=m["key"] in ("cod", "jazzcash")) for m in st["payments"]]), token=AT); note(r.get("ok") is True, "owner switches JazzCash on")
    with sync_playwright() as pw:
        br = pw.chromium.launch(args=["--no-proxy-server"]); ctx = br.new_context(); k = ctx.new_page()
        k.on("pageerror", lambda e: problems.append("pageerror %s" % e))
        csp = []
        k.on("console", lambda m: csp.append(m.text) if "Content Security Policy" in m.text else None)
        captured = {}
        def stub(route, request):
            captured["url"] = request.url; captured["method"] = request.method; captured["body"] = request.post_data
            route.fulfill(status=200, content_type="text/html", body="<html><body>JAZZCASH TEST DOUBLE PAGE</body></html>")
        k.route("https://sandbox.jazzcash.com.pk/**", stub)
        k.goto(BASE + "/login.html"); k.fill("#auth-form input[name=email]", "ayesha@example.com"); k.fill("#auth-form input[name=password]", "velora123")
        k.click("#auth-form button[type=submit]"); k.wait_for_selector("#otp-form"); k.fill("#otp-form input[name=code]", otp("ayesha@example.com")); k.click("#otp-form button[type=submit]"); k.wait_for_timeout(1500)
        k.goto(BASE + "/product.html?id=p003"); k.wait_for_load_state("networkidle")
        try: k.locator("[data-variant], [data-option]").first.click(timeout=1500)
        except Exception: pass
        k.click("#add"); k.wait_for_timeout(900)
        k.goto(BASE + "/checkout.html"); k.wait_for_load_state("networkidle"); k.wait_for_timeout(400)
        for nm, val in (("customer.phone", "03001234567"), ("address.city", "Karachi"), ("address.line", "House 12 Street 4 DHA Phase 6")):
            loc = k.locator("main [name='%s']" % nm).first
            if loc.input_value() == "": loc.fill(val)
        k.locator("main button:has-text('Continue to Payment')").click(); k.wait_for_timeout(1200)
        ptxt = k.locator("main").inner_text()
        note("JazzCash" in ptxt and "sandbox" in ptxt.lower(), "payment page lists JazzCash clearly labelled SANDBOX")
        k.locator("main input[type=radio][value=jazzcash]").check(force=True); k.locator("main input[name=terms]").check()
        k.locator("main button:has-text('Place Order'), main button:has-text('Pay')").first.click(); k.wait_for_timeout(3000)
        note(captured.get("method") == "POST" and "sandbox.jazzcash.com.pk" in captured.get("url", ""), "browser was auto-redirected and POSTed to the (stubbed) JazzCash sandbox: %s" % captured.get("url"))
        f = dict(urllib.parse.parse_qsl(captured.get("body") or ""))
        note(f.get("pp_SecureHash") == jhash(f) and f.get("pp_TxnRefNo", "").startswith("V"), "form carries a valid secure hash and our reference")
        note(not csp, "no CSP violations on the redirect page: %s" % csp)
        ref = f.get("pp_TxnRefNo"); amount = f.get("pp_Amount")
        orders = api("GET", "/admin/orders?pageSize=5&sort=newest", token=AT)["data"]["items"]
        o = [api("GET", "/admin/orders/ORD-" + ref[1:ref.index("A")], token=AT)["data"]["order"]]
        note(bool(o) and o[0]["paymentStatus"] == "awaiting_payment", "order is awaiting_payment right after redirect (NOT paid)")
        # the provider's page sends the customer back, but the provider has not confirmed yet -> still not paid
        ret = {"pp_TxnRefNo": ref, "pp_Amount": amount, "pp_ResponseCode": "000", "pp_ResponseMessage": "ok"}; ret["pp_SecureHash"] = jhash(ret)
        def post_return():
            k.goto(BASE + "/index.html")
            k.evaluate("""(f) => { const form = document.createElement('form'); form.method='POST'; form.action='/api/payments/jazzcash/return';
              for (const [n,v] of Object.entries(f)) { const i = document.createElement('input'); i.type='hidden'; i.name=n; i.value=v; form.appendChild(i); } document.body.appendChild(form); form.submit(); }""", ret)
            k.wait_for_url(re.compile(r"confirmation\.html"), timeout=8000); k.wait_for_timeout(1500)
        post_return()
        t = k.locator("main").inner_text()
        note("pay=pending" in k.url and "paid" not in t.lower().split("payment")[0] and api("GET", "/admin/orders/" + o[0]["id"], token=AT)["data"]["order"]["paymentStatus"] == "awaiting_payment", "return + provider still pending -> shown as pending, order unpaid: " + t[:160].replace("\n", " | "))
        PAID[ref] = {"pp_ResponseCode": "000", "pp_PaymentResponseCode": "000", "pp_Status": "Completed", "pp_Amount": amount}
        post_return(); t = k.locator("main").inner_text()
        st = api("GET", "/admin/orders/" + o[0]["id"], token=AT)["data"]["order"]
        note(st["paymentStatus"] == "paid" and "pay=paid" in k.url, "provider confirms -> order PAID: " + t[:160].replace("\n", " | "))
        o2 = api("GET", "/admin/orders/ORD-1001", token=AT)["data"]["order"]
        k.goto(BASE + "/confirmation.html?order=%s&pay=paid" % o2["id"]); k.wait_for_timeout(1200)
        tt = k.locator("main").inner_text().lower()
        note(o2["paymentStatus"] != "paid" and not ("payment received" in tt or "payment confirmed" in tt), "forged ?pay=paid in the URL does not show 'payment confirmed' for an unpaid order: " + tt[:140].replace("\n", " | "))
        br.close()
except Exception:
    import traceback; traceback.print_exc(); problems.append('EXCEPTION')
finally:
    srv.terminate(); mock.shutdown()
    for ok, w in steps: print(("ok   " if ok else "FAIL ") + w)
    print("\nPROBLEMS:", len(problems))
    for x in problems: print(" -", x)
    shutil.copy(LOG, "/tmp/uipay_server.log"); shutil.rmtree(tmp, ignore_errors=True)
    sys.exit(1 if problems else 0)
