"""Helpers for the official CEF automated-builds index (https://cef-builds.spotifycdn.com/index.json)."""
import json, re, urllib.request

INDEX_URL = "https://cef-builds.spotifycdn.com/index.json"
BASE_URL = "https://cef-builds.spotifycdn.com/"


def fetch_index(url=INDEX_URL):
    req = urllib.request.Request(url, headers={"User-Agent": "sps-browser-ci"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return json.loads(r.read().decode("utf-8"))


def chromium_tuple(cef_version):
    m = re.search(r"chromium-(\d+)\.(\d+)\.(\d+)\.(\d+)", cef_version)
    return tuple(int(x) for x in m.groups()) if m else (0, 0, 0, 0)


def cef_tuple(cef_version):
    m = re.match(r"(\d+)\.(\d+)\.(\d+)", cef_version)
    return tuple(int(x) for x in m.groups()) if m else (0, 0, 0)


def sort_key(v):
    return (chromium_tuple(v["cef_version"]), cef_tuple(v["cef_version"]))


def latest(index, platform="windows64", channel="stable", kind="minimal"):
    """Newest build of `channel` that has a `kind` distribution. Returns dict or None."""
    best = None
    for v in index.get(platform, {}).get("versions", []):
        if v.get("channel") != channel:
            continue
        f = next((f for f in v.get("files", []) if f.get("type") == kind), None)
        if not f:
            continue
        if best is None or sort_key(v) > sort_key(best[0]):
            best = (v, f)
    if not best:
        return None
    v, f = best
    return {"cef_version": v["cef_version"], "chromium": v.get("chromium_version", ""), "file": f["name"], "sha1": f.get("sha1", ""), "size": f.get("size", 0),
            "url": BASE_URL + f["name"].replace("+", "%2B")}


def find(index, cef_version, platform="windows64", kind="minimal"):
    for v in index.get(platform, {}).get("versions", []):
        if v["cef_version"] == cef_version:
            f = next((f for f in v.get("files", []) if f.get("type") == kind), None)
            if f:
                return {"cef_version": cef_version, "file": f["name"], "sha1": f.get("sha1", ""), "size": f.get("size", 0), "url": BASE_URL + f["name"].replace("+", "%2B")}
    return None
