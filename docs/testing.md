# Testing tapdeck

Four layers, from cheapest to most real. Build output always goes to `~/.cache/tapdeck` (never into the repo).

## 1. PC unit tests (no hardware)
`tools/hosttest.sh` builds and runs the platform-independent code with ASan/UBSan: input scanning (debounce, encoder, analog),
config format and validation, layer/mapper logic, HID report snapshots and the report-map structure.

## 2. On-board self-test (one C3)
`TDK_SELFTEST=1 tools/idf.sh build`, flash, read the console (`tools/serial_log.py PORT 10`). The board drives its *own* pins
(open-drain loopback) to simulate a button, an encoder and an analog voltage, and exercises NVS (round trip, corrupt blob,
reset). Expect `SELFTEST ALL PASS`. The self-test leaves NVS empty.

## 3. A real host: the PC's BlueZ (what was done for the HID step)
Flash a demo build: `TDK_HIDDEMO=1 tools/idf.sh build` (add `TDK_LOWPOWER=1` for -24 dBm TX power when two boards sit next to each other; plays one fixed sequence of every report type every 6 s and prints each
report as `HIDRPT <id> <hex>`). Pair from the PC:

    bluetoothctl            # agent NoInputNoOutput, default-agent, scan on, pair <addr>, trust <addr>, connect <addr>

Then check that the kernel accepted the report map: `/sys/class/input/input*/name` lists `tapdeck Keyboard`, `tapdeck Mouse`
and `tapdeck` (the gamepad, plus a `js*` node); their `capabilities/{key,rel,abs}` files show the parsed buttons and axes.
**Remove the pairing afterwards (`bluetoothctl remove <addr>`): the demo build types keys, moves the wheel and presses volume up.**
(Reading `/dev/input/event*` needs the `input` group, which is why the report bytes are checked at the GATT level instead.)

## 3b. Config protocol conformance (PC with BlueZ + bleak)
`tools/test_config_ble.py <address> [--serial <port>]` runs the whole config protocol against a real board: INFO, config read/write,
chunk sizes, rejection of invalid or corrupt configs, the live monitor stream, and (with `--serial`) persistence over a reboot; it ends
by writing the original config back. One-time setup: `python3 -m venv ~/.cache/tapdeck/venv && ~/.cache/tapdeck/venv/bin/pip install bleak`.
**The board must be paired with the PC first** (the page needs the same on Linux): BlueZ connects the HID profile on every connection,
which needs encryption, so an unpaired board just hangs the connect. If BlueZ gets stuck ("In Progress") or the two sides disagree
about the bond, `bluetoothctl remove <addr>` and erase the board (`python -m esptool --port <port> erase-flash`, then flash again)
before pairing again. Remove the pairing when done.

## 3b2. Firmware update over BLE (PC with BlueZ + bleak)
`tools/test_ota_ble.py <address> --serial <port> --good good.bin --crash crash.bin`: refusals (no BEGIN, too big, early END), out-of-order
chunk answered with the offset to continue, a transfer abandoned by disconnecting, an image with one flipped byte (rejected, board keeps
running), the **rollback** (`crash.bin` is a build with `TDK_TESTCRASH=1` that aborts 3 s after start: the board must come back on the old
slot), and a good image that must boot from the other slot and stay there. The serial port is only used to read which slot the bootloader
loaded, and **reading it resets the board**: do not do that within 10 s of an update, because an unconfirmed new image is rolled back by any
reset (that is the rollback working). Takes about 2 minutes. Pair the board with the PC first; after every reboot BlueZ may need
`bluetoothctl remove <addr>` and a fresh pairing before it reconnects (the board keeps its bond and accepts that).

### XInput mode
Set `gamepad_mode` = 1 with the config page or `tools/tapdeck_client.py`-style code (byte 10 of the blob), build the DUT with `TDK_HIDDEMO=1`, and run the
test central with `TC_TARGET=<random address> TC_TARGET_RANDOM=1` (the DUT's static random address is its public one with the first byte
xor 0x5A and the last byte or 0xC0, the log prints it). You should see `TC RX id=1 len=16` reports: sticks at 0x8000, button/hat/trigger bytes
as in `hid_desc.h`. Pairing the board with BlueZ shows `Modalias usb:v045Ep0B13d0509`, and `/sys/class/input` gets a joystick with that id.

## 3c. Config page (`tools/webtest.sh`)
Runs `web/test.mjs` (config codec cross-checked against a blob made by the firmware's own C code, protocol client against an in-memory fake
board) and then `web/uitest.html`: a scripted click-through of the whole page against the built-in demo board, in headless Chrome.
What it cannot cover: the real Web Bluetooth transport (`connectBle` in `web/tapdeck.js`), because Chrome's device chooser needs a person.
Check that once by hand: pair the board, open the page over `https://` or `localhost`, Connect, change something, Apply.

