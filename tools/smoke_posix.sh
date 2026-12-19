#!/usr/bin/env bash
# Start the browser, let it run 20 s, check it is still alive and has its helper processes. Used by CI on Linux (inside xvfb) and macOS.
#   tools/smoke_posix.sh <program> <folder that contains it, to count helper processes>
# Exit 0 = alive with at least 3 processes, 1 = not.
BIN="$1"; DIR="$2"; shift 2 || true; DATA="$HOME/.sps-browser"
rm -f "$DATA/starting.flag" "$DATA/startup_stage.txt" "$DATA/crash_trace.txt"
"$BIN" "$@" > /tmp/sps_smoke.out 2>&1 &
P=$!
sleep 20
mine() { pgrep -f "$DIR" | grep -v -x -e "$$" -e "$PPID" || true; }   # the browser and its helpers, not this script
N=$(mine | grep -c . || true)
OK=1
if kill -0 "$P" 2>/dev/null && [[ "${N:-0}" -ge 3 ]]; then echo "alive: $N processes"; OK=0; else echo "::error::browser not alive after 20 s (processes: ${N:-0})"; fi
while IFS= read -r pid; do [[ -n "$pid" ]] && kill "$pid" 2>/dev/null || true; done < <(mine); kill "$P" 2>/dev/null || true
if [[ $OK -ne 0 ]]; then
  echo "---- program output"; tail -40 /tmp/sps_smoke.out
  for f in crash_trace.txt startup_stage.txt debug.log; do [[ -f "$DATA/$f" ]] && { echo "---- $f"; tail -60 "$DATA/$f"; }; done
fi
exit $OK
