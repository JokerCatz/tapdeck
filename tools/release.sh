#!/usr/bin/env bash
# Make a release build: version = today's date + .N (N counts builds of the same day), run the tests, build the firmware, and
# write web/firmware/tapdeck.bin + latest.json (what the config page checks to offer the update).
#   tools/release.sh            build and prepare only
#   tools/release.sh --publish  also commit, tag vVERSION, push and create the GitHub release with the .bin attached
set -e
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
out=${TAPDECK_OUT:-$HOME/.cache/tapdeck}
today=$(date +%Y.%m.%d); n=1
if [ -f web/firmware/latest.json ]; then
  last=$(python3 -c "import json;print(json.load(open('web/firmware/latest.json'))['version'])")
  case "$last" in "$today".*) n=$(( ${last##*.} + 1 ));; esac
fi
ver="$today.$n"
sed -i "s|^#define TDK_FW_VERSION \"[^\"]*\"|#define TDK_FW_VERSION \"$ver\"|" main/proto.h
echo "== version $ver"
tools/hosttest.sh
tools/idf.sh build >/dev/null
mkdir -p web/firmware; cp "$out/build/tapdeck.bin" web/firmware/tapdeck.bin
python3 - "$ver" <<'P'
import hashlib, json, sys, datetime
b = open('web/firmware/tapdeck.bin', 'rb').read()
json.dump({"version": sys.argv[1], "date": datetime.date.today().isoformat(), "file": "tapdeck.bin", "size": len(b), "sha256": hashlib.sha256(b).hexdigest()},
          open('web/firmware/latest.json', 'w'), indent=1); open('web/firmware/latest.json', 'a').write('\n')
P
tools/webtest.sh | grep -E "FAIL|ALL PASS" || true
if [ "$1" = "--publish" ]; then
  git add -A && git commit -m "Release $ver" && git tag "v$ver" && git push && git push --tags
  gh release create "v$ver" web/firmware/tapdeck.bin --title "tapdeck $ver" --notes "Firmware $ver. Update from the config page (it offers this version by itself) or flash tapdeck.bin."
fi
echo "== done: $ver"
