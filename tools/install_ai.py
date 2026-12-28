#!/usr/bin/env python3
"""Installs the local-AI engine (llama-server) for SPS Browser and optionally one small model.

The browser looks for  <app folder>/local_ai/bin/llama-server[.exe]  and  <app folder>/local_ai/models/*.gguf
(or the same under the profile data folder). This script downloads the newest llama.cpp release for this computer from
github.com/ggml-org/llama.cpp and unpacks its programs into local_ai/bin.

  python3 tools/install_ai.py --dest build/local_ai
  python3 tools/install_ai.py --dest "C:/Program Files/SPS Browser/local_ai" --model URL_OF_A_GGUF_FILE

Needs internet only while it runs. Nothing is sent anywhere except the download requests.
"""
import argparse, io, json, os, platform, stat, sys, tarfile, urllib.parse, urllib.request, zipfile

API = "https://api.github.com/repos/ggml-org/llama.cpp/releases/latest"
MAX_BYTES = 600 * 1024 * 1024


def fetch(url, limit=MAX_BYTES):
    headers = {"User-Agent": "SPS-Browser-installer"}
    tok = os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN") or ""
    parsed = urllib.parse.urlsplit(url)
    if tok and parsed.scheme == "https" and (parsed.hostname or "").lower() == "api.github.com":
        headers["Authorization"] = "Bearer " + tok
    req = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(req, timeout=60) as r:
        data = r.read(limit + 1)
    if len(data) > limit:
        raise SystemExit("download is larger than the safety limit: " + url)
    return data


def wanted_tokens(force_os=None, force_arch=None):
    sysname, mach = (force_os or platform.system()).lower(), (force_arch or platform.machine()).lower()
    arm = mach in ("arm64", "aarch64")
    if sysname == "windows":
        return ["win", "cpu", "arm64" if arm else "x64"]   # older releases call the plain CPU build "avx2": see pick_asset
    if sysname == "darwin":
        return ["macos", "arm64" if arm else "x64"]
    return ["ubuntu", "arm64" if arm else "x64"]


def pick_asset(assets, force_os=None, force_arch=None):
    base = wanted_tokens(force_os, force_arch)
    tries = [base]
    if base[0] == "win" and base[-1] == "x64":
        tries.append(["win", "avx2", "x64"])          # releases before the "cpu" naming
    if base[0] == "win" and base[-1] == "arm64":
        tries.append(["win", "arm64"])
    for toks in tries:
        best = None
        for a in assets:
            n = a["name"].lower()
            if not (n.endswith(".zip") or n.endswith(".tar.gz")) or "-bin-" not in n:
                continue
            if all(t in n for t in toks) and not any(x in n for x in ("cuda", "vulkan", "hip", "sycl", "opencl", "kleidiai", "rocm", "openvino", "cudart")):
                if best is None or len(n) < len(best["name"]):
                    best = a
        if best:
            return best
    return None


def safe_target(root, name):
    target = os.path.normpath(os.path.join(root, name))
    if not (target == root or target.startswith(root + os.sep)):
        raise SystemExit("unsafe path in archive: " + name)
    return target


def unpack(data, name, bin_dir):
    os.makedirs(bin_dir, exist_ok=True)
    root = os.path.abspath(bin_dir)
    count = 0
    if name.endswith(".zip"):
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            for m in z.infolist():
                if m.is_dir():
                    continue
                out = safe_target(root, os.path.basename(m.filename))   # flat: the programs and their libraries side by side
                with open(out, "wb") as f:
                    f.write(z.read(m))
                count += 1
    else:
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as t:
            for m in t.getmembers():
                if not m.isfile():
                    continue
                out = safe_target(root, os.path.basename(m.name))
                with open(out, "wb") as f:
                    f.write(t.extractfile(m).read())
                count += 1
    for fn in os.listdir(root):
        if fn.startswith("llama-server") and not fn.endswith(".dll"):
            p = os.path.join(root, fn)
            os.chmod(p, os.stat(p).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return count


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dest", default="local_ai", help="the local_ai folder to fill (default: ./local_ai)")
    ap.add_argument("--os", help="windows, linux or darwin (default: this computer)")
    ap.add_argument("--arch", help="x64 or arm64 (default: this computer)")
    ap.add_argument("--model", help="optional https address of one .gguf model file to download into local_ai/models")
    a = ap.parse_args()
    rel = json.loads(fetch(API, 5_000_000))
    asset = pick_asset(rel.get("assets", []), a.os, a.arch)
    if not asset:
        raise SystemExit("no llama.cpp build found for this computer in release " + str(rel.get("tag_name")))
    print("Downloading", asset["name"], "...")
    n = unpack(fetch(asset["browser_download_url"]), asset["name"].lower(), os.path.join(a.dest, "bin"))
    print("Unpacked", n, "files into", os.path.join(a.dest, "bin"))
    if a.model:
        if not a.model.lower().startswith("https://") or not a.model.lower().split("?")[0].endswith(".gguf"):
            raise SystemExit("--model must be an https address of a .gguf file")
        mdir = os.path.join(a.dest, "models")
        os.makedirs(mdir, exist_ok=True)
        fn = os.path.basename(a.model.split("?")[0])
        print("Downloading model", fn, "...")
        with open(os.path.join(mdir, fn), "wb") as f:
            f.write(fetch(a.model, 8 * 1024 * 1024 * 1024))
        print("Model saved to", os.path.join(mdir, fn))
    print("Done. Start SPS Browser and open the AI sidebar.")


if __name__ == "__main__":
    sys.exit(main())
