"""Downloads the free helper programs of SPS VPN at BUILD time (stdlib only). CEF edition of python_reference/src/sps_vpn_fetch.py.

  tools/fetch_vpn_components.py -> <program folder>/vpn/     (the installer / archive then ships them)
At RUN time the Rust core (rust/sps_safety/src/vpn/fetch.rs) downloads wireproxy / Tor into <data folder>/vpn/bin/ when they are still missing.
Differences from the Python original: the target architecture can be forced (CI builds x86 / arm64 on an x64 runner), and the 32-bit WireGuard MSI is supported.

wireproxy  (ISC licence)   https://github.com/windtf/wireproxy   (moved from pufferffish/wireproxy; both addresses are tried)
Tor expert bundle (BSD)    https://www.torproject.org            (SHA-256 verified against the published list)
WireGuard MSI (Windows)    https://download.wireguard.com        (Authenticode "WireGuard LLC" is verified again before install)
"""
import hashlib, io, json, os, platform, re, shutil, sys, tarfile, time, urllib.parse, urllib.request, zipfile

UA = {"User-Agent": "SPS-Browser-helper-download"}
WIREPROXY_REPOS = ("windtf/wireproxy", "pufferffish/wireproxy")


def _get(url, timeout=120, tries=3):
    last = None
    for i in range(tries):
        try:
            headers = dict(UA)
            tok = os.environ.get("GITHUB_TOKEN")
            if tok and urllib.parse.urlparse(url).hostname == "api.github.com":
                headers["Authorization"] = "Bearer " + tok
            with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=timeout) as r:
                return r.read()
        except Exception as e:                                    # network hiccup / rate limit: wait and retry
            last = e
            time.sleep(1.5 * (i + 1))
    raise RuntimeError("download failed (%s): %s" % (url.split("?")[0], last))


FORCE_ARCH = None   # "amd64" | "arm64" | "386": set by tools/fetch_vpn_components.py --arch (the CI target, not the runner)


def platform_tag():
    osn = {"Windows": "windows", "Linux": "linux", "Darwin": "darwin"}.get(platform.system(), "")
    m = platform.machine().lower()
    arch = "arm64" if m in ("arm64", "aarch64") else "386" if m in ("i386", "i686", "x86") else "amd64"
    if FORCE_ARCH in ("amd64", "arm64", "386"):
        arch = FORCE_ARCH
    return osn, arch


def _extract_member(data, asset_name, exe):
    if asset_name.endswith(".zip"):
        z = zipfile.ZipFile(io.BytesIO(data))
        return z.read(next(n for n in z.namelist() if os.path.basename(n) == exe))
    t = tarfile.open(fileobj=io.BytesIO(data), mode="r:gz")
    m = next(m for m in t.getmembers() if m.isfile() and os.path.basename(m.name) == exe)
    return t.extractfile(m).read()


def fetch_wireproxy(dest_dir):
    """Puts wireproxy(.exe) into dest_dir and returns its path. Tries the plain download links first (no API limits)."""
    osn, arch = platform_tag()
    if not osn:
        raise RuntimeError("unsupported system")
    exe = "wireproxy.exe" if osn == "windows" else "wireproxy"
    archs = [arch] + (["amd64"] if (osn == "windows" and arch == "arm64") else [])     # Windows on ARM runs x64 programs
    names = []
    for a in archs:
        names += ["wireproxy_%s_%s.tar.gz" % (osn, a), "wireproxy_%s_%s.zip" % (osn, a)]
    errors, blob = [], None
    for repo in WIREPROXY_REPOS:
        for n in names:
            try:
                blob = _extract_member(_get("https://github.com/%s/releases/latest/download/%s" % (repo, n), 180, 2), n, exe)
                break
            except Exception as e:
                errors.append(str(e))
        if blob:
            break
    if not blob:                                                    # last resort: the release list
        for repo in WIREPROXY_REPOS:
            try:
                rel = json.loads(_get("https://api.github.com/repos/%s/releases/latest" % repo))
                a = next(a for ar in archs for a in rel["assets"]
                         if a["name"].startswith("wireproxy_%s_%s" % (osn, ar)) and a["name"].endswith((".tar.gz", ".zip")))
                blob = _extract_member(_get(a["browser_download_url"], 180), a["name"], exe)
                break
            except Exception as e:
                errors.append(str(e))
    if not blob:
        raise RuntimeError("wireproxy could not be downloaded: " + " | ".join(errors[-3:]))
    os.makedirs(dest_dir, exist_ok=True)
    path = os.path.join(dest_dir, exe)
    tmp = path + ".part"
    with open(tmp, "wb") as f:
        f.write(blob)
    os.chmod(tmp, 0o700)
    os.replace(tmp, path)
    return path


