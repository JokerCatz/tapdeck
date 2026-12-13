#!/usr/bin/env bash
# Web page tests: codec + protocol client in node, then a scripted click-through of the page against the demo board in headless Chrome.
set -e
cd "$(dirname "$0")/../web"
out=${TAPDECK_OUT:-$HOME/.cache/tapdeck}; mkdir -p "$out"
gcc -I ../main ../test/dump_config.c ../main/config.c ../main/input_core.c ../main/pins.c -o "$out/dump_config" && "$out/dump_config" > "$out/fw_config.bin"   # a blob made by the firmware's own code
node test.mjs "$out/fw_config.bin"
node i18n.test.mjs
port=${PORT:-$(python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')}; python3 -m http.server "$port" >/dev/null 2>&1 & srv=$!; trap 'kill $srv' EXIT; sleep 1
google-chrome --headless=new --disable-gpu --no-sandbox --virtual-time-budget=200000 --dump-dom "http://localhost:$port/uitest.html" 2>/dev/null | sed -n '/<pre id="out">/,/<\/pre>/p' | sed 's/<[^>]*>//g'
