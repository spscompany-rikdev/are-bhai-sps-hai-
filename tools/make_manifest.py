#!/usr/bin/env python3
"""Writes files.manifest into a program folder: one line per file "<sha256>  <size>  <relative/path>".
The browser's "Check files / Repair" compares the installed files with this list (a different or missing file is replaced by the installer).
Usage: python tools/make_manifest.py "dist/SPS Browser" """
import hashlib, os, sys
root = sys.argv[1]
lines = []
for d, _, files in os.walk(root):
    for f in sorted(files):
        full = os.path.join(d, f)
        rel = os.path.relpath(full, root).replace(os.sep, "/")
        if rel == "files.manifest":
            continue
        h = hashlib.sha256()
        with open(full, "rb") as fh:
            for chunk in iter(lambda: fh.read(1 << 20), b""):
                h.update(chunk)
        lines.append("%s  %d  %s" % (h.hexdigest(), os.path.getsize(full), rel))
lines.sort(key=lambda l: l.split("  ", 2)[2])
with open(os.path.join(root, "files.manifest"), "w", encoding="utf-8", newline="\n") as fh:
    fh.write("# SPS Browser file list (sha256, size, path)\n" + "\n".join(lines) + "\n")
print("manifest:", len(lines), "files")
