# tapdeck

A Bluetooth LE input device for the **ESP32-C3 Super Mini** (4 MB flash, no screen, nothing else needed): any of its 13 free GPIOs can be a
button, a rotary encoder or an analog input, and the board shows up as a keyboard, mouse, media keys and gamepad at once.
Set it up from a web page over Bluetooth (VIA-style: four layers, a picture of your own hardware layout, live view of every pin, backup and restore).
Firmware written from scratch with ESP-IDF and NimBLE.

| Part | Where | State |
|------|-------|-------|
| Firmware: pins, mapping with layers, storage, BLE HID, config service | `main/` | working, tested on boards |
| Config page (Web Bluetooth) | `web/` (open `web/index.html?demo` for a pretend board) | written, tested with a simulated board; needs a first check in a real browser |
| BLE firmware update (with automatic rollback), XInput mode | `main/ota_hw.c`, `main/hid_state.c` | working; XInput not yet tried on Windows |
| Mobile-friendly, bilingual (English, 繁體中文) config page | `web/` | done in code, tested headless at 390 px; needs a pass on a real phone (docs/web-i18n.md) |

Docs: `docs/ROADMAP.md` (progress, future plans), `docs/tradeoffs.md` (why things are the way they are), `docs/protocol.md`,
`docs/config-format.md`, `docs/testing.md` (all the test layers, including a two-board rig).

## Build and flash
ESP-IDF v6.1 is expected to be installed. Build files go to `~/.cache/tapdeck`, not into the repository.

    tools/idf.sh build
    tools/idf.sh -p /dev/serial/by-id/<board> flash
    tools/hosttest.sh        # unit tests on the PC, no hardware
    tools/webtest.sh         # config page tests (node + headless Chrome)
    tools/release.sh         # date-versioned release build (see docs/releasing.md)

Plug the board in **without** holding BOOT (holding it at power-up means "download mode"). BOOT works as a button after start-up.

## Use
Pair the board with the computer or phone (it shows up as `tapdeck`), then open the config page and press Connect. Pairing first matters on Linux.
