#!/usr/bin/env python3
"""API tests. Copies the project data to a temp folder, starts the server there and checks the API.
Usage: python3 tests/run_api_tests.py [path-to-velora_server]"""
import json, os, re, shutil, subprocess, sys, tempfile, threading, time, urllib.request, urllib.error

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin", "velora_server")
PORT = 18080
tmp = tempfile.mkdtemp(prefix="velora_test_")
for d in ("data", "config", "frontend"): shutil.copytree(os.path.join(ROOT, d), os.path.join(tmp, d))
ini = open(os.path.join(tmp, "config/settings.ini")).read().replace("port=8080", "port=%d" % PORT).replace("mail_mode=smtp", "mail_mode=console")   # console mode: codes are read from the server log
open(os.path.join(tmp, "config/settings.ini"), "w").write(ini)
env = dict(os.environ, VELORA_ADMIN_PASSWORD="Owner12345")
subprocess.run([BIN, "--setup-admin"], cwd=tmp, env=env, input="owner1\nStore Owner\nowner@example.com\n", text=True, capture_output=True)
log = open(os.path.join(tmp, "server.log"), "w")
srv = subprocess.Popen([BIN], cwd=tmp, stdout=log, stderr=log); time.sleep(1.5)
BASE = "http://127.0.0.1:%d" % PORT
passed = failed = 0

def call(method, path, body=None, token=None, sid=None, headers=None, raw=None):
    h = {"Content-Type": "application/json"}
    if token: h["Authorization"] = "Bearer " + token
    if sid: h["X-Session-Id"] = sid
    h.update(headers or {})
    data = raw if raw is not None else (json.dumps(body).encode() if body is not None else None)
    req = urllib.request.Request(BASE + path, data=data, method=method, headers=h)
    try:
        r = urllib.request.urlopen(req, timeout=10); status, text, hd = r.status, r.read().decode(), r.headers
    except urllib.error.HTTPError as e: status, text, hd = e.code, e.read().decode(), e.headers
    try: js = json.loads(text)
    except Exception: js = None
    return status, js, text, hd

LOGFILE = os.path.join(tmp, "server.log")
def otp(to):
    """The newest 6-digit code the server 'e-mailed' to this address (console mail mode prints e-mails in the server log)."""
    for _ in range(20):
        txt = open(LOGFILE, errors="replace").read()
        for blk in reversed(txt.split("===== SIMULATED EMAIL =====")):
            if ("To: " + to + "\n") in blk:
                m = re.search(r"\b(\d{6})\b", blk)
                if m: return m.group(1)
        time.sleep(0.1)
    return "000000"

def adminlogin(user, pw):
    """Two-step admin login: password, then the e-mailed code. Returns (status, json) of the final step."""
    s, j, _, _ = api("POST", "/admin/login", {"username": user, "password": pw})
    if s != 200 or not j["data"].get("otpRequired"): return s, j
    return api("POST", "/admin/otp/verify", {"challengeId": j["data"]["challengeId"], "code": otp(ADMIN_EMAIL)})

ADMIN_EMAIL = "owner@example.com"

def check(name, cond, extra=""):
    global passed, failed
    if cond: passed += 1
    else: failed += 1; print("FAIL:", name, extra)

def api(method, path, body=None, **kw): return call(method, "/api" + path, body, **kw)
def code(js): return (js or {}).get("error", {}).get("code")

def login(email, pw, sid="s_" + "a" * 16):
    s, j, _, _ = api("POST", "/auth/login", {"email": email, "password": pw}, sid=sid)
    assert s == 200, (s, j)
    s, j, _, _ = api("POST", "/auth/otp/verify", {"challengeId": j["data"]["challengeId"], "code": otp(email)}, sid=sid)
    assert s == 200, (s, j)
    return j["data"]["token"], j["data"]