## 4. Two C3 boards, no PC Bluetooth (`tools/testcentral`)
A second C3 runs a small BLE HID *host*: it connects to the device under test, pairs, reads the report map, subscribes to every
report and prints one line per event (`TC map ...`, `TC subscribed id=N`, `TC READY`, `TC RX id=N len=N hex=...`). Cheap boards,
no dependence on the PC's Bluetooth stack, same result on every machine.

    # 1. flash the DUT (demo build) and note the BLE address it logs ("advertising as ... address aa:bb:...")
    TDK_HIDDEMO=1 tools/idf.sh -p /dev/serial/by-id/<dut> flash
    # 2. build and flash the test central with that address
    TC_TARGET=aa:bb:cc:dd:ee:ff tools/idf_tc.sh set-target esp32c3
    TC_TARGET=aa:bb:cc:dd:ee:ff tools/idf_tc.sh -p /dev/serial/by-id/<central> flash
    # 3. watch the central's console
    tools/serial_log.py /dev/serial/by-id/<central> 25 "TC "

The central forgets its bonds on every boot, so each run pairs from scratch. `TC_TARGET` is compiled in (the DUT's BLE address is its
base MAC + 2).

**Status: validated** with two boards from the same vendor (MAC prefix 88:56:a6): the central finds the DUT at -28 dBm, pairs, reads the
217-byte report map, subscribes to all 4 reports and prints the demo's keyboard (shift+a), mouse, consumer (volume up) and gamepad
reports as expected. Run it once the DUT shows its address in the log (the central needs `TC_TARGET`).

**Lesson from the bring-up: a board with a weak or off-frequency radio looks exactly like a software bug.** With one board from another
vendor, the pair never heard each other, in either role and with both NimBLE and Bluedroid as the scanner, although the PC paired with
both and each board heard other devices. `tools/dtmtest` (below) showed zero packets in radio test mode too. Replacing that one board
with a board of the same vendor as the other fixed everything. If your rig hears nothing, swap one board before debugging code.

### Radio test (`tools/dtmtest`)
Direct Test Mode, no advertising or scanning: one board sends test packets on 2402/2440/2480 MHz, the other counts them.
`DTM_ROLE=tx|rx` picks the role at build time; flash one of each and read the `DTM rx ... packets=N` lines. 0 on every channel in both
directions means the pair cannot talk at the radio level. Note that this has no positive control of its own: it only proved useful in
combination with the advertising test above.

## Per chip
`tools/hosttest.sh` builds the pin-table and config-rule tests (`test/test_chips.c`) three times, for the C3, S3 and ESP32 tables. `tools/test_config_ble.py ADDRESS`
reads the chip from INFO and checks that chip's pin table, config size, BOOT / LED defaults and live frame, so the same command tests any of the three boards.
Build and flash another chip with `TAPDECK_CHIP=esp32s3 tools/idf.sh -p PORT build flash` (or `esp32`). On a native-USB S3 follow the flash with
`python -m esptool --port PORT --after watchdog-reset read-mac` if the board does not start by itself. Pairing sometimes needs a longer scan
(`bluetoothctl`: remove, scan on for ~9 s, pair, trust, connect) before the first connection attempt works.

## Key matrix
Host tests (`tools/hosttest.sh`): `test/test_input.c` simulates scans (debounce, two keys with diodes, one key without, ghosts ignored, validation), `test/test_config.c` covers matrix keys as sources, long presses, layout and the checks. `tools/test_config_ble.py` writes a 2 x 2 matrix to a real board and checks it is accepted, scanned (nothing pressed) and a numbering gap is refused. The electrical scan itself (`matrix_scan` in `main/input_hw.c`) needs real switches or jumper wires between a row and a column pin: not covered yet.

## Infrared, selector switch, LED patterns (config v7)
Host tests: `test/test_config.c` (`t_v7`: infrared pin and action rules, the switch role through the mapper, defaults; `t_led_pattern`: the blink timing), `test/test_proto.c` (`t_ir`: every IR_* operation against a fake store, bad arguments, the session ending stops a learn). Page tests: `web/test.mjs` (v6 to v7 migration, round trips, IR helpers, the IR protocol client against the simulated board, IR Capsule file import) and `web/uitest.html` (`infraredFlow`, `switchFlow`: pins, the Infrared tab, learning, saving, importing, the Send infrared action, the switch role).

`t_one_key` (config tests) covers the one-key-at-a-time mode: first key wins, the other key and its release are ignored, Fn refused; `oneKeyFlow` in `web/uitest.html` covers the page.

Not covered, needs hardware: the RMT carrier and timing of a sent signal (check with a phone camera on the infrared LED, then with a real appliance), learning from a real receiver (`ir_receive` in `main/ir.c` is the same approach as IR Capsule's, which works on an ESP32-C3), RMT channel use next to a WS2812 status LED (two transmit channels are needed on a C3 / C6 / C5), the selector switch pins and the LED patterns on a real LED. Suggested bench run: wire an infrared LED through a transistor to a pin and a VS1838B to another, write both pins, learn a button of a real remote, send it back and see if the appliance reacts.
