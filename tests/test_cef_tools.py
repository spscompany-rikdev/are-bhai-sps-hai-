import json, os, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
sys.path.insert(0, os.path.join(root, "tools"))
import cef_index
V = lambda v, ch, kinds=("minimal",): {"cef_version": v, "channel": ch, "chromium_version": v.split("chromium-")[1], "files": [{"type": k, "name": "cef_binary_%s_windows64_%s.tar.bz2" % (v, k), "sha1": "ab", "size": 1} for k in kinds]}
IDX = {"windows64": {"versions": [
    V("139.0.17+g6c0f2c5+chromium-139.0.7258.31", "stable"),
    V("140.1.2+gaaaaaaa+chromium-140.0.7339.5", "stable"),
    V("141.0.1+gbbbbbbb+chromium-141.0.7390.9", "beta"),
    V("140.1.10+gccccccc+chromium-140.0.7339.20", "stable"),
    V("138.0.1+gddddddd+chromium-138.0.1.1", "stable", ("standard",)),
]}}
lat = cef_index.latest(IDX)
assert lat["cef_version"].startswith("140.1.10"), lat           # newest stable wins, beta ignored
assert "%2B" in lat["url"] and lat["url"].startswith("https://")
assert cef_index.latest(IDX, channel="beta")["cef_version"].startswith("141")
assert cef_index.find(IDX, "139.0.17+g6c0f2c5+chromium-139.0.7258.31")["file"].endswith("minimal.tar.bz2")
assert cef_index.find(IDX, "nope") is None
with tempfile.TemporaryDirectory() as d:
    f = os.path.join(d, "i.json"); json.dump(IDX, open(f, "w"))
    out = subprocess.run([sys.executable, os.path.join(root, "tools", "cef_latest.py"), "--index-file", f, "--current", "139.0.17+g6c0f2c5+chromium-139.0.7258.31"], capture_output=True, text=True, check=True).stdout
    j = json.loads(out); assert j["newer"] is True and j["latest"].startswith("140.1.10"), j
# ---- threat_watch: CISA KEV filter (Chromium / V8 / CEF only, recent only, non-Chromium Google products ignored)
import datetime, importlib
import threat_watch
_today = datetime.date(2026, 11, 17)
_kev = {"vulnerabilities": [
    {"cveID": "CVE-1", "vendorProject": "Google", "product": "Chromium V8", "vulnerabilityName": "V8 type confusion", "shortDescription": "x", "dateAdded": "2026-11-10"},
    {"cveID": "CVE-2", "vendorProject": "Google", "product": "Android", "vulnerabilityName": "Android kernel", "shortDescription": "x", "dateAdded": "2026-11-12"},
    {"cveID": "CVE-3", "vendorProject": "Google", "product": "Chromium", "vulnerabilityName": "old", "shortDescription": "x", "dateAdded": "2026-01-01"},
    {"cveID": "CVE-4", "vendorProject": "Acme", "product": "Printer", "vulnerabilityName": "Printer RCE", "shortDescription": "x", "dateAdded": "2026-11-15"},
    {"cveID": "CVE-5", "vendorProject": "OpenSSL", "product": "OpenSSL", "vulnerabilityName": "OpenSSL bug", "shortDescription": "x", "dateAdded": "2026-11-16"},
    {"cveID": "CVE-6", "vendorProject": "Vendor", "product": "libcef", "vulnerabilityName": "x", "shortDescription": "x", "dateAdded": "bad-date"},
]}
_m = threat_watch.matching(_kev, 14, _today)
assert [e["cve"] for e in _m] == ["CVE-5", "CVE-1"], _m          # newest first; Android, old, printer and bad-date rows dropped
assert not threat_watch.WORDS.search("PyQt6 and Python pillow flaw"), "Python/Qt words must no longer match"
print("OK threat_watch")
print("OK")
