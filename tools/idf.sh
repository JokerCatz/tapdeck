#!/usr/bin/env bash
# Run idf.py with the build tree and generated sdkconfig kept OUTSIDE the repo (the repo is synced by Syncthing).
#   tools/idf.sh build | -p PORT flash | ...          ESP32-C3 (default)
#   TAPDECK_CHIP=esp32s3 tools/idf.sh build           ESP32-S3 (esp32 = classic ESP32, esp32c6 / esp32c5 are untested; each chip has its own build tree and sdkconfig)
# (the activate script ends the shell when sourced from a script, so it runs inside bash -c, like NightStandNano's board.sh)
root=$(cd "$(dirname "$0")/.." && pwd)
out=${TAPDECK_OUT:-$HOME/.cache/tapdeck}; mkdir -p "$out"
chip=${TAPDECK_CHIP:-esp32c3}
case $chip in
    esp32c3) bld=build; cfg=sdkconfig ;;
    esp32s3|esp32|esp32c6|esp32c5) bld=build-$chip; cfg=sdkconfig-$chip ;;
    *) echo "unknown TAPDECK_CHIP '$chip' (esp32c3, esp32s3, esp32, esp32c6, esp32c5)" >&2; exit 2 ;;
esac
# export.sh sets up every installed toolchain; the activate script of the C3-only install is not enough for the Xtensa chips
ROOT="$root" OUT="$out" CHIP=$chip BLD=$bld CFG=$cfg bash -c '. "$HOME/.espressif/v6.1/esp-idf/export.sh" >/dev/null 2>&1; cd "$ROOT" && idf.py -B "$OUT/$BLD" -D IDF_TARGET=$CHIP -D SDKCONFIG="$OUT/$CFG" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.$CHIP" "$@"' bash "$@"
