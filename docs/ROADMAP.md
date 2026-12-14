# tapdeck roadmap and TODOs

Testing: [testing.md](testing.md). Why things are the way they are: [tradeoffs.md](tradeoffs.md).

Target hardware: **ESP32-C3, ESP32-S3 and classic ESP32** (4 MB flash, USB powered, no screen), one firmware per chip ([multi-chip.md](multi-chip.md)); C6 and C5 build but are untested.

## Build order (progress)

| # | Step | State |
|---|------|-------|
| 1 | Pin table, input scan core (debounce, encoder, analog), host tests, on-board self-test | done |
| 2 | Mapping model: 4 layers, actions, NVS storage, analog mapping, factory reset ([config-format.md](config-format.md)) | done |
| 3 | BLE HID composite device: keyboard, mouse, consumer, gamepad (verified with the PC's BlueZ) | done |
| 4 | Config GATT service (always on, HID paused while a config session is active), [protocol.md](protocol.md) | done |
| 5 | Web page (GitHub Pages, `web/`): pin discovery and live view, layout grid, layers and key editor, analog calibration, backup/restore | done; simulated board only |
| 6 | BLE OTA: streamed transfer with loss recovery, automatic rollback; verified on a board incl. a crashing image | done |
| 7 | XInput mode (Xbox-style gamepad; verified over the air and with the Linux kernel, not on Windows) | done |
| 8 | Web page redesign: mobile-first, English / Traditional / Simplified Chinese | done in code; real-phone check pending |
| 9 | Multi-chip: C3, S3, ESP32 (pin tables per chip, BOOT / LED settings, WS2812, board catalog, wrong-chip OTA protection) | done; C6 / C5 built, untested |
| 10 | Key matrix up to 8 x 8 (config v6), step-by-step page (Hardware, Pins, Layout, Keys, Device) | done; electrical scan not tried with real switches |
| 11 | First release 0.1.0 | published; releases are meant to be rare |
| 13 | Release 0.2.0 (config v7: infrared, selector switch, LED patterns) | published |
| 14 | Config v8: "only one key at a time" for hardware that cannot tell simultaneous keys apart (no Fn then) | done in code and tests; not released yet |
| 12 | For boards that replace a remote control (config v7): send stored infrared signals (RMT carrier, learn from a receiver on the page, import IR Capsule files), selector switch to pick the layer, LED blink patterns for layer changes and key presses | done in code, host and page tests pass, all five chips build; **not tried on hardware** (no infrared LED, receiver or switch wired yet) |

## Future plans (NOT implemented, deliberately)

- **I2C IO expanders** (PCF8574, MCP23017, TCA9555 and similar): more buttons without a matrix, at the cost of two pins for the bus, an interrupt or polling scheme and an address setting. Room left: the button index space can grow (the matrix keys were added this way) and the pin table is data.
- Analog value turned into a button by a threshold (an analog-capable pin used as a plain digital button already works today).
- Key chords / combos, macros (one key sending several infrared signals or keys in turn), auto-repeat of keystrokes (tap / hold on a key and a repeating infrared signal exist already).
- Infrared: protocol-aware sending (NEC / RC5 from an address and command instead of raw timings), a second repeat style (the short NEC repeat frame), carrier measured while learning, inverted transmit polarity.
- Sleep for battery-powered remotes (not planned: a physical power switch is the intended answer).
- Analog bindings per layer (today analog bindings are global).
- More than 4 layers.
- ESP32-H2 and other chips; hardware tests of C6 / C5.
- Multiple saved profiles on one board (today one config per board, copied with backup / restore).
- Page: icons for warnings, an "update available" banner on every tab, real-browser and phone passes.
