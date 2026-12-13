# Development, build and test status

For what tapdeck is and how to use it, see the [README](../README.md).

| Part | Where | State |
|------|-------|-------|
| Firmware: pins, key matrix, selector switch, mapping with layers, storage, BLE HID, config service | `main/` | working; tested on boards (see below) |
| Infrared: stored signals, RMT send with carrier, learning from a receiver (`main/ir.c`, protocol IR_*) | `main/ir.c`, `main/proto.c`, page Infrared tab | protocol and page tested on the PC and against a simulated board; **never run on hardware** |
| Config page (Web Bluetooth): Hardware, Pins, Layout, Infrared (when a pin is set), Keys, Device tabs | `web/` (open `web/index.html?demo` for a pretend board) | tested with a simulated board and headless Chrome; not yet in a real browser session |
| BLE firmware update (with automatic rollback), XInput mode | `main/ota_hw.c`, `main/hid_state.c` | working; XInput not yet tried on Windows |
| Page languages: English, 繁體中文, 简体中文 (dropdown) | `web/lang/` | tested headless at 390 px; not yet on a real phone (web-i18n.md) |

## What has actually been tested

Honest state, as of 2026-12-08:

| Hardware / software | State |
|---|---|
| ESP32-C3 Super Mini | firmware runs; config read/write (incl. a 2 x 2 matrix, no keys pressed), OTA with rollback, live view and HID reports tested from a Linux PC (BlueZ + a Python client) |
| ESP32-S3 Super Mini (ESP32-S3FH4R2) | earlier firmware ran and passed the config test, the WS2812 on GPIO48 lit; the current (matrix) firmware and HID, OTA, long press **not yet tried** |
| ESP32-WROVER board with a CP2104, ESP32-WROOM mini D1 | firmware runs, config test passes (incl. the 2 x 2 matrix); HID, OTA and long press **not yet tried** |
| **ESP32-C6, ESP32-C5** | **built only, never run**; pin tables come from datasheets and are unverified. The page says so when it sees one |
| Infrared send and learn, the selector switch, the LED patterns | **not yet tried**: needs an infrared LED (with a transistor), a VS1838B receiver, a switch. The RMT code is ported from IR Capsule, where send and receive work on an ESP32-C3. The page, the protocol and the config rules have tests; the firmware builds for all five chips |
| The electrical matrix scan with real switches | **not yet tried**; only simulated on the PC (`tools/test_matrix_wire.py` is a one-wire check) |
| Config page in Chrome with Web Bluetooth on a real device | **not yet tried**; only headless tests against a simulated board |
| Android / iOS / Windows / macOS as the paired computer | **not yet tried**; pairing and HID were only checked against Linux |
| XInput mode on Windows | **not yet tried** |
| Hardware test wizard (BOOT / LED finder) and board picker on a real board | only against the simulated board; the LED test op itself works on a C3 and an S3 |
| Other boards of the supported chips | `boards` comes from web research and is unverified except the boards above (`multi-chip.md`) |

ESP8266 cannot work (it has no Bluetooth).

Docs: `ROADMAP.md` (progress, future plans), `tradeoffs.md` (why things are the way they are), `protocol.md`,
`config-format.md`, `multi-chip.md`, `testing.md` (all the test layers, including a two-board rig), `releasing.md`, `web-i18n.md`.

## Build and flash
ESP-IDF v6.1 is expected to be installed. Build files go to `~/.cache/tapdeck`, not into the repository.

    tools/idf.sh build                              # ESP32-C3 (default)
    TAPDECK_CHIP=esp32s3 tools/idf.sh build         # or esp32, esp32c6, esp32c5
    tools/idf.sh -p /dev/serial/by-id/<board> flash
    tools/hosttest.sh        # unit tests on the PC, no hardware
    tools/webtest.sh         # config page tests (node + headless Chrome)
    tools/release.sh 0.1.1   # release build with that version (see docs/releasing.md)

Plug the board in **without** holding BOOT (holding it at power-up means "download mode"). The BOOT button is not a key: hold it 3 seconds and it types the address of the config page; hold it 10 seconds and the board returns to its defaults.
On a blank ESP32-S3 with native USB the first flash needs BOOT held while plugging in; after flashing, `esptool --after watchdog-reset` restarts it without unplugging. Later updates go over Bluetooth.

## Use
Pair the board with the computer or phone (it shows up as `tapdeck-XXXX`), then open the config page and press Connect. Pairing first matters on Linux.
