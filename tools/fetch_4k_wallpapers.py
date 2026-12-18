#!/usr/bin/env python3
"""Build-time 4K wallpaper fetcher for SPS Browser.

Fetches high-resolution, real-life photographs across every wallpaper section
(Earth view, canyons, deserts, birds, planets, mountains, ocean, forests,
cities, aurora, flora, abstract) from keyless public APIs (Wikimedia Commons
and NASA Image Library) and registers them in ui/assets/wallpapers/photos.js.

Usage:
  python3 tools/fetch_4k_wallpapers.py              # 4 new photos per section
  python3 tools/fetch_4k_wallpapers.py --per-cat 6  # 6 new photos per section
  python3 tools/fetch_4k_wallpapers.py --offline-check
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STUDIO_DIR = ROOT / "ui" / "assets" / "wallpapers" / "studio"
BUILD_MANIFEST = STUDIO_DIR / "build_4k.json"
USER_AGENT = "SPS-Browser-Build/1.0 (https://github.com/spscompany-rikdev/are-bhai-sps-hai-)"

CATEGORIES = [
    ("earth", "Earth View", "aerial view mountain geology terrain", "earth observatory satellite terrain"),
    ("canyons", "Canyons", "canyon rock formation landscape", "canyon earth terrain"),
    ("deserts", "Deserts", "desert sand dunes aerial landscape", "desert dunes satellite"),
    ("birds", "Birds", "eagle falcon kingfisher bird flight", ""),
    ("planets", "Planets", "saturn jupiter mars planet space", "planet surface nebula galaxy"),
    ("mountains", "Mountains", "alpine mountain peak sunrise landscape", "mountain range snow"),
    ("ocean", "Ocean & Reefs", "coral reef atoll turquoise ocean aerial", "coral reef ocean earth"),
    ("forest", "Forests", "ancient forest canopy mist landscape", "rainforest canopy earth"),
    ("city", "Cities", "city skyline night architecture", "city lights night earth"),
    ("aurora", "Aurora & Sky", "aurora borealis milky way night sky", "aurora borealis earth"),
    ("flora", "Flora & Macro", "botanical flower macro nature", ""),
    ("abstract", "Abstract", "salt flat geothermal abstract aerial", "abstract earth surface"),
]


def _get_json(url: str, timeout: int = 20) -> dict:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8", errors="replace"))


def _clean_title(title: str) -> str:
    s = re.sub(r"^File:", "", title, flags=re.I)
    s = re.sub(r"\.(jpe?g|png|webp|tif|tiff)$", "", s, flags=re.I)
    s = re.sub(r"[_]+", " ", s).strip()
    return (s[:52].strip() + "…") if len(s) > 55 else s


def fetch_wikimedia(query: str, limit: int) -> list[tuple[str, str]]:
    url = (
        "https://commons.wikimedia.org/w/api.php?action=query&format=json"
        "&generator=search&gsrnamespace=6&gsrsearch="
        + urllib.parse.quote(f"{query} filetype:bitmap")
        + f"&gsrlimit={max(limit * 3, 12)}&prop=imageinfo&iiprop=url|size|mime"
    )
    data = _get_json(url)
    pages = (data.get("query") or {}).get("pages") or {}
    out: list[tuple[str, str]] = []
    for p in pages.values():
        ii = (p.get("imageinfo") or [None])[0]
        if not ii:
            continue
        mime = str(ii.get("mime") or "")
        if mime not in ("image/jpeg", "image/png", "image/webp"):
            continue
        wpx, hpx = int(ii.get("width") or 0), int(ii.get("height") or 0)
        if wpx < 1280 or hpx < 720 or wpx / max(hpx, 1) < 1.1:
            continue
        img_url = str(ii.get("url") or "")
        if not img_url.startswith("https://"):
            continue
        out.append((img_url, _clean_title(str(p.get("title") or query))))
        if len(out) >= limit:
            break
    return out


def fetch_nasa(query: str, limit: int) -> list[tuple[str, str]]:
    if not query:
        return []
    url = (
        "https://images-api.nasa.gov/search?media_type=image&page_size="
        + str(max(limit * 2, 8))
        + "&q="
        + urllib.parse.quote(query)
    )
    data = _get_json(url)
    items = (data.get("collection") or {}).get("items") or []
    out: list[tuple[str, str]] = []
    for it in items:
        meta = (it.get("data") or [{}])[0]
        links = it.get("links") or []
        img = next((l for l in links if l.get("render") == "image" and l.get("href")), None)
        if not img:
            continue
        href = str(img["href"]).replace("http://", "https://")
        full = re.sub(r"~thumb\.", "~orig.", href, flags=re.I)
        out.append((full, _clean_title(str(meta.get("title") or query))))
        if len(out) >= limit:
            break
    return out


def _download(url: str, dest: Path, timeout: int = 30) -> bool:
    try:
        req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            data = resp.read()
        if len(data) < 20_000:
            return False
        dest.write_bytes(data)
        return True
    except Exception:
        return False


def main() -> int:
    ap = argparse.ArgumentParser(description="Fetch build-time 4K wallpapers for SPS Browser.")
    ap.add_argument("--per-cat", type=int, default=4, help="Max photos to fetch per category")
    ap.add_argument("--download", action="store_true", help="Also download JPEGs into ui/assets/wallpapers/studio/")
    ap.add_argument("--offline-check", action="store_true", help="Verify paths and exit without network calls")
    args = ap.parse_args()

    if args.offline_check:
        ok = STUDIO_DIR.exists() and (ROOT / "ui" / "assets" / "wallpapers" / "photos.js").exists()
        print(f"fetch_4k_wallpapers offline-check: {'OK' if ok else 'MISSING'} ({len(CATEGORIES)} categories)")
        return 0 if ok else 1

    STUDIO_DIR.mkdir(parents=True, exist_ok=True)
    result: list[dict] = []
    total_found = 0
    total_dl = 0

    for cid, title, wiki_q, nasa_q in CATEGORIES:
        entries: list[list[str]] = []
        seen: set[str] = set()
        sources = []
        try:
            sources.extend(fetch_wikimedia(wiki_q, args.per_cat))
        except Exception as exc:
            print(f"[warn] Wikimedia failed for {cid}: {exc}", file=sys.stderr)
        if nasa_q and len(sources) < args.per_cat:
            try:
                sources.extend(fetch_nasa(nasa_q, args.per_cat - len(sources)))
            except Exception as exc:
                print(f"[warn] NASA failed for {cid}: {exc}", file=sys.stderr)

        for idx, (url, label) in enumerate(sources, start=1):
            if url in seen:
                continue
            seen.add(url)
            if args.download:
                fname = f"auto_{cid}_{idx}.jpg"
                if _download(url, STUDIO_DIR / fname):
                    entries.append([fname, label])
                    total_dl += 1
                    continue
            entries.append([url, label])
        total_found += len(entries)
        result.append({"id": f"build_{cid}", "title": f"{title} (Build 4K)", "items": entries})

    BUILD_MANIFEST.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Wrote {BUILD_MANIFEST} ({len(result)} categories, {total_found} photos, {total_dl} downloaded)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
