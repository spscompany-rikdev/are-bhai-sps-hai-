#!/usr/bin/env bash
# Compile-checks every C++ source for WINDOWS with mingw-w64 against the real CEF headers (syntax only, no CEF binaries needed).
# Needs: sudo apt-get install g++-mingw-w64-x86-64, and the headers that tools/check_cpp.sh fetches.  Run: bash tools/check_cpp_win.sh
cd "$(dirname "$0")/.." || exit 1
H="${CEF_HEADERS:-$HOME/.cache/sps-cef-headers}"
[ -d "$H/include" ] || bash tools/check_cpp.sh >/dev/null 2>&1
command -v x86_64-w64-mingw32-g++ >/dev/null || { echo "mingw-w64 g++ is not installed: this check cannot run"; exit 2; }
fail=0
for f in cpp/*.cc cpp/tests/*.cc; do
  case "$f" in *posix*|*mac*) continue;; esac
  out="$(x86_64-w64-mingw32-g++ -std=c++20 -fsyntax-only -Wno-unused-parameter -Wno-unknown-pragmas -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DGENERATING_CEF_API_HASH -DSPS_VERSION='"0.0.0"' -include windows.h -Dsmall=char -I"$H" -Icpp -I. "$f" 2>&1 | grep -E " error" -A2 | head -12)"
  if [ -n "$out" ]; then echo "=== $f"; echo "$out"; fail=1; else echo "ok  $f"; fi
done
exit $fail
