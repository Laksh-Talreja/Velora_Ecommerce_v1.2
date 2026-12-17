#!/usr/bin/env python3
"""Regression sweep of existing features + page renders. Drives the REAL frontend (USE_MOCK=false) in headless Chromium against a temp copy of the REAL backend (mail_mode=console).
E-mailed codes are read from the server log, exactly as a person would read them from an inbox.
Usage: python3 tests/ui_check.py [server-binary]    (needs: playwright + chromium)"""
import json, os, re, shutil, subprocess, sys, tempfile, time, urllib.request
from playwright.sync_api import sync_playwright

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin", "velora_server")
PORT = 18096
tmp = tempfile.mkdtemp(prefix="velora_uireg_")
for d in ("data", "config", "frontend"): shutil.copytree(os.path.join(ROOT, d), os.path.join(tmp, d))
p = os.path.join(tmp, "config/settings.ini")
txt = open(p).read().replace("port=8080", "port=%d" % PORT).replace("mail_mode=smtp", "mail_mode=console"); open(p, "w").write(txt)
ADMIN_EMAIL = "owner@example.com"
subprocess.run([BIN, "--setup-admin"], cwd=tmp, env=dict(os.environ, VELORA_ADMIN_PASSWORD="Owner12345"), input="owner1\nStore Owner\n%s\n" % ADMIN_EMAIL, text=True, capture_output=True)
LOG = os.path.join(tmp, "server.log")
srv = subprocess.Popen([BIN], cwd=tmp, stdout=open(LOG, "w"), stderr=subprocess.STDOUT); time.sleep(2)
BASE = "http://127.0.0.1:%d" % PORT
PNG = os.path.join(tmp, "test.png")
import base64
open(PNG, "wb").write(base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg=="))
problems, steps = [], []

def note(ok, what):
    steps.append((ok, what))
    if not ok: problems.append("STEP FAILED: " + what)

def otp(to):
    for _ in range(40):
        txt = open(LOG, errors="replace").read()
        for blk in reversed(txt.split("===== SIMULATED EMAIL =====")):
            if ("To: " + to + "\n") in blk:
                m = re.search(r"\b(\d{6})\b", blk)
                if m: return m.group(1)
        time.sleep(0.15)
    return "000000"

def watch(page, label):
    page.on("console", lambda m: problems.append("%s console %s: %s @ %s" % (label, m.type, m.text, page.url)) if m.type == "error" and "favicon" not in m.text and "ERR_TUNNEL" not in m.text and "status of 4" not in m.text else None)
    page.on("pageerror", lambda e: problems.append("%s pageerror: %s @ %s" % (label, e, page.url)))
    page.on("response", lambda r: problems.append("%s API %d %s %s" % (label, r.status, r.request.method, r.url)) if "/api/" in r.url and r.status >= 500 else None)

def api(method, path, body=None, token=None):
    req = urllib.request.Request(BASE + "/api" + path, data=json.dumps(body).encode() if body is not None else None, method=method,
                                 headers={"Content-Type": "application/json", **({"Authorization": "Bearer " + token} if token else {})})
    try: return json.loads(urllib.request.urlopen(req).read())
    except urllib.error.HTTPError as e: return json.loads(e.read())

def admin_login(a, user="owner1", pw="Owner12345"):
    a.goto(BASE + "/admin/login.html"); a.fill("#admin-login input[name=username]", user); a.fill("#admin-login input[name=password]", pw)
    a.click("#admin-login button[type=submit]"); a.wait_for_selector("#admin-otp", timeout=8000)
    page_text = a.locator("body").inner_text()
    note(not re.search(r"\b\d{6}\b", page_text), "admin login code step does not display any 6-digit code")
    a.fill("#admin-otp input[name=code]", otp(ADMIN_EMAIL)); a.click("#admin-otp button[type=submit]")
    a.wait_for_url(re.compile(r"admin/(index|dashboard)?\.?"), timeout=8000) if False else a.wait_for_timeout(1500)


def settle(pg, ms=500):
    pg.wait_for_load_state("networkidle"); pg.wait_for_timeout(ms)

try:
    with sync_playwright() as pw:
        br = pw.chromium.launch(args=["--no-proxy-server"])
        ctx = br.new_context(viewport={"width": 1280, "height": 900}); page = ctx.new_page(); watch(page, "cust")

        # every public page renders
        for path in ("index.html", "catalog.html", "catalog.html?category=watches", "product.html?id=p001", "contact.html", "faq.html", "about.html", "shipping-returns.html", "cart.html", "compare.html", "wishlist.html", "login.html", "register.html", "forgot-password.html", "404.html"):
            page.goto(BASE + "/" + path); settle(page, 300)
            note(page.locator("body").inner_text().strip() != "", "renders " + path)
        page.goto(BASE + "/catalog.html"); settle(page)
        n = page.locator(".product-card").count(); note(n >= 12, "catalog shows %d products" % n)

        # search (existing feature): the URL query drives the catalog
        page.goto(BASE + "/catalog.html?q=watch"); settle(page)
        m = page.locator(".product-card").count(); note(0 < m < n, "search 'watch' narrows the catalog (%d -> %d)" % (n, m))

        # compare works for guests
        page.goto(BASE + "/product.html?id=p001"); settle(page)
        page.click("[data-action=compare].btn-outline"); page.wait_for_timeout(800)
        note("In Compare" in page.locator("[data-action=compare].btn-outline").inner_text(), "compare button toggles")
        page.goto(BASE + "/product.html?id=p002"); settle(page); page.click("[data-action=compare].btn-outline"); page.wait_for_timeout(800)
        page.goto(BASE + "/compare.html"); settle(page)
        note("Linen Overshirt" in page.locator("main").inner_text() and "Tailored Wool Blazer" in page.locator("main").inner_text(), "compare page lists both products")
        # wishlist needs an account: a guest is sent to login
        page.goto(BASE + "/product.html?id=p001"); settle(page); page.click("[data-action=wishlist].btn-outline"); page.wait_for_timeout(1500)
        note("login" in page.url, "guest wishlist click asks to log in: " + page.url)

        # customer registration with e-mailed OTP
        page.goto(BASE + "/register.html"); settle(page, 300)
        em = "newcust@example.com"
        for nm, val in (("name", "New Customer"), ("email", em), ("phone", "03111234567"), ("password", "Strong1234!"), ("confirm", "Strong1234!"), ("confirmPassword", "Strong1234!")):
            if page.locator("#auth-form input[name=%s]" % nm).count(): page.fill("#auth-form input[name=%s]" % nm, val)
        page.click("#auth-form button[type=submit]")
        try:
            page.wait_for_selector("#otp-form", timeout=8000)
            note(not re.search(r"\b\d{6}\b", page.locator("body").inner_text()), "registration OTP step shows no code")
            page.fill("#otp-form input[name=code]", otp(em)); page.click("#otp-form button[type=submit]"); page.wait_for_timeout(1500)
            note("register" not in page.url, "registration completes with e-mailed code: " + page.url)
        except Exception as e:
            note(False, "registration OTP step reached (%s)" % e)

        # fresh customer login, cart, undo, discount, checkout (COD)
        c2 = br.new_context(viewport={"width": 1280, "height": 900}).new_page(); watch(c2, "cust2")
        c2.goto(BASE + "/login.html"); c2.fill("#auth-form input[name=email]", "ayesha@example.com"); c2.fill("#auth-form input[name=password]", "velora123")
        c2.click("#auth-form button[type=submit]"); c2.wait_for_selector("#otp-form"); c2.fill("#otp-form input[name=code]", otp("ayesha@example.com")); c2.click("#otp-form button[type=submit]"); c2.wait_for_timeout(1500)
        c2.goto(BASE + "/orders.html"); settle(c2); note("ORD-1001" in c2.content(), "orders page lists the customer's ORD-1001")
        c2.goto(BASE + "/product.html?id=p001"); settle(c2); c2.click("[data-action=wishlist].btn-outline"); c2.wait_for_timeout(900)
        note("Saved" in c2.locator("[data-action=wishlist].btn-outline").inner_text(), "logged-in wishlist toggles to Saved")
        c2.goto(BASE + "/wishlist.html"); settle(c2); note("Linen Overshirt" in c2.locator("main").inner_text(), "wishlist page lists the saved product")
        c2.goto(BASE + "/product.html?id=p003"); settle(c2)
        try: c2.locator("[data-variant]").nth(0).click(timeout=1500)
        except Exception: pass
        c2.fill("input[name=quantity], #qty, input[type=number]", "3") if c2.locator("input[name=quantity], #qty, input[type=number]").count() else None; c2.click("#add"); c2.wait_for_timeout(1000)
        c2.goto(BASE + "/cart.html"); settle(c2)
        note(c2.locator(".line-item").count() >= 1, "cart shows the added item")
        c2.fill("#code", "VELORA10"); c2.click("#discount-form button[type=submit]"); c2.wait_for_timeout(900)
        note("VELORA10" in c2.locator("main").inner_text(), "discount VELORA10 applies")
        c2.locator("[data-remove]:visible").first.click(); c2.wait_for_timeout(800)
        note(c2.locator(".line-item").count() == 0, "removing the item empties the cart")
        c2.click("[data-undo]"); c2.wait_for_timeout(900)
        note(c2.locator(".line-item").count() >= 1, "Undo restores the removed item")
        c2.goto(BASE + "/checkout.html"); settle(c2)
        for nm, val in (("customer.name", "Ayesha Khan"), ("customer.phone", "03001234567"), ("address.city", "Karachi"), ("address.line", "House 12 Street 4 DHA Phase 6")):
            loc = c2.locator("main [name='%s']" % nm).first
            if loc.input_value() == "": loc.fill(val)
        c2.locator("main button:has-text('Continue to Payment')").click(); c2.wait_for_timeout(1200)
        c2.locator("main input[type=radio][value=cod]").check(force=True); c2.locator("main input[name=terms]").check()
        c2.locator("main button:has-text('Place Order'), main button[type=submit]:has-text('Place')").first.click(); c2.wait_for_timeout(2500)
        note("confirmation" in c2.url, "COD checkout reaches confirmation: " + c2.url)

        # admin: all pages, process next order, DSA insight
        a = br.new_context(viewport={"width": 1280, "height": 900}).new_page(); watch(a, "admin"); admin_login(a)
        note("login.html" not in a.url, "admin logged in: " + a.url)
        for pg in ("index", "products", "inventory", "orders", "customers", "discounts", "reviews", "messages", "content", "analytics", "dsa-insight", "settings", "staff"):
            a.goto("%s/admin/%s.html" % (BASE, pg)); settle(a, 600)
            txt = a.locator("main").inner_text()
            note("login" not in a.url and len(txt) > 20 and "Something went wrong" not in txt, "admin/%s renders (%d chars)" % (pg, len(txt)))
        a.goto(BASE + "/admin/orders.html"); settle(a)
        before = a.locator("#queue-chip").inner_text()
        a.click("[data-process]"); a.wait_for_timeout(1500)
        after = a.locator("#queue-chip").inner_text()
        nb, na = int(re.search(r"\d+", before).group()), int(re.search(r"\d+", after).group())
        note(na == nb - 1, "Process Next Order takes exactly one order off the queue (%s -> %s)" % (before, after))
        a.goto(BASE + "/admin/dsa-insight.html"); settle(a)
        runs = a.locator("[data-run], button:has-text('Run')"); k = runs.count()
        for i in range(k):
            try: runs.nth(i).click(timeout=1000); a.wait_for_timeout(250)
            except Exception: pass
        note("Something went wrong" not in a.locator("main").inner_text() and k > 0, "DSA insight: %d run buttons clicked, no error" % k)

        # mobile viewport: no horizontal scroll on key pages
        mob = br.new_context(viewport={"width": 390, "height": 800}).new_page(); watch(mob, "mobile")
        for path in ("index.html", "catalog.html", "product.html?id=p001", "cart.html", "contact.html", "login.html"):
            mob.goto(BASE + "/" + path); settle(mob, 300)
            ov = mob.evaluate("document.documentElement.scrollWidth - document.documentElement.clientWidth")
            note(ov <= 2, "mobile %s has no horizontal overflow (%dpx)" % (path, ov))
        br.close()
finally:
    srv.terminate()
    for ok, w in steps: print(("ok   " if ok else "FAIL ") + w)
    print("\nPROBLEMS:", len(problems))
    for x in problems: print(" -", x)
    shutil.rmtree(tmp, ignore_errors=True)
