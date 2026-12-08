"""Writes a CycloneDX 1.5 software bill of materials (SBOM) of everything pinned in the requirements files.

    python tools/make_sbom.py 41.0.0 > SBOM_v41.0.0.cdx.json

Anyone can read it to see exactly which libraries (and versions) are inside a release, and feed it to a vulnerability scanner.
"""
import datetime, glob, json, os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
_PIN = re.compile(r"^([A-Za-z0-9_.-]+)\s*==\s*([0-9][0-9A-Za-z.]*)")

def components():
    seen = {}
    for f in sorted(glob.glob(os.path.join(ROOT, "requirements*.txt"))):
        for line in open(f, encoding="utf-8"):
            m = _PIN.match(line.strip())
            if m:
                seen[m.group(1).lower()] = (m.group(1), m.group(2), os.path.basename(f))
    return [{"type": "library", "name": n, "version": v, "purl": "pkg:pypi/%s@%s" % (n.lower().replace("_", "-"), v),
             "properties": [{"name": "declared-in", "value": src}]} for n, v, src in seen.values()]

def sbom(version):
    return {"bomFormat": "CycloneDX", "specVersion": "1.5", "version": 1,
            "metadata": {"timestamp": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
                         "component": {"type": "application", "name": "SPS Browser", "version": version,
                                       "licenses": [{"license": {"id": "GPL-3.0-only"}}]}},
            "components": components()}

if __name__ == "__main__":
    print(json.dumps(sbom(sys.argv[1] if len(sys.argv) > 1 else "0.0.0"), indent=2))
