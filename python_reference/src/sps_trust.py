"""
SPS Trust Center (v41) - protections that matter for banking and payments, all local (no network request).

  analyze_host(host)   look-alike / impersonation checks against ~100 well-known bank, payment and big-brand domains
  is_financial(host)   does this look like a bank / payment site?
  audit(settings)      which protective settings are weakened, with a 0-100 score
  HARDEN               the recommended "banking-safe" settings (one click in Trust Center)
"""
import re

_TWO = {"co.uk", "org.uk", "ac.uk", "gov.uk", "co.in", "net.in", "org.in", "gov.in", "ac.in", "com.au", "net.au", "org.au", "co.jp",
        "com.br", "co.za", "com.sg", "com.my", "com.pk", "com.bd", "co.nz", "com.mx", "com.tr", "com.cn", "co.kr", "com.hk", "com.ph", "com.ng", "co.ke"}

def registrable(host):
    h = (host or "").lower().strip(".")
    p = h.split(".")
    if len(p) < 2: return h
    if ".".join(p[-2:]) in _TWO and len(p) >= 3: return ".".join(p[-3:])
    return ".".join(p[-2:])

# Official domains (registrable part). Used both to recognise banking sites and to catch fakes of them.
BRANDS = """
sbi.co.in onlinesbi.sbi onlinesbi.com hdfcbank.com icicibank.com axisbank.com kotak.com kotakbank.com pnbindia.in bankofbaroda.in bankofbaroda.com
canarabank.com unionbankofindia.co.in idfcfirstbank.com yesbank.in indusind.com indusindbank.com federalbank.co.in bandhanbank.com rblbank.com
sc.com standardchartered.com citibank.co.in citi.com hsbc.co.in hsbc.com paytm.com phonepe.com npci.org.in bhimupi.org.in razorpay.com
gpay.app pay.google.com amazonpay.in mobikwik.com freecharge.in cred.club zerodha.com groww.in upstox.com
paypal.com stripe.com wise.com venmo.com cash.app zellepay.com payoneer.com skrill.com revolut.com monzo.com
chase.com bankofamerica.com wellsfargo.com citibank.com capitalone.com usbank.com pnc.com td.com tdbank.com ally.com discover.com americanexpress.com amex.com
barclays.co.uk lloydsbank.com natwest.com santander.co.uk santander.com halifax.co.uk nationwide.co.uk hsbc.co.uk starlingbank.com
rbc.com royalbank.com scotiabank.com bmo.com cibc.com commbank.com.au anz.com.au westpac.com.au nab.com.au
deutsche-bank.de commerzbank.de ing.com ing.nl ing.de bnpparibas.com bnpparibas.fr societegenerale.fr creditagricole.fr bbva.com bbva.es
dbs.com ocbc.com uob.com.sg maybank.com maybank2u.com.my cimb.com
visa.com mastercard.com westernunion.com moneygram.com
binance.com coinbase.com kraken.com
google.com microsoft.com apple.com amazon.com amazon.in facebook.com instagram.com whatsapp.com netflix.com
""".split()
_ALSO_OFFICIAL = """paypal.me phonepe.in amazon-adsystem.com paypal-community.com googleapis.com gstatic.com google.co.in google.co.uk google.com.au google.de
amazon.co.uk amazon.de amazon.co.jp amazon.com.au amazon.ca microsoftonline.com live.com office.com outlook.com icloud.com paytmbank.com fb.com fb.me
netflix.net hdfc.com hdfclife.com sbicard.com sbilife.co.in sbimf.com icicipruli.com icicilombard.com icicisecurities.com kotaksecurities.com""".split()
_BRAND_SET = set(BRANDS) | set(_ALSO_OFFICIAL)
def _label(dom): return dom.split(".")[0]
_BRAND_LABELS = {}
for _d in BRANDS:
    _l = _label(_d)
    if len(_l) >= 3: _BRAND_LABELS.setdefault(_l, _d)
