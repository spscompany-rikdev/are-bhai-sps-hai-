#!/usr/bin/env python3
"""MSVC linker .map -> small text file "<rva hex> <decorated name>" (sorted), read by the browser after a crash to name the function."""
import re, sys
src, dst = sys.argv[1], sys.argv[2]
base = None; rows = []
rx = re.compile(r"^\s*[0-9a-fA-F]{4}:[0-9a-fA-F]{8}\s+(\S+)\s+([0-9a-fA-F]{16})\s")
for line in open(src, errors="replace"):
    m = re.search(r"Preferred load address is\s+([0-9a-fA-F]+)", line)
    if m: base = int(m.group(1), 16); continue
    m = rx.match(line)
    if m: rows.append((int(m.group(2), 16), m.group(1)))
if base is None or not rows: sys.exit("no symbols found in the map")
rows = sorted(set((a - base, n) for a, n in rows))
with open(dst, "w") as f:
    for a, n in rows: f.write("%x %s\n" % (a, n))
print("symbols:", len(rows))
