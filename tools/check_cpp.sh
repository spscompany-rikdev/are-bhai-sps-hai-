#!/usr/bin/env bash
# Compile-checks the C++ sources against the REAL CEF headers (no CEF binaries needed). Linux, g++ 12+.
#   tools/check_cpp.sh                 -> every cpp/*.cc that does not belong to Windows
#   tools/check_cpp.sh shell.cc app.cc -> only these
# Headers are fetched once into $CEF_HEADERS (default ~/.cache/sps-cef-headers) from github.com/chromiumembedded/cef.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
H="${CEF_HEADERS:-$HOME/.cache/sps-cef-headers}"
if [[ ! -f "$H/.ready" ]]; then
  rm -rf "$H"; mkdir -p "$(dirname "$H")"
  git clone --depth 1 --filter=blob:none --sparse https://github.com/chromiumembedded/cef.git "$H"
  git -C "$H" sparse-checkout set --no-cone /include /libcef_dll /tools /cef_api_versions.json
  mkdir -p "$H/tools/_gen"
  # files that CEF generates at build time: small stand-ins that are enough for type checking
  (cd "$H/tools" && python3 - <<'PY'
import json, os, sys
sys.path.insert(0, ".")
from make_api_versions_header import make_api_versions_header
j = json.load(open("../cef_api_versions.json"))
j.setdefault("hashes", {})
for v in j["hashes"].values():
    for k in ("comment", "linux", "mac", "universal", "windows"): v.setdefault(k, "x")
open("../include/cef_api_versions.h", "w").write(make_api_versions_header(j))
PY
  ) || { echo "could not generate cef_api_versions.h"; exit 1; }
  cat > "$H/include/cef_config.h" <<'EOT'
#ifndef CEF_INCLUDE_CEF_CONFIG_H_
#define CEF_INCLUDE_CEF_CONFIG_H_
#if defined(__linux__)
#define OS_LINUX 1
#endif
#define CEF_USE_ATL 0
#endif
EOT
  cat > "$H/include/cef_version.h" <<'EOT'
#ifndef CEF_INCLUDE_CEF_VERSION_H_
#define CEF_INCLUDE_CEF_VERSION_H_
#define CEF_VERSION "0.0.0+g0+chromium-0.0.0.0"
#define CEF_VERSION_MAJOR 0
#define CEF_VERSION_MINOR 0
#define CEF_VERSION_PATCH 0
#define CEF_COMMIT_NUMBER 0
#define CEF_COMMIT_HASH "0"
#define COPYRIGHT_YEAR 2026
#define CHROME_VERSION_MAJOR 0
#define CHROME_VERSION_MINOR 0
#define CHROME_VERSION_BUILD 0
#define CHROME_VERSION_PATCH 0
#define DO_MAKE_STRING(p) #p
#define MAKE_STRING(p) DO_MAKE_STRING(p)
#include "include/internal/cef_export.h"
#endif
EOT
  touch "$H/.ready"
fi
cd "$ROOT/cpp"
if [[ $# -gt 0 ]]; then FILES=("$@"); else FILES=($(ls *.cc | grep -v -E '_win\.cc$|^main_win|^sandbox_win|_mac\.cc$')); fi
fail=0
for f in "${FILES[@]}"; do
  out="$(g++ -std=c++20 -fsyntax-only -Wall -Wno-unused-parameter -DGENERATING_CEF_API_HASH -DSPS_VERSION='"0.0.0"' -I"$H" -I. "$f" 2>&1 | grep -E "error|warning" -A2 | head -30 || true)"
  if [[ -n "$out" ]]; then echo "=== $f"; echo "$out"; fail=1; else echo "ok  $f"; fi
done
exit $fail
