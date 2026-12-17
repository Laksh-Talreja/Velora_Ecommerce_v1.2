#!/usr/bin/env python3
"""Drives the REAL frontend (USE_MOCK=false) in headless Chromium against a temp copy of the REAL backend (mail_mode=console).
E-mailed codes are read from the server log, exactly as a person would read them from an inbox.
Usage: python3 tests/ui_check_v12.py [server-binary]    (needs: playwright + chromium)"""
import json, os, re, shutil, subprocess, sys, tempfile, time, urllib.request
from playwright.sync_api import sync_playwright

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin", "velora_server")
PORT = 18095
tmp = tempfile.mkdtemp(prefix="velora_ui12_")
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

try:
    with sync_playwright() as pw:
        br = pw.chromium.launch(args=["--no-proxy-server"])
        ctx = br.new_context(viewport={"width": 1280, "height": 900}); page = ctx.new_page(); watch(page, "shop")

        # ---------- customer login: code only by e-mail ----------
        page.goto(BASE + "/login.html"); page.fill("input[name=email]", "ayesha@example.com"); page.fill("input[name=password]", "velora123")
        page.click("#auth-form button[type=submit]"); page.wait_for_selector("#otp-form", timeout=8000)
        note(page.locator("[data-demo-code]").count() == 0 and not re.search(r"\b\d{6}\b", page.locator("body").inner_text()), "customer OTP step shows no code on the page")
        page.fill("#otp-form input[name=code]", "000000"); page.click("#otp-form button[type=submit]"); page.wait_for_timeout(800)
        note("incorrect" in page.locator("#otp-form").inner_text().lower() or "attempt" in page.locator("body").inner_text().lower(), "wrong code -> clear error message")
        page.fill("#otp-form input[name=code]", otp("ayesha@example.com")); page.click("#otp-form button[type=submit]"); page.wait_for_timeout(1500)
        note("login" not in page.url, "correct e-mailed code logs the customer in: " + page.url)

        # ---------- customer forgot / reset password ----------
        ctx2 = br.new_context(viewport={"width": 1280, "height": 900}); f = ctx2.new_page(); watch(f, "forgot")
        f.goto(BASE + "/login.html"); note(f.locator("a[href*='forgot-password']").count() > 0, "login page has a Forgot password link")
        f.goto(BASE + "/forgot-password.html"); f.fill("#forgot-form input[name=email]", "bilal@example.com"); f.click("#forgot-form button[type=submit]"); f.wait_for_timeout(1200)
        note(f.locator("#reset-form input[name=code]").count() == 1 and f.locator("#reset-form input[name=newPassword]").count() == 1, "forgot step 2 asks for code + new password")
        f.fill("#reset-form input[name=code]", otp("bilal@example.com"))
        pwd = f.locator("#reset-form input[name=newPassword]")
        pwd.first.fill("short"); f.click("#reset-form button[type=submit]"); f.wait_for_timeout(600)
        note("password" in f.locator("body").inner_text().lower() and "login.html" not in f.url, "weak new password -> inline error, stays on form")
        pwd.first.fill("BrandNew789")
        extra = f.locator("#reset-form input[name=confirm]")
        if extra.count(): extra.first.fill("BrandNew789")
        f.click("#reset-form button[type=submit]"); f.wait_for_timeout(1500)
        api_login = api("POST", "/auth/login", {"email": "bilal@example.com", "password": "BrandNew789"})
        note(api_login.get("ok") is True, "after UI reset, the new password works against the API")
        ctx2.close()

        # ---------- admin login with e-mailed code ----------
        a = ctx.new_page(); watch(a, "admin")
        admin_login(a)
        note("login.html" not in a.url, "admin reaches the dashboard after password + e-mailed code: " + a.url)
        # wrong passwords -> lockout with server-synced countdown (use a second browser context = same IP; do it after the other checks)

        # ---------- admin: add a WATCH with bullet description, colours + real uploads ----------
        a.goto(BASE + "/admin/products.html"); a.wait_for_selector("[data-add-product]", timeout=8000); a.click("[data-add-product]")
        a.wait_for_selector("form[id] input[name=name]", timeout=8000)
        F = "aside form"
        # empty submit -> field-specific errors, nothing cleared
        a.fill(F + " input[name=name]", "Aurum Chrono"); a.select_option(F + " select[name=category]", "watches")
        a.click("aside button[type=submit]"); a.wait_for_timeout(600)
        errs = a.locator(F + " .field-error:visible, " + F + " .has-error").count()
        note(errs >= 1 and a.input_value(F + " input[name=name]") == "Aurum Chrono", "invalid submit shows field errors and keeps typed values (%d error nodes)" % errs)
        a.fill(F + " input[name=sku]", "VL-W-501"); a.fill(F + " input[name=price]", "45000")
        a.check(F + " input[name=descriptionFormat][value=bullets]"); a.wait_for_timeout(200)
        for i, t in enumerate(["Sapphire crystal glass", "Water resistant to 50 m", "Italian leather strap"]):
            if a.locator(F + " [data-bullet]").count() <= i: a.click(F + " [data-add-bullet]")
            a.fill(F + " [data-bullet='%d']" % i, t)
        a.set_input_files(F + " input[data-upload=main]", PNG); a.wait_for_timeout(1200)
        note(a.locator(F + " [data-upload-box=main] figure").count() == 1, "main image uploaded through the real upload API (thumbnail shown)")
        a.click(F + " [data-preset-color='Black']"); a.click(F + " [data-preset-color='Gold']"); a.wait_for_timeout(300)
        cards = a.locator(F + " [data-color-card]"); note(cards.count() == 2, "two colour cards (Black, Gold)")
        for i in range(cards.count()):
            cards.nth(i).locator("input[type=file]").set_input_files(PNG); a.wait_for_timeout(900)
        a.fill(F + " [data-stock]:nth-of-type(1)", "21") if False else None
        stocks = a.locator(F + " [data-stock]"); note(stocks.count() == 2, "stock input per colour (%d)" % stocks.count())
        stocks.nth(0).fill("21"); stocks.nth(1).fill("3")
        a.fill(F + " input[name=maxPerOrder]", "") 
        a.click("aside button[type=submit]"); a.wait_for_timeout(1500)
        res = api("POST", "/admin/login", {"username": "x", "password": "y"})  # no-op: keep API warm
        tok = a.evaluate("() => { for (const k of Object.keys(sessionStorage).concat(Object.keys(localStorage))) { } return null }")
        # read the product back through the public API
        items = api("GET", "/products?q=Aurum&pageSize=10")["data"]["items"]
        prod = items[0] if items else None
        note(prod is not None, "product saved from the UI and visible in the storefront API")
        if prod:
            full = api("GET", "/products/" + prod["id"] + "?track=0")["data"]["product"]
            note(full["descriptionFormat"] == "bullets" and len(full["descriptionItems"]) == 3, "bullets stored as 3 separate items: %s" % full["descriptionItems"])
            note(len(full["colors"]) == 2 and all(len(c["images"]) == 1 and c["images"][0].startswith("assets/uploads/") for c in full["colors"]), "each colour has its own uploaded image")
            note(sorted(v["stock"] for v in full["variants"]) == [3, 21], "variant stock saved per colour: %s" % [(v["label"], v["stock"]) for v in full["variants"]])
            PID = prod["id"]
            # storefront
            c = ctx.new_page(); watch(c, "product")
            c.goto(BASE + "/product.html?id=" + PID); c.wait_for_selector("[data-color]", timeout=8000)
            note(c.locator("[data-testid=description-bullets] li").count() == 3, "product page renders bullets as a list (3 <li>)")
            src0 = c.locator("[data-gallery-main]").first.get_attribute("src")
            c.click("[data-color='Gold']"); c.wait_for_timeout(500)
            note(c.locator("[data-color='Gold']").get_attribute("aria-pressed") == "true", "clicking Gold selects the colour")
            srcs = c.locator(".gallery-main img, .gallery-thumbs img").evaluate_all("els => els.map(e => e.getAttribute('src'))")
            note(any("assets/uploads/" in (x or "") for x in srcs), "gallery shows the colour's own uploaded image(s): %s" % srcs[:3])
            c.goto(BASE + "/product.html?id=" + PID); c.wait_for_selector("[data-color]")
            c.click("#add"); c.wait_for_timeout(700)
            body_txt = c.locator("body").inner_text().lower()
            note("select" in body_txt or "choose" in body_txt, "add-to-cart without choosing a colour is blocked with a message")
            c.click("[data-color='Black']"); c.wait_for_timeout(300)
            for _ in range(25):
                plus = c.locator('.qty [data-step="1"]')
                if plus.count() == 0 or plus.first.is_disabled(): break
                plus.first.click(); c.wait_for_timeout(20)
            qv = c.locator(".qty input").first
            val = qv.input_value() if qv.count() else "?"
            note(val == "21", "quantity can go up to the stock of 21 (not 7 / 10): %s" % val)
            c.close()
            # archive / unarchive through the admin UI
            a.goto(BASE + "/admin/products.html"); a.wait_for_load_state("networkidle"); a.wait_for_timeout(500)
            a.fill("[data-filter=q]", "Aurum"); a.wait_for_timeout(800)
            row = a.locator("tr:has-text('Aurum Chrono')").first
            row.locator("[data-act=archive]").click(); a.wait_for_timeout(400)
            a.locator("[role=dialog] button:has-text('Archive'), .modal button:has-text('Archive')").last.click(); a.wait_for_timeout(1000)
            st = api("GET", "/products/" + PID)
            note(st.get("ok") is False, "archived product disappears from the storefront")
            a.fill("[data-filter=q]", "Aurum"); a.select_option("[data-filter=status]", "archived"); a.wait_for_timeout(900)
            row = a.locator("tr:has-text('Aurum Chrono')").first
            note(row.locator("[data-act=unarchive]").count() == 1, "archived product offers an Unarchive action")
            row.locator("[data-act=unarchive]").click(); a.wait_for_timeout(1000)
            st = api("GET", "/products/" + PID + "?track=0")
            note(st.get("ok") is True and st["data"]["product"]["status"] == "active", "unarchived product is back on the storefront")

            # edit keeps bullets/colours/stock
            a.select_option("[data-filter=status]", ""); a.wait_for_timeout(700)
            a.locator("tr:has-text('Aurum Chrono') [data-act=edit]").click(); a.wait_for_selector("aside form input[name=name]"); a.wait_for_timeout(600)
            note(a.locator("aside [data-bullet]").count() == 3 and a.locator("aside input[name=descriptionFormat][value=bullets]").is_checked(), "edit form re-opens with bullet format and 3 bullet inputs")
            note(a.locator("aside [data-color-card]").count() == 2 and a.locator("aside [data-color-card] .upload-thumb").count() >= 2, "edit form keeps both colours with their images")
            a.fill("aside input[name=price]", "0"); a.click("aside button[type=submit]"); a.wait_for_timeout(500)
            note(a.input_value("aside input[name=name]") == "Aurum Chrono" and a.locator("aside [data-bullet]").count() == 3, "failed save keeps everything the owner entered")
            a.click("aside [data-close-panel]"); a.wait_for_timeout(300)

            # ---------- contact settings -> storefront links ----------
            a.goto(BASE + "/admin/settings.html"); a.wait_for_load_state("networkidle"); a.wait_for_timeout(600)
            for nm, val in (("email", "shop@example.com"), ("phone", "0300 1112233"), ("whatsapp", "0300 1112233")):
                loc = a.locator("input[name=%s], input[name='store.%s']" % (nm, nm)).first
                if loc.count(): loc.fill(val)
                else: note(False, "settings has a field for " + nm)
            a.locator("main button[type=submit], main button:has-text('Save')").first.click(); a.wait_for_timeout(1200)
            cfg = api("GET", "/config")["data"]["contact"]
            note(cfg.get("email") == "shop@example.com" and cfg.get("whatsapp") == "+923001112233", "admin contact settings saved: %s" % {k: cfg.get(k) for k in ("email", "phone", "whatsapp")})
            c = ctx.new_page(); watch(c, "contact"); c.goto(BASE + "/contact.html"); c.wait_for_load_state("networkidle"); c.wait_for_timeout(500)
            hrefs = c.locator("a").evaluate_all("els => els.map(e => e.getAttribute('href'))")
            note("mailto:shop@example.com" in hrefs and any((h or "").startswith("tel:+92") for h in hrefs) and any("wa.me/923001112233" in (h or "") for h in hrefs), "contact page has mailto:, tel: and wa.me links")
            c.close()

            # ---------- checkout ----------
            u = br.new_context(viewport={"width": 1280, "height": 900}); k = u.new_page(); watch(k, "checkout")
            k.goto(BASE + "/login.html"); k.fill("#auth-form input[name=email]", "ayesha@example.com"); k.fill("#auth-form input[name=password]", "velora123")
            k.click("#auth-form button[type=submit]"); k.wait_for_selector("#otp-form"); k.fill("#otp-form input[name=code]", otp("ayesha@example.com")); k.click("#otp-form button[type=submit]"); k.wait_for_timeout(1500)
            k.goto(BASE + "/product.html?id=" + PID); k.wait_for_selector("[data-color]"); k.click("[data-color='Black']"); k.click("#add"); k.wait_for_timeout(900)
            k.goto(BASE + "/checkout.html"); k.wait_for_load_state("networkidle"); k.wait_for_timeout(500)
            note("checkout" in k.url, "checkout page opens: " + k.url)
            for nm, val in (("customer.name", "Ayesha Khan"), ("customer.phone", "03001234567"), ("address.city", "Karachi"), ("address.line", "House 12 Street 4 DHA Phase 6")):
                loc = k.locator("main [name='%s']" % nm).first
                if loc.input_value() == "": loc.fill(val)
            k.locator("main button:has-text('Continue to Payment')").click(); k.wait_for_timeout(1200)
            note("payment" in k.url, "reaches payment step: " + k.url)
            ptxt = k.locator("main").inner_text()
            note("Cash on Delivery" in ptxt, "payment page offers Cash on Delivery")
            note("Easypaisa" in ptxt and "JazzCash" in ptxt and ("onfigur" in ptxt or "not available" in ptxt.lower() or "pending" in ptxt.lower()), "Easypaisa/JazzCash shown honestly as not configured yet")
            note("demo" not in ptxt.lower(), "no demo payment methods offered")
            disabled = k.locator("main input[type=radio][value=easypaisa]").is_disabled() if k.locator("main input[type=radio][value=easypaisa]").count() else True
            note(disabled, "unconfigured Easypaisa cannot be selected")
            k.locator("main input[type=radio][value=cod]").check(force=True); k.locator("main input[name=terms]").check()
            k.locator("main button:has-text('Place Order'), main button[type=submit]:has-text('Place')").first.click(); k.wait_for_timeout(2000)
            note("confirmation" in k.url, "COD order placed -> confirmation page: " + k.url)
            ctxt = k.locator("main").inner_text()
            note("ORD-" in ctxt and ("Pay on Delivery" in ctxt or "Cash on Delivery" in ctxt), "confirmation shows order id and pay-on-delivery status")
            print("PAYMENT TEXT:", ptxt[:500].replace("\n", " | "))
            u.close()

            # ---------- admin lockout banner with a countdown taken from the server ----------
            l = br.new_context(viewport={"width": 1280, "height": 900}).new_page(); watch(l, "lockout")
            l.goto(BASE + "/admin/login.html")
            for i in range(6):
                l.fill("#admin-login input[name=username]", "owner1"); l.fill("#admin-login input[name=password]", "wrong-pass-%d" % i)
                l.click("#admin-login button[type=submit]"); l.wait_for_timeout(500)
            ltxt = l.locator("body").inner_text()
            m1 = re.search(r"(\d+):(\d{2})", ltxt) or re.search(r"(\d+)\s*s", ltxt)
            note("Try again in" in ltxt and bool(m1), "lockout message with countdown shown: " + (m1.group(0) if m1 else ltxt[-120:]))
            l.wait_for_timeout(3200)
            ltxt2 = l.locator("body").inner_text(); m2 = re.search(r"Try again in (\d+):(\d{2})", ltxt2)
            m1b = re.search(r"Try again in (\d+):(\d{2})", ltxt)
            if m1b and m2: note(int(m2.group(1)) * 60 + int(m2.group(2)) < int(m1b.group(1)) * 60 + int(m1b.group(2)), "countdown decreases: %s -> %s" % (m1b.group(0), m2.group(0)))
            note(l.locator("#admin-login button[type=submit]").is_disabled(), "sign-in button is disabled during the lock-out")
        br.close()

except Exception:
    import traceback; traceback.print_exc(); problems.append("EXCEPTION in script")
finally:
    srv.terminate()
    for ok, w in steps: print(("ok   " if ok else "FAIL ") + w)
    print("\nPROBLEMS:", len(problems))
    for x in problems: print(" -", x)
    shutil.copy(LOG, "/tmp/ui12_server.log"); shutil.rmtree(tmp, ignore_errors=True)
    sys.exit(1 if problems else 0)
