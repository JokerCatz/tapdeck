#!/usr/bin/env bash
# Run idf.py with the build tree and generated sdkconfig kept OUTSIDE the repo (the repo is synced by Syncthing).
#   tools/idf.sh build | -p PORT flash | ...
# (the activate script ends the shell when sourced from a script, so it runs inside bash -c, like NightStandNano's board.sh)
root=$(cd "$(dirname "$0")/.." && pwd)
out=${TAPDECK_OUT:-$HOME/.cache/tapdeck}; mkdir -p "$out"
ROOT="$root" OUT="$out" bash -c 'source "$HOME/.espressif/tools/activate_idf_v6.1.sh" >/dev/null 2>&1; cd "$ROOT" && idf.py -B "$OUT/build" -D SDKCONFIG="$OUT/sdkconfig" "$@"' bash "$@"
