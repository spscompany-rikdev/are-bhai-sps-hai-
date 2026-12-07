#!/usr/bin/env python3
"""CycloneDX-style SBOM: Rust crates (from Cargo.lock) + CEF/Chromium version. Usage: make_sbom.py VERSION CEF_VERSION out.json"""
import json, os, re, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ver, cef, out = sys.argv[1:4]
comps = [{"type": "library", "name": "cef", "version": cef, "description": "Chromium Embedded Framework (Chromium engine)"}]
lock = open(os.path.join(root, "rust", "sps_safety", "Cargo.lock")).read()
for m in re.finditer(r'\[\[package\]\]\nname = "([^"]+)"\nversion = "([^"]+)"', lock):
    if m.group(1) != "sps_safety":
        comps.append({"type": "library", "name": m.group(1), "version": m.group(2), "purl": "pkg:cargo/%s@%s" % m.groups()})
json.dump({"bomFormat": "CycloneDX", "specVersion": "1.5", "version": 1, "metadata": {"component": {"type": "application", "name": "SPS Browser", "version": ver}}, "components": comps}, open(out, "w"), indent=1)
print(len(comps), "components ->", out)
