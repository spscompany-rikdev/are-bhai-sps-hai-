"""Threat watch: asks CISA's public list of vulnerabilities that are being exploited in the wild (KEV, free) whether any entry is about
Chromium / V8 / CEF and the other libraries inside SPS Browser, and prints the NEW ones as JSON lines. Used by .github/workflows/threat-watch.yml.

    python tools/threat_watch.py              print matching entries (newest first)
    python tools/threat_watch.py --days 14    only entries added in the last 14 days (default 30)
"""
import argparse, datetime, json, re, sys, urllib.request

KEV_URL = "https://www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json"
WORDS = re.compile(r"chromium|\bv8\b|\bangle\b|skia|webrtc|\bcef\b|libcef|chromium embedded|libwebp|libvpx|openssl|wireguard|wireproxy|llama\.cpp|\bggml\b", re.I)


def matching(kev, days=30, today=None):
    today = today or datetime.date.today()
    out = []
    for v in kev.get("vulnerabilities", []):
        text = " ".join(str(v.get(k, "")) for k in ("vendorProject", "product", "vulnerabilityName", "shortDescription"))
        try:
            added = datetime.date.fromisoformat(v.get("dateAdded", ""))
        except ValueError:
            continue
        if (today - added).days > days or not WORDS.search(text):
            continue
        # Google products other than Chromium-based ones (Android, Pixel ...) are not our engine
        if str(v.get("vendorProject", "")).lower() == "google" and not re.search(r"chromium|\bv8\b|angle|skia|webrtc|libwebp|libvpx", text, re.I):
            continue
        out.append({"cve": v.get("cveID"), "name": v.get("vulnerabilityName"), "product": "%s %s" % (v.get("vendorProject"), v.get("product")),
                    "added": v.get("dateAdded"), "text": v.get("shortDescription")})
    return sorted(out, key=lambda x: x["added"], reverse=True)


def fetch():
    req = urllib.request.Request(KEV_URL, headers={"User-Agent": "SPS-threat-watch/1"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return json.load(r)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("--days", type=int, default=30); a = ap.parse_args()
    try:
        for e in matching(fetch(), a.days):
            print(json.dumps(e, ensure_ascii=False))
    except Exception as ex:
        print("threat watch skipped: %s" % ex, file=sys.stderr)
