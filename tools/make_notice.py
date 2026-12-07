#!/usr/bin/env python3
"""Signed update notice (SPS_UPDATE.txt) - same format the Python browser used.
   SPS_UPDATE_PRIVATE_KEY (hex, 64 chars) comes from the environment (a GitHub secret), never from a file in the repo."""
import argparse, hashlib, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sps_ed25519

ap = argparse.ArgumentParser()
ap.add_argument("installer"); ap.add_argument("version"); ap.add_argument("url"); ap.add_argument("--notes", default=""); ap.add_argument("--out", default="SPS_UPDATE.txt")
ap.add_argument("--derive-pubkey", action="store_true")
a = ap.parse_args() if "--derive-pubkey" not in sys.argv else None
key = os.environ.get("SPS_UPDATE_PRIVATE_KEY", "").strip()
if "--derive-pubkey" in sys.argv:
    print(sps_ed25519.public_key(bytes.fromhex(key)).hex()); sys.exit(0)
if len(key) != 64: sys.exit("SPS_UPDATE_PRIVATE_KEY missing or not 64 hex characters")
data = open(a.installer, "rb").read()
info = {"version": a.version, "url": a.url, "sha256": hashlib.sha256(data).hexdigest(), "size": len(data), "mandatory": True}
msg = ("SPS-UPDATE-V1\nversion=%s\nurl=%s\nsha256=%s\nsize=%d\nmandatory=yes\n" % (info["version"], info["url"], info["sha256"], info["size"])).encode()
sig = sps_ed25519.sign(bytes.fromhex(key), msg).hex()
text = "SPS-UPDATE-BEGIN\nversion: %s\nurl: %s\nsha256: %s\nsize: %d\nmandatory: yes\nsignature: %s\n%sSPS-UPDATE-END\n" % (info["version"], info["url"], info["sha256"], info["size"], sig, ("notes: " + a.notes + "\n") if a.notes else "")
open(a.out, "w").write(text); print(text)