_SUSPECT_WORDS = {"login", "secure", "verify", "account", "update", "support", "wallet", "netbanking", "customer", "care", "help", "service", "services",
                  "alert", "security", "signin", "kyc", "refund", "reward", "offer", "billing", "portal", "official", "verification", "confirm", "unlock", "claim"}
_HOMO = str.maketrans({"0": "o", "1": "l", "3": "e", "5": "s", "4": "a", "7": "t", "$": "s", "@": "a"})
FIN_WORDS = ("netbanking", "internetbanking", "onlinebanking", "ebanking", "mobilebanking", "bankofficial", "creditcard", "debitcard", "upi")

def _norm(s):
    s = s.lower().translate(_HOMO).replace("rn", "m").replace("vv", "w").replace("ii", "u")
    return re.sub(r"[^a-z]", "", s)

def _lev(a, b, cap=3):
    """Edit distance where swapping two neighbouring letters counts as ONE edit (hdfcbnak -> hdfcbank)."""
    if abs(len(a) - len(b)) > cap: return cap + 1
    d = [[0] * (len(b) + 1) for _ in range(len(a) + 1)]
    for i in range(len(a) + 1): d[i][0] = i
    for j in range(len(b) + 1): d[0][j] = j
    for i in range(1, len(a) + 1):
        for j in range(1, len(b) + 1):
            c = 0 if a[i - 1] == b[j - 1] else 1
            d[i][j] = min(d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + c)
            if i > 1 and j > 1 and a[i - 1] == b[j - 2] and a[i - 2] == b[j - 1]:
                d[i][j] = min(d[i][j], d[i - 2][j - 2] + 1)
    return d[-1][-1]

def is_financial(host):
    h = (host or "").lower().strip(".")
    if registrable(h) in _BRAND_SET and _label(registrable(h)) not in ("google", "microsoft", "apple", "amazon", "facebook", "instagram", "whatsapp", "netflix"):
        return True
    flat = h.replace("-", "").replace(".", "")
    return any(w in flat for w in FIN_WORDS) or re.search(r"(^|[.-])(bank|banking|netbanking)([.-]|$)", h) is not None

def analyze_host(host, url=""):
    """Returns a list of (severity, text). severity: 'high' | 'medium' | 'low'. Empty list = nothing suspicious found."""
    h = (host or "").lower().strip(".")
    out = []
    if not h: return out
    if re.fullmatch(r"\d{1,3}(\.\d{1,3}){3}", h):
        out.append(("medium", "The address is a bare IP number, not a name. Real banks use their own domain name."))
        return out
    if "@" in (url or "").split("//", 1)[-1].split("/", 1)[0]:
        out.append(("high", "The link contains '@' before the real host - a classic trick to hide where it really goes."))
    reg = registrable(h)
    if reg in _BRAND_SET:
        return out                                           # an official domain: nothing else to check
    if "xn--" in h:
        try: shown = h.encode("ascii").decode("idna")
        except Exception: shown = h
        out.append(("high" if _brand_near(registrable(shown), shown) else "medium", "The name uses special (punycode/international) letters that can look like normal ones: %s" % shown))
    if any(ord(c) > 127 for c in h):
        out.append(("high", "The name contains non-ASCII look-alike letters."))
    hit, kind = _brand_near(reg, h, True)
    if hit and kind == "same":
        out.append(("medium", "'%s' has the same name as %s but a different ending. If you did not expect that, do not log in." % (reg, hit)))
    elif hit:
        out.append(("high", "'%s' is NOT %s. It looks like it imitates it." % (reg, hit)))
    for b in BRANDS:                                         # brand.com.evil.xyz  /  paypal.com-secure.xyz
        if len(b) >= 8 and (("." + b + ".") in ("." + h + ".") or h.startswith(b.replace(".", "-")) or (b + "-") in h or (b + ".") in h.replace("." + reg, "")):
            if reg != b:
                out.append(("high", "The real site of this page is '%s', but the name mentions '%s' to fool you." % (reg, b)))
                break
    if h.count(".") >= 5 or h.count("-") >= 4:
        out.append(("low", "Unusually long or hyphen-heavy address."))
    seen = set(); res = []
    for s, t in out:
        if t not in seen: seen.add(t); res.append((s, t))
    return res

