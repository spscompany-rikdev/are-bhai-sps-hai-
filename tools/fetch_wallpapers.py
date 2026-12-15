#!/usr/bin/env python3
"""Downloads a set of public-domain / CC0 photos from Wikimedia Commons for the new-tab background picker.

Run by the build workflow (the build machines have internet) or by hand:  python tools/fetch_wallpapers.py
Writes   ui/assets/wallpapers/photos/<category>/<n>.jpg   and   ui/assets/wallpapers/photos.js   and   docs/WALLPAPER_CREDITS.md.
Only files whose licence is Public domain or CC0 are used, so nothing needs attribution; the credits are listed anyway.
Every failure is skipped: with no internet the browser simply keeps its built-in picture set.
"""
import json, os, re, sys, time, urllib.parse, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "ui", "assets", "wallpapers")
API = "https://commons.wikimedia.org/w/api.php"
UA = "SPSBrowserWallpaperFetcher/1.0 (https://github.com/spscompany-rikdev/are-bhai-sps-hai-)"
PER_CAT = 8
OK_LICENCE = re.compile(r"^(cc0|public domain|pd\b|pd-|cc[- ]?zero)", re.I)
BAD_TITLE = re.compile(r"(map|diagram|logo|chart|stamp|poster|painting|drawing|engraving|illustration|screenshot|scan|book|page|portrait|\bpeople\b|man\b|woman\b|soldier|military|aircraft|ship\b)", re.I)
CATS = [
    ("planets", "Planets & space", ["Jupiter NASA", "Saturn Cassini NASA", "Mars surface NASA", "Earth from space NASA", "Hubble nebula NASA", "Milky Way galaxy NASA"]),
    ("birds", "Birds", ["bird in flight USFWS", "bird perched USFWS", "owl wildlife USFWS", "eagle USFWS", "kingfisher bird", "flamingo birds"]),
    ("mountains", "Mountains", ["mountain peaks National Park Service", "snow mountains sunrise", "alpine lake mountains", "mountain range landscape"]),
    ("ocean", "Ocean & beach", ["ocean sunset NOAA", "tropical beach", "ocean waves NOAA", "coral reef NOAA"]),
    ("forest", "Forest & nature", ["forest fog National Park Service", "redwood forest", "waterfall landscape", "autumn forest"]),
    ("aurora", "Aurora & night sky", ["aurora borealis", "night sky stars landscape", "milky way over mountains", "aurora NASA"]),
    ("desert", "Desert & canyon", ["desert dunes landscape", "canyon National Park Service", "monument valley", "arches national park"]),
    ("flowers", "Flowers", ["flower field macro", "tulip field", "cherry blossom", "wildflowers meadow"]),
]

def get(url, tries=3):
    for i in range(tries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": UA})
            with urllib.request.urlopen(req, timeout=60) as r:
                return r.read()
        except Exception as e:  # noqa: BLE001
            if i == tries - 1:
                print("  skip:", url[:90], e)
                return None
            time.sleep(2 + i * 3)

def search(q):
    p = {"action": "query", "format": "json", "generator": "search", "gsrsearch": q + " filetype:bitmap", "gsrnamespace": "6", "gsrlimit": "30",
         "prop": "imageinfo", "iiprop": "url|size|extmetadata|mime", "iiurlwidth": "1600"}
    raw = get(API + "?" + urllib.parse.urlencode(p))
    if not raw:
        return []
    try:
        pages = json.loads(raw).get("query", {}).get("pages", {})
    except ValueError:
        return []
    return list(pages.values())

def usable(pg):
    ii = (pg.get("imageinfo") or [None])[0]
    if not ii or ii.get("mime") != "image/jpeg":
        return None
    if ii.get("width", 0) < 1600 or ii.get("height", 0) < 900 or ii["width"] < ii["height"] * 1.25:
        return None
    md = ii.get("extmetadata") or {}
    lic = (md.get("LicenseShortName") or {}).get("value", "")
    if not OK_LICENCE.match(lic.strip()):
        return None
    title = pg.get("title", "")
    if BAD_TITLE.search(title):
        return None
    return {"url": ii.get("thumburl") or ii["url"], "title": re.sub(r"\.jpe?g$", "", title.replace("File:", ""), flags=re.I)[:70],
            "author": re.sub(r"<[^>]+>", "", (md.get("Artist") or {}).get("value", "unknown"))[:80], "lic": lic, "page": ii.get("descriptionurl", "")}

def main():
    cat_out, credits, seen = [], [], set()
    for cid, title, queries in CATS:
        d = os.path.join(OUT, "photos", cid)
        os.makedirs(d, exist_ok=True)
        items = []
        for q in queries:
            if len(items) >= PER_CAT:
                break
            for pg in search(q):
                if len(items) >= PER_CAT:
                    break
                u = usable(pg)
                if not u or u["url"] in seen:
                    continue
                data = get(u["url"])
                if not data or len(data) < 40000 or data[:2] != b"\xff\xd8" or len(data) > 2_500_000:
                    continue
                seen.add(u["url"])
                n = len(items) + 1
                with open(os.path.join(d, f"{n}.jpg"), "wb") as f:
                    f.write(data)
                short = re.sub(r"[_]+", " ", u["title"]).strip()
                items.append([f"{n}.jpg", short[:34]])
                credits.append(f"- {title} {n}: {short} - {u['author']} - {u['lic']} - {u['page']}")
        if items:
            cat_out.append({"id": "photos/" + cid, "title": title, "photo": True, "items": items})
        print(cid, len(items), "photos")
    if not cat_out:
        print("no photos downloaded: the built-in pictures stay")
        return 0
    with open(os.path.join(OUT, "photos.js"), "w", encoding="utf-8") as f:
        f.write("window.SPS_PHOTOS=" + json.dumps(cat_out, ensure_ascii=False) + ";")
    with open(os.path.join(ROOT, "docs", "WALLPAPER_CREDITS.md"), "w", encoding="utf-8") as f:
        f.write("# New-tab photo credits\n\nPublic domain or CC0 pictures from Wikimedia Commons (downloaded by tools/fetch_wallpapers.py).\n\n" + "\n".join(credits) + "\n")
    return 0

if __name__ == "__main__":
    sys.exit(main())
