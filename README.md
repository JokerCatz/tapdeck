# tapdeck

A Bluetooth LE input device for **ESP32-C3, ESP32-S3 and classic ESP32** boards (4 MB flash, no screen, nothing else needed): any free GPIO of the chip can be a
button, a rotary encoder or an analog input, and the board shows up as a keyboard, mouse, media keys and gamepad at once.
Set it up from a web page over Bluetooth (VIA-style: four layers, a picture of your own hardware layout, live view of every pin, backup and restore).
Firmware written from scratch with ESP-IDF and NimBLE.

| Part | Where | State |
|------|-------|-------|
| Firmware: pins, mapping with layers, storage, BLE HID, config service | `main/` | working, tested on boards |
| Config page (Web Bluetooth) | `web/` (open `web/index.html?demo` for a pretend board) | written, tested with a simulated board; needs a first check in a real browser |
| BLE firmware update (with automatic rollback), XInput mode | `main/ota_hw.c`, `main/hid_state.c` | working; XInput not yet tried on Windows |
| Mobile-friendly, bilingual (English, 繁體中文) config page | `web/` | done in code, tested headless at 390 px; needs a pass on a real phone (docs/web-i18n.md) |

## What has actually been tested

Honest state, as of 2026-12-08:

| Hardware / software | State |
|---|---|
| ESP32-C3 Super Mini (2 boards, one used for the Bluetooth tests) | firmware runs; config read/write, OTA with rollback, live view and HID reports tested from a Linux PC (BlueZ + a Python client) |
| ESP32-S3 Super Mini (ESP32-S3FH4R2) | firmware runs; the same Bluetooth config test passes; the WS2812 on GPIO48 lights (LED test); HID, OTA and long-press features **not yet tried** on it |
| ESP32-WROVER board with a CP2104 (no BOOT button) | firmware runs; the same Bluetooth config test passes; HID, OTA and long-press features **not yet tried** on it |
| ESP32-WROOM mini D1 | pin scan only; firmware **not yet run** on it |
| A second ESP32-C3 board acting as a test host | used by the test rig (`tools/testcentral`) |
| Config page in Chrome with Web Bluetooth on a real device | **not yet tried**; only headless tests against a simulated board |
| Android / iOS / Windows / macOS as the paired computer | **not yet tried**; pairing and HID were only checked against Linux |
| XInput mode on Windows | **not yet tried** |
| Hardware test wizard (BOOT / LED finder) and board picker on a real board | only tested against the simulated board (`?demo&chip=s3`); the LED test op itself works on a C3 and an S3 |
| Other chips and boards (C6, C5, H2, other boards of the three chips) | **not supported yet**; board entries in `docs/boards` come from web research and are unverified except the boards listed above (`docs/multi-chip.md`) |

ESP8266 cannot work (it has no Bluetooth).

Docs: `docs/ROADMAP.md` (progress, future plans), `docs/tradeoffs.md` (why things are the way they are), `docs/protocol.md`,
`docs/config-format.md`, `docs/testing.md` (all the test layers, including a two-board rig).

## Build and flash
ESP-IDF v6.1 is expected to be installed. Build files go to `~/.cache/tapdeck`, not into the repository.

    tools/idf.sh build                              # ESP32-C3 (default)
    TAPDECK_CHIP=esp32s3 tools/idf.sh build         # or esp32
    tools/idf.sh -p /dev/serial/by-id/<board> flash
    tools/hosttest.sh        # unit tests on the PC, no hardware
    tools/webtest.sh         # config page tests (node + headless Chrome)
    tools/release.sh         # date-versioned release build (see docs/releasing.md)

Plug the board in **without** holding BOOT (holding it at power-up means "download mode"). The BOOT button is not a key: hold it 3 seconds and it types the address of the config page; hold it 10 seconds and the board returns to its defaults.
On a blank ESP32-S3 with native USB the first flash needs BOOT held while plugging in; after flashing, `esptool --after watchdog-reset` restarts it without unplugging. Later updates go over Bluetooth.

## Use
Pair the board with the computer or phone (it shows up as `tapdeck`), then open the config page and press Connect. Pairing first matters on Linux.
