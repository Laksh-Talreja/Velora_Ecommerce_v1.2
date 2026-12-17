#!/usr/bin/env python3
"""Builds data/*.csv and config/*.ini (demo seed) from the frontend mock JSON files.
Usage: python3 tools/make_seed.py <mock-data-dir> <project-root>
Customer demo password: velora123 (stored as a real PBKDF2 hash)."""
import csv, hashlib, json, os, random, sys
from datetime import datetime, timedelta, timezone

src, root = sys.argv[1], sys.argv[2]
data, conf = os.path.join(root, "data"), os.path.join(root, "config")
os.makedirs(data, exist_ok=True); os.makedirs(conf, exist_ok=True)
rnd = random.Random(2026)
NOW = datetime.now(timezone.utc).replace(microsecond=0)
def iso(dt): return dt.strftime("%Y-%m-%dT%H:%M:%SZ")
def ago(days): return iso(NOW - timedelta(days=days))
def load(n): return json.load(open(os.path.join(src, n + ".json"), encoding="utf-8"))
def write(name, header, rows):
    with open(os.path.join(data, name), "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f, lineterminator="\n"); w.writerow(header); w.writerows(rows)
def flag(b): return "1" if b else "0"
def hash_pw(pw, iters=100000):
    salt = os.urandom(16); out = hashlib.pbkdf2_hmac("sha256", pw.encode(), salt, iters, 32)
    return "pbkdf2-sha256$%d$%s$%s" % (iters, salt.hex(), out.hex())
def jtxt(v): return json.dumps(v, ensure_ascii=False, separators=(",", ":"))

products, cats, customers = load("products"), load("categories"), load("customers")
orders, reviews, messages, discounts = load("orders"), load("reviews"), load("messages"), load("discounts")
content, settings, analytics = load("content"), load("settings"), load("analytics")

# stock log first, because variant stock must match its last entry
LOG_STOCK = {"p017-50ml": 3}
write("categories.csv", ["id","name","image","active","order"], [[c["id"],c["name"],c["image"],flag(c["active"]),c["order"]] for c in cats])
prows, vrows = [], []
featured = set(content["featuredProductIds"])
for p in products:
    prows.append([p["id"],p["sku"],p["name"],p["category"],p["shortDescription"],p["description"],p["price"],p["salePrice"] or 0,
                  jtxt(p["images"]),jtxt(p["specs"]),p["variantType"],p["status"],flag(p["isNew"]),flag(p["id"] in featured),
                  jtxt(p["relatedIds"]),ago(p["createdDaysAgo"])])
    for v in p["variants"]:
        stock = LOG_STOCK.get(v["id"], v["stock"]); vrows.append([p["id"],v["id"].replace(" ", "_"),v["label"],v["sku"],stock])
write("products.csv", ["id","sku","name","category","shortDescription","description","price","salePrice","images","specs","variantType","status","isNew","isFeatured","relatedIds","createdAt"], prows)
write("variants.csv", ["productId","id","label","sku","stock"], vrows)
write("customers.csv", ["id","name","email","phone","passwordHash","createdAt","passwordChangedAt","emailVerified"],
      [[c["id"],c["name"],c["email"],c["phone"],hash_pw(c["password"]),ago(60-i*10),ago(60-i*10),"1"] for i,c in enumerate(customers)])
write("admins.csv", ["id","username","displayName","email","role","passwordHash","createdAt","passwordChangedAt","emailVerified"], [])

orows, irows, hrows = [], [], []
for o in orders:
    status = o["status"]; ded = status in ("confirmed","processing","shipped","delivered")
    c, a = o["customer"], o["address"]
    orows.append([o["id"],ago(o["daysAgo"]+0.05),status,c["id"],c["name"],c["phone"],c["email"],a["line"],a["city"],a["postalCode"],a["note"],
                  o["subtotal"],o["discountAmount"],o["shipping"],o["total"],o["discountCode"] or "",o["paymentMethod"],o["paymentProvider"] or "",
                  o["paymentStatus"],o["cancelReason"] or "",flag(ded)])
    for i in o["items"]:
        irows.append([o["id"],i["productId"],i["variantId"].replace(" ","_"),i["name"],i["variantLabel"],i["image"],i["unitPrice"],i["quantity"]])
    hs = o["historyStatuses"]
    for k, st in enumerate(hs):
        hrows.append([o["id"],st,ago(o["daysAgo"]*(1-k/len(hs))+0.04-k*0.005),"Order placed" if st=="new" else (o["cancelReason"] or "") if st=="cancelled" else ""])
write("orders.csv", ["id","createdAt","status","customerId","customerName","phone","email","addressLine","city","postalCode","note","subtotal","discountAmount","shipping","total","discountCode","paymentMethod","paymentProvider","paymentStatus","cancelReason","stockDeducted"], orows)
write("order_items.csv", ["orderId","productId","variantId","name","variantLabel","image","unitPrice","quantity"], irows)
write("order_history.csv", ["orderId","status","at","note"], hrows)

write("reviews.csv", ["id","productId","customerId","name","rating","comment","verified","visible","createdAt"],
      [[r["id"],r["productId"],r.get("customerId") or "",r["name"],r["rating"],r["comment"],flag(r["verified"]),flag(r["visible"]),ago(r["daysAgo"])] for r in reviews])
write("messages.csv", ["id","name","email","subject","message","createdAt","read"],
      [[m["id"],m["name"],m["email"],m["subject"],m["message"],ago(m["daysAgo"]+0.02),flag(m["read"])] for m in messages])
def day(n): return (NOW - timedelta(days=n)).strftime("%Y-%m-%d")
write("discounts.csv", ["id","name","code","type","value","minOrder","usageLimit","usedCount","appliesAll","categories","startDate","endDate","active"],
      [[d["id"],d["name"],d["code"],d["type"],d["value"],d["minOrder"],d["usageLimit"] or 0,d["usedCount"],flag(d["appliesTo"]["all"]),"|".join(d["appliesTo"]["categories"]),day(d["startDaysAgo"]),day(-d["endInDays"]),flag(d["active"])] for d in discounts])
write("inventory_log.csv", ["id","at","productId","variantId","change","newStock","reason","note","by"], [["h001",ago(3),"p017","p017-50ml",-2,3,"Damaged","","Store Owner"]])
write("wishlist.csv", ["customerId","productId"], [["c001","p010"],["c001","p014"],["c002","p007"]])
write("newsletter.csv", ["email","at"], [])
write("audit_log.csv", ["id","at","actor","type","target","summary","ip","result"], [])
# two customer carts that have been idle (abandoned-cart demo)
vid = {p["id"]: p["variants"][0]["id"].replace(" ","_") for p in products if p["status"]=="active"}
write("carts.csv", ["ownerId","productId","variantId","quantity","addedAt","discountCode","lastActivity"],
      [["c002","p002",vid["p002"],1,ago(0.07),"",ago(0.07)],["c003","p010",vid["p010"],1,ago(0.12),"",ago(0.12)]])

# events: views and cart adds per product, spread over 30 days by the daily activity curve
weights = [row["views"] for row in analytics["series"]]; offs = [row["daysAgo"] for row in analytics["series"]]
events = []
for pid, st in analytics["products"].items():
    cat = next((p["category"] for p in products if p["id"]==pid), "")
    for kind, n in (("view", st["views"]), ("cart_add", st["cartAdds"])):
        for _ in range(n):
            d = rnd.choices(offs, weights)[0]; t = NOW - timedelta(days=d, seconds=rnd.randint(0, 80000))
            events.append([iso(t),"s_%016x" % rnd.getrandbits(64),kind,pid,cat,""])
events.sort(key=lambda e: e[0])
write("events.csv", ["at","ownerKey","type","productId","category","extra"], events)

# pages
def pages():
    out = []
    for slug, title, key in (("about","About Us","about"),("faq","Frequently Asked Questions","faq"),("shipping-returns","Shipping & Returns","shippingReturns")):
        out.append([slug, title, jtxt(content[key])])
    return out
write("pages.csv", ["slug","title","sections"], pages())

# content.ini
lines = ["# Editable from the admin panel (Content). Flat group.key=value.\n"]
for g in ("announcement","hero","promo","contact"):
    for k, v in content[g].items(): lines.append("%s.%s=%s\n" % (g, k, str(v).lower() if isinstance(v, bool) else str(v).replace("\n","\\n")))
st = settings["store"]
for k in ("address","phone","email","hours"): lines.append("contact.%s=%s\n" % (k, st[k])) if "contact.%s=" % k not in "".join(lines) else None
open(os.path.join(conf, "content.ini"), "w", encoding="utf-8").write("".join(lines))

if not os.path.exists(os.path.join(conf, "settings.ini")):
    open(os.path.join(conf, "settings.ini"), "w", encoding="utf-8").write("""# Velora settings. Lines starting with # are comments.
# app_mode: development | presentation | production
app_mode=development
port=8080
bind_address=127.0.0.1
# Block /admin when the site is reached through a public tunnel (Cloudflare etc.)
public_demo_mode=false
# Leave empty to disable CORS. Never use *.
allowed_origin=
# DEVELOPMENT ONLY: return the OTP code in the API answer so you can test without e-mail
demo_otp_in_response=true
# Ask for an e-mailed code when the admin changes username/password
admin_account_otp=false
# console (prints e-mails in this window) | smtp | brevo_api
mail_mode=console
backup_every_hours=24
backup_keep=10
pbkdf2_iterations=100000
timezone_offset_minutes=300
max_connections=64
store_name=%s
store_logo=%s
shipping_fee=%d
free_shipping_threshold=%d
low_stock_threshold=%d
estimated_delivery=%s
pay_cod=true
pay_card_demo=true
pay_wallet_demo=true
weight_view=%d
weight_cart_add=%d
weight_purchase=%d
high_views_min=%d
low_conversion_pct=%d
abandoned_minutes=%d
""" % (st["name"], st["logoPath"], settings["shipping"]["shippingFee"], settings["shipping"]["freeShippingThreshold"], settings["inventory"]["lowStockThreshold"],
       settings["shipping"]["estimatedDelivery"], settings["analytics"]["weights"]["view"], settings["analytics"]["weights"]["cartAdd"], settings["analytics"]["weights"]["purchase"],
       settings["analytics"]["highViewsMin"], settings["analytics"]["lowConversionPct"], settings["analytics"]["abandonedMinutes"]))
print("seed written:", len(prows), "products,", len(orows), "orders,", len(events), "events")
