#!/usr/bin/env python3
"""Honesty check for the Settings page: every setting tagged LIVE / RESTART / GUARD / UI in tools/settings_impl.py must be
referenced by real code (C++ in cpp/, or the page scripts in ui/), otherwise it would claim to work and do nothing.
  python tools/check_wired.py          -> lists the problems, exit 1 if any
  python tools/check_wired.py --fix    -> moves the unreferenced keys out of the tag sets (they become "saved only") and rewrites settings_impl.py"""
import os, re, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(root, "tools"))
import settings_impl as S

def corpus():
    parts = []
    skip = {"settings_gen.h", "settings_catalog.js"}
    for d, _, fs in os.walk(root):
        rel = os.path.relpath(d, root)
        if not (rel.startswith("cpp") or rel.startswith("ui")): continue
        for f in fs:
            if f in skip or not f.endswith((".cc", ".h", ".js", ".html")): continue
            parts.append(open(os.path.join(d, f), encoding="utf-8", errors="ignore").read())
    return "\n".join(parts)

text = corpus()
bad = {}
for name in ("LIVE", "RESTART", "GUARD", "UI"):
    for k in sorted(getattr(S, name)):
        if not re.search(r'(?<![A-Za-z0-9_])' + re.escape(k) + r'(?![A-Za-z0-9_])', text):
            bad.setdefault(name, []).append(k)
n = sum(len(v) for v in bad.values())
for name, ks in bad.items():
    print("%s but never referenced by code (%d): %s" % (name, len(ks), " ".join(ks)))
if "--fix" in sys.argv and n:
    src = open(os.path.join(root, "tools", "settings_impl.py"), encoding="utf-8").read()
    for ks in bad.values():
        for k in ks:
            src = re.sub(r'(?<![A-Za-z0-9_])' + re.escape(k) + r'(?![A-Za-z0-9_])[ \t]*', "", src, count=1)
    open(os.path.join(root, "tools", "settings_impl.py"), "w", encoding="utf-8").write(src)
    print("settings_impl.py rewritten; run: python tools/gen_settings.py")
print("OK: every tagged setting is referenced" if not n else "%d setting(s) overclaimed" % n)
sys.exit(1 if n and "--fix" not in sys.argv else 0)
