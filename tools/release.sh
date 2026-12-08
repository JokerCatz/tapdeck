#!/usr/bin/env bash
# Make a release build: version = today's date + .N (N counts builds of the same day), run the tests, build the firmware for every chip, and
# write web/firmware/tapdeck-<chip>.bin + latest.json (what the config page checks to offer the update).
#   tools/release.sh            build and prepare only
#   tools/release.sh --publish  also commit, tag vVERSION, push and create the GitHub release (update images + one factory image per chip)
# Chips: esp32c3, esp32s3, esp32, plus esp32c6 and esp32c5 (built, never run on hardware; see docs/multi-chip.md). Needs ESP-IDF with every toolchain installed.
set -e
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
out=${TAPDECK_OUT:-$HOME/.cache/tapdeck}
chips="esp32c3 esp32s3 esp32 esp32c6 esp32c5"   # the last two are built but untested
# Version: given as the first argument (tools/release.sh 1 --publish), otherwise today's date + .N (N counts builds of the same day).
case "$1" in --*|"") today=$(date +%Y.%m.%d); n=1
  if [ -f web/firmware/latest.json ]; then
    last=$(python3 -c "import json;print(json.load(open('web/firmware/latest.json'))['version'])")
    case "$last" in "$today".*) n=$(( ${last##*.} + 1 ));; esac
  fi
  ver="$today.$n";;
  *) ver="$1"; shift;;
esac
sed -i "s|^#define TDK_FW_VERSION \"[^\"]*\"|#define TDK_FW_VERSION \"$ver\"|" main/proto.h
echo "== version $ver"
node tools/mkboards.mjs
tools/hosttest.sh
mkdir -p web/firmware "$out/release"; rm -f web/firmware/*.bin
for c in $chips; do
  echo "== building $c"
  case $c in esp32c3) bld=build ;; *) bld=build-$c ;; esac
  TAPDECK_CHIP=$c tools/idf.sh build >/dev/null
  cp "$out/$bld/tapdeck.bin" "web/firmware/tapdeck-$c.bin"
  TAPDECK_CHIP=$c tools/idf.sh merge-bin -o "$out/release/tapdeck-$c-factory-$ver.bin" >/dev/null   # whole flash image for a blank board: flash it at address 0
done
python3 - "$ver" $chips <<'P'
import hashlib, json, sys, datetime
ver, chips = sys.argv[1], sys.argv[2:]
images = {}
for c in chips:
    b = open(f'web/firmware/tapdeck-{c}.bin', 'rb').read()
    images[c] = {"file": f"tapdeck-{c}.bin", "size": len(b), "sha256": hashlib.sha256(b).hexdigest()}
json.dump({"version": ver, "date": datetime.date.today().isoformat(), "images": images}, open('web/firmware/latest.json', 'w'), indent=1)
open('web/firmware/latest.json', 'a').write('\n')
P
tools/webtest.sh | grep -E "FAIL|ALL PASS" || true
if [ "$1" = "--publish" ]; then
  git add -A && git commit -m "Release $ver" && git tag "v$ver" && git push && git push --tags
  gh release create "v$ver" web/firmware/tapdeck-*.bin "$out"/release/tapdeck-*-factory-"$ver".bin --title "tapdeck $ver" \
    --notes "Firmware $ver for ESP32-C3, ESP32-S3 and ESP32 (tested) and ESP32-C6 and ESP32-C5 (built, never run on hardware). Update from the config page (it offers this version by itself). tapdeck-CHIP.bin is the update image; tapdeck-CHIP-factory-$ver.bin is a whole flash image for a blank board (esptool write-flash 0x0 FILE)."
fi
echo "== done: $ver"
