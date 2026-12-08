"""Daily auto-patch helper (used by .github/workflows/auto-patch.yml; also runnable by hand).

    python tools/auto_patch.py --check            show which pinned libraries have a newer SAFE version
    python tools/auto_patch.py --apply            write the newer pins into requirements-build.txt
    python tools/auto_patch.py --next-version 40.2.0   print 40.2.1

SAFE means: same major.minor for Qt/PyQt (a new minor = a new Qt = a human decision), a stable release (no rc/dev/beta),
not yanked on PyPI. Nothing here ever downgrades or crosses a minor version by itself.
"""
import argparse, json, os, re, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REQ = os.path.join(HERE, "..", "requirements-build.txt")
# package -> how far an automatic bump may go: "minor" = same major.minor, "major" = same major (calendar versions like certifi)
POLICY = {"PyQt6": "minor", "PyQt6-Qt6": "minor", "PyQt6-WebEngine": "minor", "PyQt6-WebEngine-Qt6": "minor", "PyQt6-sip": "minor",
          "psutil": "minor", "watchdog": "minor", "requests": "minor", "certifi": "major", "segno": "minor"}
_PIN = re.compile(r"^([A-Za-z0-9_.-]+)==([0-9][0-9A-Za-z.]*)(\s*(#.*)?)$")


def vtuple(v):
    return tuple(int(x) for x in re.findall(r"\d+", v)[:4])


def is_stable(v):
    return re.fullmatch(r"\d+(\.\d+){1,3}", v) is not None


def read_pins(text):
    pins = {}
    for line in text.splitlines():
        m = _PIN.match(line.strip()) if line.strip() and not line.lstrip().startswith("#") else None
        if m:
            pins[m.group(1)] = m.group(2)
    return pins


def pick_newest(current, releases, policy):
    """releases: {version: [file dicts]} as in PyPI JSON. Returns the newest allowed stable version that is newer than current, or None."""
    cur = vtuple(current)
    best = None
    for v, files in releases.items():
        if not is_stable(v) or not files or all(f.get("yanked") for f in files):
            continue
        t = vtuple(v)
        if t <= cur:
            continue
        if policy == "minor" and t[:2] != cur[:2]:
            continue
        if policy == "major" and t[:1] != cur[:1]:
            continue
        if best is None or t > vtuple(best):
            best = v
    return best


def fetch_releases(pkg):
    with urllib.request.urlopen("https://pypi.org/pypi/%s/json" % pkg, timeout=30) as r:
        return json.load(r)["releases"]


def plan(text, fetch=fetch_releases):
    changes = {}
    for pkg, cur in read_pins(text).items():
        pol = POLICY.get(pkg)
        if not pol:
            continue
        try:
            new = pick_newest(cur, fetch(pkg), pol)
        except Exception as e:                               # PyPI down: skip, try again tomorrow
            print("skip %s: %s" % (pkg, e), file=sys.stderr)
            continue
        if new:
            changes[pkg] = (cur, new)
    return changes


def apply_changes(text, changes):
    out = []
    for line in text.splitlines():
        m = _PIN.match(line.strip()) if line.strip() and not line.lstrip().startswith("#") else None
        if m and m.group(1) in changes:
            line = "%s==%s%s" % (m.group(1), changes[m.group(1)][1], ("   " + m.group(4)) if m.group(4) else "")
        out.append(line)
    return "\n".join(out) + "\n"


def next_version(v):
    a = list(vtuple(v)[:3]) + [0, 0, 0]
    return "%d.%d.%d" % (a[0], a[1], a[2] + 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true"); ap.add_argument("--apply", action="store_true"); ap.add_argument("--next-version")
    a = ap.parse_args()
    if a.next_version:
        print(next_version(a.next_version)); return
    text = open(REQ, encoding="utf-8").read()
    ch = plan(text)
    summary = "; ".join("%s %s -> %s" % (k, o, n) for k, (o, n) in ch.items()) or "nothing to update"
    print(summary)
    if a.apply and ch:
        open(REQ, "w", encoding="utf-8").write(apply_changes(text, ch))
    out = os.environ.get("GITHUB_OUTPUT")
    if out:
        with open(out, "a", encoding="utf-8") as f:
            f.write("changed=%s\nsummary=%s\n" % ("true" if ch else "false", summary))


if __name__ == "__main__":
    main()
