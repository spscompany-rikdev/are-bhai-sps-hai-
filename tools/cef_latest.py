#!/usr/bin/env python3
"""Is there a newer stable CEF (= newer Chromium security fixes) than the one in cef_version.txt?
   python tools/cef_latest.py              -> prints JSON, exit 0
   python tools/cef_latest.py --github-output  -> also writes newer/latest/chromium to $GITHUB_OUTPUT"""
import argparse, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cef_index

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument("--platform", default="windows64")
ap.add_argument("--channel", default="stable")
ap.add_argument("--index-file", help="use a saved index.json (tests)")
ap.add_argument("--current", help="version to compare with (default: cef_version.txt; tests)")
ap.add_argument("--github-output", action="store_true")
a = ap.parse_args()
cur = a.current or open(os.path.join(root, "cef_version.txt")).read().strip()
idx = json.load(open(a.index_file)) if a.index_file else cef_index.fetch_index()
lat = cef_index.latest(idx, a.platform, a.channel)
if not lat:
    sys.exit("no %s build found for %s in the CEF index" % (a.channel, a.platform))
newer = cef_index.sort_key({"cef_version": lat["cef_version"]}) > cef_index.sort_key({"cef_version": cur})
out = {"current": cur, "latest": lat["cef_version"], "chromium": lat["chromium"], "newer": newer, "url": lat["url"]}
print(json.dumps(out, indent=1))
if a.github_output and os.environ.get("GITHUB_OUTPUT"):
    with open(os.environ["GITHUB_OUTPUT"], "a") as f:
        f.write("newer=%s\nlatest=%s\nchromium=%s\ncurrent=%s\n" % ("true" if newer else "false", lat["cef_version"], lat["chromium"], cur))
