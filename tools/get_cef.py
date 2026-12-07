#!/usr/bin/env python3
"""Download + verify (SHA-1 from the official index) + extract the CEF binary distribution.
   python tools/get_cef.py --out third_party [--version X] [--platform windows64]   -> prints the extracted folder"""
import argparse, bz2, hashlib, os, sys, tarfile, urllib.request
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cef_index

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument("--out", default=os.path.join(root, "third_party"))
ap.add_argument("--version")
ap.add_argument("--platform", default="windows64")
ap.add_argument("--kind", default="minimal")
a = ap.parse_args()
ver = a.version or open(os.path.join(root, "cef_version.txt")).read().strip()
idx = cef_index.fetch_index()
if ver in ("", "unset", "latest"):
    ver = cef_index.latest(idx, a.platform, "stable", a.kind)["cef_version"]
info = cef_index.find(idx, ver, a.platform, a.kind)
if not info:
    sys.exit("CEF %s (%s/%s) is not in the official index" % (ver, a.platform, a.kind))
os.makedirs(a.out, exist_ok=True)
arc = os.path.join(a.out, info["file"])
if not os.path.exists(arc):
    urllib.request.urlretrieve(info["url"], arc)
h = hashlib.sha1(open(arc, "rb").read()).hexdigest()
if info["sha1"] and h != info["sha1"]:
    os.remove(arc)
    sys.exit("SHA-1 mismatch for %s: got %s expected %s" % (info["file"], h, info["sha1"]))
with tarfile.open(arc, "r:bz2") as t:
    base = os.path.realpath(a.out)
    for m in t.getmembers():                                  # refuse path traversal
        if not os.path.realpath(os.path.join(a.out, m.name)).startswith(base + os.sep):
            sys.exit("unsafe path in archive: " + m.name)
    t.extractall(a.out)
os.remove(arc)                                                # keep the runner's disk small
print(os.path.join(a.out, info["file"].replace(".tar.bz2", "")))