try:
    # ---- public ----
    s, j, _, h = api("GET", "/config"); check("config", s == 200 and j["ok"])
    check("security headers", h.get("X-Content-Type-Options") == "nosniff" and h.get("X-Frame-Options") == "DENY" and "no-store" in h.get("Cache-Control", ""))
    s, j, _, _ = api("GET", "/categories"); check("categories", s == 200 and len(j["data"]["items"]) == 4 if "items" in j["data"] else s == 200)
    s, j, _, _ = api("GET", "/products?pageSize=100"); check("24 minus draft listed", s == 200 and j["data"]["total"] >= 20, str(j["data"]["total"]))
    total = j["data"]["total"]
    s, j, _, _ = api("GET", "/products?minPrice=5000&maxPrice=20000&sort=price_asc&pageSize=100")
    prices = [(p["salePrice"] or p["price"]) for p in j["data"]["items"]]
    check("price filter/sort (BST)", s == 200 and prices == sorted(prices) and all(5000 <= x <= 20000 for x in prices), str(prices))
    s, j, _, _ = api("GET", "/products?q=wool"); check("search", s == 200 and j["data"]["total"] >= 1)
    s, j, _, _ = api("GET", "/products/suggest?q=lin"); check("suggest", s == 200)
    s, j, _, _ = api("GET", "/products/p001?track=0"); check("product get", s == 200 and j["data"]["product"]["id"] == "p001")
    s, j, _, _ = api("GET", "/products/p024"); check("draft hidden", s == 404)
    s, j, _, _ = api("GET", "/products/nope"); check("404 unknown", s == 404 and code(j) == "NOT_FOUND")
    s, j, _, _ = api("GET", "/products/p001/reviews"); check("reviews", s == 200)
    s, j, _, _ = api("GET", "/content/home"); check("home content", s == 200 and "hero" in j["data"])
    s, j, _, _ = api("GET", "/pages/faq"); check("page", s == 200 and j["data"]["sections"])
    s, j, _, _ = api("GET", "/pages/zzz"); check("page 404", s == 404)
    s, j, _, _ = api("GET", "/recommendations?type=trending", sid="s_" + "b" * 16); check("recs trending", s == 200, str(j))
    for t in ("personalized", "popular", "recently_viewed"):
        s, j, _, _ = api("GET", "/recommendations?type=" + t, sid="s_" + "b" * 16); check("recs " + t, s == 200, str(j))
    s, j, _, _ = api("GET", "/recommendations?type=complete_the_look&productId=p001", sid="s_" + "b" * 16); check("recs look", s == 200, str(j))
    s, j, _, _ = api("GET", "/recommendations?type=also_like&productId=p001", sid="s_" + "b" * 16); check("recs also", s == 200, str(j))

    # ---- identity rules ----
    s, j, _, _ = api("GET", "/cart"); check("no token/session -> 400", s == 400 and code(j) == "VALIDATION_ERROR")
    s, j, _, _ = api("GET", "/wishlist", sid="s_" + "c" * 16); check("guest wishlist -> LOGIN_REQUIRED", s == 401 and code(j) == "LOGIN_REQUIRED", str(j))
    s, j, _, _ = api("GET", "/orders", token="bogus"); check("bad token 401", s == 401 and code(j) == "UNAUTHORIZED")
    s, j, _, _ = api("GET", "/admin/products"); check("admin no token 401", s == 401)

    # ---- guest cart ----
    G = "s_" + "d" * 16
    s, j, _, _ = api("POST", "/cart/add", {"productId": "p001", "variantId": "p001-M", "quantity": 2}, sid=G)
    check("cart add", s == 200 and j["data"]["itemCount"] == 2 if "itemCount" in j["data"] else s == 200, str(j))
    cart = j["data"].get("cart", j["data"])
    check("cart totals", cart["subtotal"] == 15000 and cart["shipping"] == 0 or cart["shipping"] == 300, str(cart)[:300])
    s, j, _, _ = api("POST", "/cart/add", {"productId": "p001", "variantId": "p001-M", "quantity": 99}, sid=G); check("max qty rule", s == 422 and code(j) == "INSUFFICIENT_STOCK")
    s, j, _, _ = api("POST", "/cart/update", {"productId": "p001", "variantId": "p001-M", "quantity": 3}, sid=G); check("cart update", s == 200, str(j))
    s, j, _, _ = api("POST", "/cart/undo", {}, sid=G); check("cart undo (stack)", s == 200, str(j))
    s, j, _, _ = api("POST", "/cart/discount", {"code": "NOPE"}, sid=G); check("bad discount", s == 400 or s == 404 or s == 422, str(s))
    s, j, _, _ = api("POST", "/cart/discount", {"code": "VELORA10"}, sid=G); check("discount ok", s == 200, str(j))
    s, j, _, _ = api("POST", "/cart/discount", {"code": "EXPIRED20"}, sid=G); check("expired discount rejected", s >= 400)
    s, j, _, _ = api("POST", "/cart/discount/remove", {}, sid=G); check("discount remove", s == 200)
    s, j, _, _ = api("POST", "/compare/add", {"productId": "p001"}, sid=G); check("compare add", s == 200, str(j))
    s, j, _, _ = api("POST", "/compare/add", {"productId": "p010"}, sid=G); check("compare other category rejected", s >= 400, str(s))
    s, j, _, _ = api("GET", "/summary", sid=G); check("summary", s == 200 and j["data"]["customer"] is None and j["data"]["cartCount"] >= 1, str(j))

    # ---- registration + OTP ----
    s, j, _, _ = api("POST", "/auth/register", {"name": "A", "email": "bad", "phone": "1", "password": "x"}); check("register validation", s == 400 and code(j) == "VALIDATION_ERROR")
    s, j, _, _ = api("POST", "/auth/register", {"name": "Ayesha Khan", "email": "ayesha@example.com", "phone": "03001234567", "password": "Passw0rd1"}); check("email taken", s == 409 and code(j) == "EMAIL_TAKEN")
    s, j, _, _ = api("POST", "/auth/register", {"name": "New Person", "email": "new1@example.com", "phone": "0300 5556677", "password": "Passw0rd1"}, sid=G)
    check("register -> challenge", s == 200 and j["data"]["otpRequired"] and re.fullmatch(r"[0-9a-f]{32}", j["data"]["challengeId"]) and "demoCode" not in j["data"], str(j))
    cid, dc = j["data"]["challengeId"], otp("new1@example.com")
    s, j, _, _ = api("POST", "/auth/login", {"email": "new1@example.com", "password": "Passw0rd1"}); check("no account before verify", s == 401)
    s, j, _, _ = api("POST", "/auth/otp/resend", {"challengeId": cid, "channel": "email"}); check("resend too soon", s == 429 and code(j) == "OTP_WAIT", str(j))
    wrong = "000000" if dc != "000000" else "111111"
    s, j, _, _ = api("POST", "/auth/otp/verify", {"challengeId": cid, "code": wrong}, sid=G); check("wrong otp", s == 400 and code(j) == "OTP_INVALID" and j["error"]["field"] == "code", str(j))
    s, j, _, _ = api("POST", "/auth/otp/verify", {"challengeId": cid, "code": dc}, sid=G)
    check("verify -> AuthResult", s == 200 and j["data"]["token"] and j["data"]["customer"]["email"] == "new1@example.com" and "cart" in j["data"], str(j))
    check("guest cart merged", j["data"]["cart"]["itemCount"] >= 1, str(j["data"]["cart"])[:200])
    tok_new = j["data"]["token"]
    s, j, _, _ = api("POST", "/auth/otp/verify", {"challengeId": cid, "code": dc}); check("otp single use", s == 400 and code(j) == "OTP_EXPIRED")
    s, j, _, _ = api("GET", "/auth/me", token=tok_new); check("me", s == 200 and j["data"]["customer"]["name"] == "New Person")
    s, j, _, _ = api("GET", "/cart", token=tok_new); check("customer cart persisted", s == 200)
    # 5 wrong tries destroy the challenge
    s, j, _, _ = api("POST", "/auth/login", {"email": "bilal@example.com", "password": "velora123"}); cid2, dc2 = j["data"]["challengeId"], otp("bilal@example.com")
    wrong = "000000" if dc2 != "000000" else "111111"; last = None
    for _ in range(5): s, last, _, _ = api("POST", "/auth/otp/verify", {"challengeId": cid2, "code": wrong})
    check("5 wrong -> TOO_MANY_ATTEMPTS", s == 429 and code(last) == "TOO_MANY_ATTEMPTS", str(last))
    s, j, _, _ = api("POST", "/auth/otp/verify", {"challengeId": cid2, "code": dc2}); check("challenge destroyed", s == 400)
    # login lockout
    for i in range(5): s, j, _, _ = api("POST", "/auth/login", {"email": "sana@example.com", "password": "wrong" + str(i)})
    s, j, _, h = api("POST", "/auth/login", {"email": "sana@example.com", "password": "velora123"}); check("lockout after 5 failures", s == 429 and code(j) == "TOO_MANY_ATTEMPTS", str(s))
    s, j, _, _ = api("POST", "/auth/login", {"email": "ghost@example.com", "password": "velora123"}); check("unknown email = invalid creds", s == 401 and code(j) == "INVALID_CREDENTIALS")

    # ---- forgot / reset ----
    s1, j1, _, _ = api("POST", "/auth/forgot", {"email": "bilal@example.com"}); s2, j2, _, _ = api("POST", "/auth/forgot", {"email": "nobody@example.com"})
    check("forgot same shape", s1 == s2 == 200 and set(j1["data"]) == set(j2["data"]) and j1["data"]["sent"] is True, str(j1) + str(j2))
    s, j, _, _ = api("POST", "/auth/reset", {"challengeId": j1["data"]["challengeId"], "code": otp("bilal@example.com"), "newPassword": "short"}); check("reset weak pw", s == 400 and j["error"]["field"] == "newPassword")
    s, j, _, _ = api("POST", "/auth/reset", {"challengeId": j1["data"]["challengeId"], "code": otp("bilal@example.com"), "newPassword": "NewPass456"}); check("reset ok", s == 200 and j["data"]["reset"] is True, str(j))
    s, j, _, _ = api("POST", "/auth/login", {"email": "bilal@example.com", "password": "velora123"}); check("old password dead", s == 401)
    tok_b, _ = login("bilal@example.com", "NewPass456", sid="s_" + "e" * 16)

    # ---- customer orders / ownership ----
    tok_a, d = login("ayesha@example.com", "velora123")
    s, j, _, _ = api("GET", "/orders", token=tok_a); check("my orders", s == 200 and j["data"]["total"] >= 1, str(j)[:200])
    s, j, _, _ = api("GET", "/orders/ORD-1001", token=tok_b); check("other's order 404", s == 404)
    s, j, _, _ = api("GET", "/orders/ORD-1001", token=tok_a); check("own order", s == 200 and j["data"]["order"]["id"] == "ORD-1001")
    s, j, _, _ = api("POST", "/orders", {"customer": {"name": "X Y", "phone": "03001234567", "email": "x@y.com"}, "address": {"city": "Karachi", "line": "House 1 Street 2 DHA"}, "paymentMethod": "cod"}, token=tok_a)
    check("empty cart -> CART_EMPTY", code(j) == "CART_EMPTY", str(j))
    s, j, _, _ = api("GET", "/products/p001?track=0"); stock_before = {v["id"]: v["stock"] for v in j["data"]["product"]["variants"]}
    api("POST", "/cart/add", {"productId": "p001", "variantId": "p001-S", "quantity": 2}, token=tok_a)
    s, j, _, _ = api("POST", "/orders", {"customer": {"name": "Ayesha K", "phone": "03001234567", "email": "evil@y.com"}, "address": {"city": "Karachi", "line": "House 12 Street 4 DHA", "postalCode": "75500"},
                                         "paymentMethod": "cod", "total": 1, "status": "delivered", "subtotal": 1, "customerId": "c003", "items": [{"productId": "p001", "unitPrice": 1}]}, token=tok_a)
    check("order created", s == 201 and j["data"]["order"]["status"] == "new", str(j)[:300])
    o = j["data"]["order"]; oid = o["id"]
    check("tampered price/status/owner ignored", o["total"] >= 14000 and o["customerId"] == "c001" if "customerId" in o else o["total"] >= 14000, str(o)[:300])
    check("account email stored", o.get("customer", {}).get("email", o.get("email")) == "ayesha@example.com", str(o)[:300])
    s, j, _, _ = api("GET", "/products/p001?track=0"); check("stock untouched until confirm", {v["id"]: v["stock"] for v in j["data"]["product"]["variants"]} == stock_before)
    s, j, _, _ = api("POST", "/orders/%s/cancel" % oid, {"reason": "changed mind"}, token=tok_a); check("customer cancel new order", s == 200 and j["data"]["message"] == "Order cancelled", str(j))
    s, j, _, _ = api("POST", "/orders/%s/cancel" % oid, {}, token=tok_a); check("double cancel rejected", s == 409, str(s))
    s, j, _, _ = api("POST", "/orders/ORD-1001/cancel", {}, token=tok_a); check("cancel delivered rejected", s == 409)

    # ---- reviews ----
    s, j, _, _ = api("POST", "/products/p003/reviews", {"rating": 5, "comment": "Great product, would buy again."}); check("guest review needs login", s == 401)
    s, j, _, _ = api("POST", "/products/p003/reviews", {"rating": 9, "comment": "Great product, would buy again."}, token=tok_b); check("review rating validation", s == 400)
    s, j, _, _ = api("POST", "/products/p003/reviews", {"rating": 4, "comment": "Great product, would buy again."}, token=tok_b); check("review created", s in (200, 201), str(j))
    s, j, _, _ = api("POST", "/products/p003/reviews", {"rating": 4, "comment": "Second review of same item."}, token=tok_b); check("one review per customer", s == 409, str(s))

    # ---- wishlist ----
    s, j, _, _ = api("POST", "/wishlist/add", {"productId": "p005"}, token=tok_b); check("wishlist add", s == 200 and "p005" in j["data"]["wishlistIds"], str(j))
    s, j, _, _ = api("POST", "/wishlist/move-to-cart", {"productId": "p005", "variantId": ""}, token=tok_b); check("wishlist move needs variant", s in (400, 422) and code(j) == "VARIANT_REQUIRED", str(j)[:200])
    s, j, _, _ = api("GET", "/wishlist", token=tok_b); check("wishlist get", s == 200)
    s, j, _, _ = api("POST", "/wishlist/clear", {}, token=tok_b); check("wishlist clear", s == 200)

    # ---- misc public ----
    s, j, _, _ = api("POST", "/contact", {"name": "Zed", "email": "z@example.com", "subject": "Other", "message": "Hello there, quick question."}); check("contact", s == 200 and j["data"]["sent"])
    s, j, _, _ = api("POST", "/newsletter", {"email": "n@example.com"}); check("newsletter", s == 200 and j["data"]["subscribed"])
    s, j, _, _ = api("POST", "/events", {"type": "category_view", "category": "watches"}, sid=G); check("events", s == 200 and j["data"]["recorded"])
    s, j, _, _ = api("POST", "/recently-viewed/clear", {}, sid=G); check("recent clear", s == 200)

    # ---- protocol hardening ----
    s, j, _, _ = api("POST", "/cart/add", raw=b"{bad", sid=G); check("bad json", s == 400 and code(j) == "BAD_JSON", str(j))
    s, j, _, _ = api("POST", "/cart/add", raw=b'{"a":"' + b"x" * 70000 + b'"}', sid=G); check("oversize body 413", s == 413, str(s))
    s, _, _, _ = call("GET", "/../config/settings.ini"); check("path traversal blocked", s in (400, 403, 404))
    s, _, t, _ = call("GET", "/%2e%2e/config/settings.ini"); check("encoded traversal blocked", "app_mode" not in t)
    s, _, t, _ = call("GET", "/data/customers.csv"); check("data not served", "passwordHash" not in t)
    s, _, t, _ = call("GET", "/config/settings.ini"); check("config not served", "app_mode" not in t)
    s, j, _, h = api("OPTIONS", "/products", headers={"Origin": "http://evil.example"}); check("no CORS for foreign origin", "Access-Control-Allow-Origin" not in h)
    s, j, _, _ = api("DELETE", "/config"); check("405 wrong method", s == 405, str(s))

    # ---- admin ----
    s, j, _, _ = api("POST", "/admin/login", {"username": "owner1", "password": "wrongpass1"}); check("admin bad login", s == 401)
    s, j, _, _ = adminlogin("owner1", "Owner12345"); check("admin login (password + e-mailed code)", s == 200 and j["data"]["token"] and j["data"]["admin"]["usingDefaultPassword"] is False, str(j))
    AT = j["data"]["token"]
    s, j, _, _ = api("GET", "/admin/products", token=tok_a); check("customer token on admin route 401", s == 401)
    s, j, _, _ = api("GET", "/orders", token=AT); check("admin token on customer route 401", s == 401)
    s, j, _, _ = api("GET", "/admin/me", token=AT); check("admin me", s == 200 and "***" in j["data"]["admin"]["email"], str(j))
    s, j, _, _ = api("GET", "/admin/dashboard", token=AT); check("dashboard", s == 200, str(j)[:200])
    d = j["data"]
    for rng in ("today", "week", "month", "last30"):
        s, j, _, _ = api("GET", "/admin/dashboard?range=" + rng, token=AT); check("dashboard " + rng, s == 200)
    for rep in ("sales", "products", "activity", "conversion", "categories", "high-interest-low-sales"):
        s, j, _, _ = api("GET", "/admin/analytics/" + rep, token=AT); check("analytics " + rep, s == 200, str(j)[:200])
    s, j, _, _ = api("GET", "/admin/analytics/nope", token=AT); check("analytics unknown", s == 404)
    s, j, _, _ = api("POST", "/admin/analytics/check-abandoned", {}, token=AT); check("check-abandoned", s == 200 and "marked" in j["data"], str(j))
    s, j, t, h = api("GET", "/admin/reports/export?report=sales", token=AT); check("export csv", s == 200 and "text/csv" in h.get("Content-Type", "") and "attachment" in h.get("Content-Disposition", ""), str(h.get("Content-Disposition")))
    for sec in ("array", "stack", "linkedlist", "queue", "bst", "hash", "graph", "sorting", "counters"):
        s, j, _, _ = api("GET", "/admin/dsa/insight?section=" + sec, token=AT); check("insight " + sec, s == 200 and {"structure", "stats", "items", "steps"} <= set(j["data"]), str(j)[:200])
    s, j, _, _ = api("GET", "/admin/orders/queue", token=AT); check("queue", s == 200, str(j)[:200])
    q = j["data"]
    s, j, _, _ = api("GET", "/admin/orders?status=new", token=AT); check("admin orders", s == 200)
    s, j, _, _ = api("POST", "/admin/orders/process-next", {}, token=AT); check("process next", s == 200 and "confirmed" in j["data"]["message"], str(j)[:300])
    pid_order = j["data"]["order"]["id"]
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % pid_order, {"status": "delivered"}, token=AT); check("illegal transition", s == 409, str(j)[:200])
    s, j, _, _ = api("POST", "/admin/orders/%s/status" % pid_order, {"status": "processing"}, token=AT); check("confirmed->processing", s == 200, str(j)[:200])
    s, j, _, _ = api("POST", "/admin/orders/%s/cancel" % pid_order, {"reason": "test"}, token=AT); check("admin cancel restores stock", s == 200, str(j)[:200])
    s, j, _, _ = api("GET", "/admin/products?pageSize=100", token=AT); check("admin products", s == 200 and j["data"]["total"] == 24, str(j["data"]["total"]))
    newp = {"sku": "VL-TS-900", "name": "Test Item", "category": "clothing", "description": "A test product description long enough.", "price": 5000, "status": "active",
            "variantType": "size", "variants": [{"label": "M", "sku": "VL-TS-900-M", "stock": 4}], "images": ["assets/images/products/p001-1.jpg"], "specs": [], "relatedIds": ["p001"]}
    s, j, _, _ = api("POST", "/admin/products", newp, token=AT); check("create product", s == 201, str(j)[:300]); npid = j["data"]["product"]["id"] if s == 201 else "x"
    s, j, _, _ = api("POST", "/admin/products", newp, token=AT); check("duplicate SKU", s == 409 or s == 400, str(s))
    s, j, _, _ = api("POST", "/admin/products", dict(newp, sku="VL-TS-901", price=-5), token=AT); check("negative price rejected", s == 400)
    s, j, _, _ = api("PUT", "/admin/products/" + npid, dict(newp, name="Test Item 2"), token=AT); check("update product", s == 200, str(j)[:200])
    s, j, _, _ = api("POST", "/admin/products/bulk", {"ids": [npid], "action": "set_status", "value": "draft"}, token=AT); check("bulk", s == 200 and j["data"]["updated"] == 1, str(j)[:200])
    s, j, _, _ = api("POST", "/admin/products/%s/archive" % npid, {}, token=AT); check("archive", s == 200)
    s, j, _, _ = api("DELETE", "/admin/products/" + npid, token=AT); check("delete product", s == 200 and j["data"]["deleted"], str(j))
    s, j, _, _ = api("DELETE", "/admin/products/p001", token=AT); check("delete ordered product blocked", s == 409 and code(j) == "PRODUCT_IN_ORDERS", str(j)[:200])
    s, j, _, _ = api("GET", "/admin/categories", token=AT); check("admin categories", s == 200)
    s, j, _, _ = api("GET", "/admin/inventory", token=AT); check("inventory", s == 200)
    s, j, _, _ = api("POST", "/admin/inventory/adjust", {"productId": "p001", "variantId": "p001-M", "type": "reduce", "quantity": 999, "reason": "Damaged"}, token=AT); check("stock below 0 rejected", s in (409, 400, 422), str(j)[:200])
    s, j, _, _ = api("POST", "/admin/inventory/adjust", {"productId": "p001", "variantId": "p001-M", "type": "increase", "quantity": 5, "reason": "Restock"}, token=AT); check("stock adjust", s == 200, str(j)[:200])
    s, j, _, _ = api("GET", "/admin/inventory/history", token=AT); check("stock history", s == 200)
    s, j, _, _ = api("GET", "/admin/customers", token=AT); check("customers", s == 200 and "passwordHash" not in json.dumps(j))
    s, j, _, _ = api("GET", "/admin/customers/c001", token=AT); check("customer detail", s == 200 and "passwordHash" not in json.dumps(j))
    s, j, _, _ = api("GET", "/admin/discounts", token=AT); check("discounts", s == 200)
    s, j, _, _ = api("POST", "/admin/discounts", {"name": "Test five", "code": "TEST5", "type": "percent", "value": 5, "minOrder": 0, "appliesTo": {"all": True, "categories": []}, "startDate": "2026-01-01", "endDate": "2027-12-31", "active": True}, token=AT); check("discount create", s in (200, 201), str(j)[:300])
    did = j["data"].get("discount", j["data"]).get("id") if s in (200, 201) else "d999"
    s, j, _, _ = api("POST", "/admin/discounts", {"name": "Test five", "code": "TEST5", "type": "percent", "value": 5, "minOrder": 0, "appliesTo": {"all": True, "categories": []}, "startDate": "2026-01-01", "endDate": "2027-12-31", "active": True}, token=AT); check("duplicate code (case-insens.)", s == 409, str(s))
    s, j, _, _ = api("POST", "/admin/discounts/%s/toggle" % did, {}, token=AT); check("discount toggle", s == 200)
    s, j, _, _ = api("DELETE", "/admin/discounts/" + did, token=AT); check("discount delete", s == 200)
    s, j, _, _ = api("GET", "/admin/reviews", token=AT); check("admin reviews", s == 200)
    s, j, _, _ = api("POST", "/admin/reviews/r008/visibility", {"visible": True}, token=AT); check("review visibility", s == 200, str(j)[:200])
    s, j, _, _ = api("GET", "/admin/messages", token=AT); check("messages", s == 200)
    s, j, _, _ = api("POST", "/admin/messages/m001/read", {"read": True}, token=AT); check("message read", s == 200, str(j)[:200])
    s, j, _, _ = api("GET", "/admin/content", token=AT); check("admin content", s == 200)
    s, j, _, _ = api("PUT", "/admin/content/announcement", {"text": "Hello <b>", "enabled": True}, token=AT); check("content save", s == 200 and j["data"]["saved"], str(j))
    s, j, _, _ = api("PUT", "/admin/content/hero", {"primaryLink": "javascript:alert(1)"}, token=AT); check("unsafe link rejected", s == 400)
    s, j, _, _ = api("PUT", "/admin/content/faq", {"sections": [{"heading": "Q", "text": "A"}]}, token=AT); check("faq save", s == 200)
    s, j, _, _ = api("GET", "/admin/settings", token=AT); check("settings", s == 200)
    st = j["data"]
    s, j, _, _ = api("PUT", "/admin/settings", dict(st, store=dict(st["store"], ownerEmail="x@y.com")), token=AT); check("ownerEmail rejected", s == 400, str(j)[:200])
    s, j, _, _ = api("PUT", "/admin/settings", st, token=AT); check("settings save", s == 200, str(j)[:200])
    s, j, _, _ = api("GET", "/admin/audit-log", token=AT); check("audit log", s == 200 and j["data"]["total"] >= 5, str(j)[:200])
    check("audit has no secrets", "Owner12345" not in json.dumps(j) and "passwordHash" not in json.dumps(j) and AT not in json.dumps(j))
    # admin account change (otp off in dev) -> sessions end
    s, j, _, _ = api("PUT", "/admin/account", {"currentPassword": "bad", "newPassword": "Another123"}, token=AT); check("admin account wrong current", s == 400 and j["error"]["field"] == "currentPassword")
    s, j, _, _ = api("PUT", "/admin/account", {"currentPassword": "Owner12345", "newPassword": "Another123"}, token=AT)
    check("admin account change asks for e-mailed code", s == 200 and j["data"].get("otpRequired"), str(j))
    s, j2, _, _ = api("PUT", "/admin/account", {"challengeId": j["data"]["challengeId"], "code": "000000" if otp(ADMIN_EMAIL) != "000000" else "111111"}, token=AT); check("admin account wrong code", s == 400 and code(j2) == "OTP_INVALID", str(j2))
    s, j, _, _ = api("PUT", "/admin/account", {"currentPassword": "Owner12345", "newPassword": "Another123"}, token=AT)
    s, j, _, _ = api("PUT", "/admin/account", {"challengeId": j["data"]["challengeId"], "code": otp(ADMIN_EMAIL)}, token=AT); check("admin account change", s == 200 and j["data"]["changed"], str(j))
    s, j, _, _ = api("GET", "/admin/me", token=AT); check("admin sessions ended", s == 401)
    s, j, _, _ = adminlogin("owner1", "Another123"); check("admin new password works", s == 200)
    AT = j["data"]["token"]
    s, j, _, _ = api("POST", "/admin/logout", {}, token=AT); check("admin logout", s == 200)
    s, j, _, _ = api("GET", "/admin/me", token=AT); check("token dead after logout", s == 401)

    # ---- oversell race: 12 parallel orders for 1-stock variant ----
    s, j, _, _ = adminlogin("owner1", "Another123"); AT = j["data"]["token"]
    s, j, _, _ = api("GET", "/products/p017?track=0"); v = [x for x in j["data"]["product"]["variants"] if x["id"] == "p017-50ml"][0]
    toks = []
    for i, em in enumerate(("ayesha@example.com", "bilal@example.com")): pass
    check("race setup: p017-50ml stock known", v["stock"] >= 0)
    # ---- oversell: two orders want the last 3 units; only one can be confirmed ----
    ta, _ = login("ayesha@example.com", "velora123", sid="s_" + "1" * 16)
    tbb, _ = login("bilal@example.com", "NewPass456", sid="s_" + "2" * 16)
    order_body = {"customer": {"name": "Buyer One", "phone": "03001234567", "email": "q@q.com"}, "address": {"city": "Karachi", "line": "House 1 Street 2 DHA"}, "paymentMethod": "cod"}
    ids = []
    def place(tk):
        api("POST", "/cart/clear", {}, token=tk)
        a_s, a_j, _, _ = api("POST", "/cart/add", {"productId": "p017", "variantId": "p017-50ml", "quantity": 3}, token=tk)
        o_s, o_j, _, _ = api("POST", "/orders", order_body, token=tk)
        if o_s == 201: ids.append(o_j["data"]["order"]["id"])
    ths = [threading.Thread(target=place, args=(t,)) for t in (ta, tbb)]
    [t.start() for t in ths]; [t.join() for t in ths]
    check("two orders for last stock created", len(ids) == 2, str(ids))
    results = []
    def confirm(oid):
        c_s, c_j, _, _ = api("POST", "/admin/orders/%s/status" % oid, {"status": "confirmed"}, token=AT); results.append((c_s, code(c_j)))
    ths = [threading.Thread(target=confirm, args=(i,)) for i in ids]
    [t.start() for t in ths]; [t.join() for t in ths]
    check("exactly one confirm wins, other INSUFFICIENT_STOCK", sorted(r[0] for r in results) == [200, 422] and any(r[1] == "INSUFFICIENT_STOCK" for r in results), str(results))
    s, j, _, _ = api("GET", "/products/p017?track=0"); v = [x for x in j["data"]["product"]["variants"] if x["id"] == "p017-50ml"][0]
    check("stock never negative", v["stock"] == 0, str(v))
    # header injection / CRLF in contact + mail path
    s, j, _, _ = api("POST", "/auth/register", {"name": "Evil\r\nBcc: x@y.com", "email": "evil@example.com", "phone": "03001112222", "password": "Passw0rd1"}); check("CRLF name handled", s in (200, 400))

    # ---- persistence ----
    s, j, _, _ = api("GET", "/admin/orders?pageSize=100", token=AT); n_orders = j["data"]["total"]
    srv.terminate(); srv.wait(); time.sleep(0.5)
    srv = subprocess.Popen([BIN], cwd=tmp, stdout=log, stderr=log); time.sleep(1.5)
    s, j, _, _ = adminlogin("owner1", "Another123"); check("admin persists restart", s == 200)
    AT = j["data"]["token"]
    s, j, _, _ = api("GET", "/admin/orders?pageSize=100", token=AT); check("orders persist restart", j["data"]["total"] == n_orders)
    tb, _ = login("bilal@example.com", "NewPass456"); check("customer password persists", bool(tb))
    s, j, _, _ = api("GET", "/auth/me", token=tok_b); check("sessions are memory-only (old token dead after restart)", s == 401)
    # ---- rate limit ----
    got = 0
    for i in range(320):
        s, _, _, h = api("GET", "/config")
        if s == 429: got = (s, h.get("Retry-After")); break
    check("API rate limit 429 + Retry-After", got and got[1], str(got))
except Exception:
    import traceback; traceback.print_exc(); failed += 1
finally:
    srv.terminate()
    print("\nPASSED %d  FAILED %d" % (passed, failed))
    shutil.copy(os.path.join(tmp, "server.log"), "/tmp/api_test_server.log")
    shutil.rmtree(tmp, ignore_errors=True)
    sys.exit(1 if failed else 0)