def fetch_tor(dest_dir):
    osn, arch = platform_tag()
    tor_os = {"windows": "windows", "linux": "linux", "darwin": "macos"}[osn]
    tor_arch = {"amd64": "x86_64", "arm64": "aarch64", "386": "i686"}[arch]
    ver = json.loads(_get("https://aus1.torproject.org/torbrowser/update_3/release/downloads.json"))["version"]
    if not re.match(r"^[0-9.]+$", ver):
        raise RuntimeError("unexpected Tor version string")
    base = "https://dist.torproject.org/torbrowser/%s/" % ver
    name, data = None, None
    for ta in [tor_arch] + (["x86_64"] if osn == "windows" and tor_arch == "aarch64" else []):   # no ARM Windows build: x64 runs emulated
        name = "tor-expert-bundle-%s-%s-%s.tar.gz" % (tor_os, ta, ver)
        try:
            data = _get(base + name, 300, 2); break
        except Exception as e:
            err = e
    if data is None:
        raise err
    sums = _get(base + "sha256sums-signed-build.txt").decode("utf-8", "replace")
    expect = next((l.split()[0] for l in sums.splitlines() if l.strip().endswith(name)), None)
    if not expect:
        raise RuntimeError("no checksum published for " + name)
    if hashlib.sha256(data).hexdigest() != expect.lower():
        raise RuntimeError("checksum of %s does not match - NOT installing it" % name)
    dest = os.path.join(dest_dir, "tor")
    shutil.rmtree(dest, ignore_errors=True)
    os.makedirs(dest, exist_ok=True)
    t = tarfile.open(fileobj=io.BytesIO(data), mode="r:gz")
    real = os.path.realpath(dest)
    for m in t.getmembers():                                        # refuse path tricks
        target = os.path.realpath(os.path.join(dest, m.name))
        if not target.startswith(real + os.sep) and target != real:
            raise RuntimeError("unsafe path in archive: " + m.name)
        if m.issym() or m.islnk():
            continue
        t.extract(m, dest)
    return dest


def fetch_wireguard_msi(dest_dir):
    if not sys.platform.startswith("win"):
        raise RuntimeError("only needed on Windows")
    listing = _get("https://download.wireguard.com/windows-client/").decode("utf-8", "replace")
    arch = platform_tag()[1]
    flavours = ["arm64", "amd64"] if arch == "arm64" else ["x86"] if arch == "386" else ["amd64"]   # the ARM driver is preferred on Windows on ARM
    names = []
    for flavour in flavours:
        names = sorted(set(re.findall(r'wireguard-%s-(\d+(?:\.\d+)*)\.msi' % flavour, listing)), key=lambda v: [int(x) for x in v.split(".")])
        if names:
            break
    if not names:
        raise RuntimeError("no WireGuard MSI found in the listing")
    fn = "wireguard-%s-%s.msi" % (flavour, names[-1])
    os.makedirs(dest_dir, exist_ok=True)
    with open(os.path.join(dest_dir, fn), "wb") as f:
        f.write(_get("https://download.wireguard.com/windows-client/" + fn, 300))
    return os.path.join(dest_dir, fn)
