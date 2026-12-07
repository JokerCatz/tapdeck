#!/usr/bin/env bash
# Same as idf.sh but for the test central (tools/testcentral), built in ~/.cache/tapdeck/tc. Needs TC_TARGET=<DUT BLE address> to build.
root=$(cd "$(dirname "$0")/../tools/testcentral" && pwd)
touch "$root/main/CMakeLists.txt"   # TC_TARGET is a compile definition read at configure time: force a reconfigure
out=${TAPDECK_OUT:-$HOME/.cache/tapdeck}/tc; mkdir -p "$out"
ROOT="$root" OUT="$out" bash -c 'source "$HOME/.espressif/tools/activate_idf_v6.1.sh" >/dev/null 2>&1; cd "$ROOT" && idf.py -B "$OUT/build" -D SDKCONFIG="$OUT/sdkconfig" "$@"' bash "$@"