def _brand_near(reg, host, want_kind=False):
    """Returns the official domain that `reg` imitates ('' if none). With want_kind: (domain, kind) kind = same | near | token."""
    lab = _norm(_label(reg))
    L = _label(reg).lower()
    toks = [t for t in re.split(r"[-_.]", L) if t]
    joined = set()
    for i in range(len(toks)):
        for j in range(i + 1, min(len(toks), i + 3) + 1):
            joined.add("".join(toks[i:j]))
    for bl, dom in _BRAND_LABELS.items():
        if reg == dom: continue
        n = _norm(bl)
        found = ("", "")
        if len(bl) >= 4:
            d = _lev(lab, n)
            if lab == n and L == bl:
                found = (dom, "same")                         # same name, other ending: google.co.in, hdfcbank.net
            elif lab == n or (len(n) >= 6 and d <= 1) or (len(n) >= 10 and d <= 2):
                found = (dom, "near")                         # paypa1.com, hdfcbnak.com
        if not found[0]:
            others = [t for t in toks if t != bl]
            has_word = any(t in _SUSPECT_WORDS for t in toks)
            if bl in joined and (len(bl) >= 5 or has_word) and L != bl and (len(toks) > 1):
                found = (dom, "token")                        # hdfcbank-login.com, sbi-secure.co.in, hdfc-bank-login.com
            elif len(bl) >= 3 and (L.startswith(bl) or L.endswith(bl)) and L != bl:
                rest = (L[len(bl):] if L.startswith(bl) else L[:-len(bl)]).strip("-_")
                if rest in _SUSPECT_WORDS: found = (dom, "token")
            if not found[0]:
                for j in joined:                              # hdfc + bank -> hdfcbank
                    if j == bl and len(bl) >= 5 and len(toks) > 1 and L != bl:
                        found = (dom, "token"); break
        if found[0]:
            return found if want_kind else found[0]
    return ("", "") if want_kind else ""

# ───────────── settings audit / banking hardening ─────────────
# key: (recommended value, plain-English reason)
HARDEN = {
    "https_only": (True, "Only encrypted (https) connections"),
    "insecure_content": (False, "No unencrypted parts inside secure pages"),
    "safe_browsing": (True, "Phishing / malware block lists on"),
    "threat_warnings": (True, "Warning page for dangerous sites"),
    "block_credential_harvesting": (True, "Block look-alike login pages"),
    "tracking_protection": (True, "Tracker blocking on"),
    "total_cookie_protection": (True, "Cookies kept separate per site"),
    "block_third_cookies": (True, "No third-party cookies"),
    "block_fingerprinting": (True, "Fingerprinting protection on"),
    "block_popups": (True, "Pop-up blocker on"),
    "js_popups": (False, "No script pop-ups"),
    "xss_auditing": (True, "Cross-site scripting protection"),
    "local_remote_access": (False, "Local files cannot reach the internet"),
    "scan_downloads_before_saving": (True, "Scan risky downloads before saving"),
    "warn_executable_downloads": (True, "Ask before keeping programs (.exe/.msi/scripts)"),
    "block_double_extension_downloads": (True, "Block names like invoice.pdf.exe"),
    "check_for_updates": (True, "Automatic security updates"),
    "do_not_track": (True, "Do-not-track signal"),
}
_DEFAULTS_WHEN_MISSING = {"block_credential_harvesting": True, "threat_warnings": True, "check_for_updates": True}

def audit(settings):
    """Returns (score 0-100, [(key, reason, current, recommended)]) for settings that differ from the banking-safe values."""
    bad = []
    for k, (rec, why) in HARDEN.items():
        cur = settings.get(k, _DEFAULTS_WHEN_MISSING.get(k))
        if cur is None: cur = (not rec) if False else None
        if bool(cur) != bool(rec):
            bad.append((k, why, cur, rec))
    score = int(round(100 * (len(HARDEN) - len(bad)) / len(HARDEN)))
    return score, bad

def hardened_values():
    return {k: rec for k, (rec, _w) in HARDEN.items()}

