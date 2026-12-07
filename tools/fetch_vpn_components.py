"""Put the FREE helper programs SPS VPN needs into <folder>/vpn/ :  wireproxy, Tor, (Windows) the WireGuard installer.

Usage:  python tools/fetch_vpn_components.py <SPS Browser folder> [--only wireproxy|tor|wireguard] [--arch amd64|arm64|386] [--strict]

--arch    target CPU (the CI builds x86 and arm64 on an x64 runner); default = the CPU of this machine
--strict  exit with an error when a REQUIRED part (wireproxy; on Windows also the WireGuard MSI) is missing, so a release can never be
          published without a working browser VPN. Without --strict a failure only prints a warning: the browser can still download
          wireproxy / Tor by itself the first time you press Connect (Rust core, vpn/fetch.rs).
Port of python_reference/tools/fetch_vpn_components.py (the download code is tools/sps_vpn_fetch.py, next to this file).
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sps_vpn_fetch as F


def main(argv):
    if not argv or argv[0].startswith("--"):
        print(__doc__); return 2
    vpn = os.path.join(argv[0], "vpn")
    only = argv[argv.index("--only") + 1] if "--only" in argv else None
    if "--arch" in argv:
        arch = argv[argv.index("--arch") + 1]
        if arch not in ("amd64", "arm64", "386"):
            print("ERROR: --arch must be amd64, arm64 or 386"); return 2
        F.FORCE_ARCH = arch
    strict = "--strict" in argv
    required = {"wireproxy"} | ({"wireguard"} if sys.platform.startswith("win") else set())
    steps = (("wireproxy", F.fetch_wireproxy), ("tor", F.fetch_tor), ("wireguard", F.fetch_wireguard_msi))
    ok, missing = [], []
    for name, fn in steps:
        if only and only != name:
            continue
        if name == "wireguard" and not sys.platform.startswith("win"):
            continue
        try:
            fn(vpn); ok.append(name); print("[vpn] installed", name)
        except Exception as e:
            print("::warning::SPS VPN component '%s' was not included: %s" % (name, e))
            if name in required:
                missing.append(name)
    if ok:
        with open(os.path.join(vpn, "NOTICE.txt"), "w", encoding="utf-8") as f:
            f.write("Third-party programs used by SPS VPN (unchanged, from their official releases):\n"
                    "- wireproxy (ISC licence) https://github.com/windtf/wireproxy\n"
                    "- Tor (BSD 3-clause licence) https://www.torproject.org\n"
                    "- WireGuard for Windows installer (MIT/GPL, signed by WireGuard LLC) https://www.wireguard.com\n")
    if strict and missing:
        print("ERROR: required VPN component(s) missing: " + ", ".join(missing)); return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
