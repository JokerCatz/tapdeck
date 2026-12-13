#!/usr/bin/env bash
# Build and run the PC unit tests (no ESP-IDF needed). Output goes to ~/.cache/tapdeck/host.
set -e
root=$(cd "$(dirname "$0")/.." && pwd); out=${TAPDECK_OUT:-$HOME/.cache/tapdeck}/host; mkdir -p "$out"
cc="gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g"
src="$root/main/input_core.c $root/main/pins.c $root/main/config.c $root/main/mapper.c $root/main/typer.c $root/main/analog_out.c $root/main/led_pattern.c"
$cc -o "$out/test_input" "$root/test/test_input.c" "$root/main/input_core.c" "$root/main/pins.c"
$cc -o "$out/test_config" "$root/test/test_config.c" $src
$cc -o "$out/test_hid" "$root/test/test_hid.c" "$root/main/hid_state.c" "$root/main/config.c" "$root/main/input_core.c" "$root/main/pins.c"
$cc -o "$out/test_proto" "$root/test/test_proto.c" "$root/main/proto.c" "$root/main/config.c" "$root/main/input_core.c" "$root/main/pins.c"
for chip in C3 S3 ESP32 C6 C5; do   # the pin tables and chip-dependent rules, once per chip
    $cc -DTDK_HOST_$chip -o "$out/test_chips_$chip" "$root/test/test_chips.c" "$root/main/config.c" "$root/main/input_core.c" "$root/main/pins.c"
done
"$out/test_input"
"$out/test_chips_C3"
"$out/test_chips_S3"
"$out/test_chips_ESP32"
"$out/test_chips_C6"
"$out/test_chips_C5"
"$out/test_config"
"$out/test_hid"
"$out/test_proto"