def page_check(url, host=None):
    """Plain-language result for the address bar / Trust Center: dict(level, lines)."""
    from urllib.parse import urlparse
    u = urlparse(url or "")
    host = host or (u.hostname or "")
    lines = []; level = "ok"
    fin = is_financial(host)
    if u.scheme not in ("https",):
        if u.scheme in ("http",):
            level = "high" if fin else "medium"
            lines.append("This page is NOT encrypted (http). Never type passwords or card numbers here.")
        else:
            return {"level": "none", "lines": [], "financial": False, "host": host}
    for sev, t in analyze_host(host, url):
        lines.append(t)
        level = "high" if sev == "high" else ("medium" if level not in ("high",) and sev == "medium" else level)
    if level == "ok" and not lines:
        lines.append("Encrypted connection and the name shows no sign of imitation." + (" This looks like a banking/payment site; the address is: %s" % registrable(host) if fin else ""))
    return {"level": level, "lines": lines, "financial": fin, "host": host}


# ───────────── window part ─────────────
def _engine_text():
    try:
        from PyQt6.QtWebEngineCore import qWebEngineVersion, qWebEngineChromiumVersion, qWebEngineChromiumSecurityPatchVersion
        return "Qt WebEngine %s - Chromium %s (security fixes up to Chromium %s)" % (qWebEngineVersion(), qWebEngineChromiumVersion(), qWebEngineChromiumSecurityPatchVersion())
    except Exception:
        return "unknown"

def _last_update_line(mw):
    try:
        import os, SPS_BROWSER as m
        with open(os.path.join(m.BASE_DATA_DIR, "update_log.txt"), encoding="utf-8") as f:
            lines = [l.strip() for l in f if l.strip()]
        return lines[-1] if lines else "no update check yet"
    except Exception:
        return "no update check yet"

def apply_hardening(mw):
    import copy
    old = copy.deepcopy(mw.settings_data)
    mw.settings_data.update(hardened_values())
    try:
        import SPS_BROWSER as m
        m.save_settings_to_disk(mw.profile_name, mw.settings_data)
    except Exception:
        pass
    try: mw._apply_tab_runtime_settings(mw.tabs.currentWidget())
    except Exception: pass
    try: mw._v32_after_settings_change(old)
    except Exception: pass

def show_trust_center(mw):
    from PyQt6.QtWidgets import QDialog, QVBoxLayout, QHBoxLayout, QLabel, QPushButton, QTextBrowser
    import html
    d = QDialog(mw); d.setWindowTitle("Trust Center - banking and payments"); d.resize(640, 640)
    lay = QVBoxLayout(d)
    cur = mw.tabs.currentWidget()
    url = cur.url().toString() if cur is not None and hasattr(cur, "url") else ""
    score, bad = audit(mw.settings_data)
    pc = page_check(url) if url.startswith(("http://", "https://")) else None
    h = ["<h2>Trust Center</h2><p>Everything here is checked on your computer. Nothing is sent anywhere.</p>"]
    h.append("<h3>This page</h3>")
    if pc and pc["level"] != "none":
        col = {"ok": "#188038", "medium": "#b06000", "high": "#d93025"}.get(pc["level"], "#444")
        h.append("<p style='color:%s'><b>%s</b></p>" % (col, {"ok": "No problem found", "medium": "Be careful", "high": "Danger - do not log in"}.get(pc["level"], "")))
        h.append("<ul>%s</ul>" % "".join("<li>%s</li>" % html.escape(x) for x in pc["lines"]))
        h.append("<p>Real site (registered name): <b>%s</b>%s</p>" % (html.escape(registrable(pc["host"])), " - banking/payment type" if pc["financial"] else ""))
    else:
        h.append("<p>Open a website to check it.</p>")
    h.append("<h3>Your protection: %d / 100</h3>" % score)
    if bad:
        h.append("<p>These protections are weaker than the banking-safe setting:</p><ul>%s</ul>" % "".join("<li>%s</li>" % html.escape(w) for _k, w, _c, _r in bad))
    else:
        h.append("<p>All banking-safe protections are on.</p>")
    h.append("<h3>Engine and updates</h3><ul><li>%s</li><li>Automatic update check: <b>%s</b></li><li>Last update note: %s</li></ul>" % (
        html.escape(_engine_text()), "on" if mw.settings_data.get("check_for_updates", True) else "OFF", html.escape(_last_update_line(mw))))
    h.append("""<h3>Banking checklist (what really keeps your money safe)</h3><ul>
<li>Type your bank's address yourself or use a bookmark you made on the real site. Do not click links in SMS, e-mail or chat.</li>
<li>Check the registered name above matches your bank. The padlock alone does NOT prove a site is real.</li>
<li>Turn on two-step login at your bank. Never tell anyone an OTP, PIN or CVV - banks never ask for them.</li>
<li>Use a private tab for banking on a shared computer, and sign out.</li>
<li>Keep SPS Browser and Windows updated. If this computer has malware (keylogger), no browser can protect you.</li>
<li>Honest limit: SPS's engine (Qt WebEngine) receives Chromium security fixes later than Chrome does. For large transfers or if you are a likely target, use your bank's official app or a vendor-supported browser.</li></ul>""")
    tb = QTextBrowser(); tb.setHtml("".join(h)); lay.addWidget(tb, 1)
    row = QHBoxLayout()
    fix = QPushButton("Apply banking-safe settings" if bad else "Settings are already safe"); fix.setEnabled(bool(bad))
    def do_fix():
        apply_hardening(mw); d.accept(); show_trust_center(mw)
    fix.clicked.connect(do_fix); row.addWidget(fix)
    pv = QPushButton("Open a private tab"); pv.clicked.connect(lambda: mw.add_new_tab(incognito=True)); row.addWidget(pv)
    cp = QPushButton("Close"); cp.clicked.connect(d.accept); row.addStretch(1); row.addWidget(cp)
    lay.addLayout(row)
    d.exec()

_LEVEL_TEXT = {"ok": "Checked: no problem found", "medium": "Be careful", "high": "DANGER: do not log in"}

def on_url(mw, url, browser):
    """Called after every address change: updates the status-bar chip and, on bank sites, shows a short note."""
    try:
        if browser is not mw.tabs.currentWidget():
            return
        u = url.toString() if hasattr(url, "toString") else str(url)
        chip = getattr(mw, "_trust_chip", None)
        if not u.startswith(("http://", "https://")):
            if chip is not None: chip.hide()
            return
        pc = page_check(u)
        if chip is None: return
        lvl = pc["level"]
        if lvl == "ok" and not pc["financial"]:
            chip.hide(); return
        txt = ("🏦 " if pc["financial"] else "") + {"ok": "Bank site: checks passed", "medium": "Be careful", "high": "DANGER: possible fake site"}[lvl]
        chip.setText(txt + "  (Trust Center)")
        chip.setStyleSheet("padding:0 8px;border-radius:8px;color:white;background:%s" % {"ok": "#188038", "medium": "#b06000", "high": "#d93025"}[lvl])
        chip.setToolTip("\n".join(pc["lines"]) + "\n\nClick to open the Trust Center")
        chip.show()
        if pc["financial"] and lvl == "ok":
            score, bad = audit(mw.settings_data)
            if bad:
                mw.status.showMessage("Banking site: %d protection(s) are weaker than banking-safe. Menu -> Trust Center -> Apply banking-safe settings." % len(bad), 8000)
    except Exception:
        pass

def install(mw):
    if getattr(mw, "_trust_installed", False): return
    mw._trust_installed = True
    from PyQt6.QtWidgets import QPushButton
    mw.show_trust_center = lambda: show_trust_center(mw)
    try:
        chip = QPushButton(""); chip.setFlat(True); chip.setCursor(__import__("PyQt6.QtCore", fromlist=["Qt"]).Qt.CursorShape.PointingHandCursor)
        chip.clicked.connect(mw.show_trust_center); chip.hide()
        mw.status.addPermanentWidget(chip); mw._trust_chip = chip
    except Exception:
        mw._trust_chip = None
