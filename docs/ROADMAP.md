# tapdeck roadmap and TODOs

Testing: [testing.md](testing.md).

Target hardware: **ESP32-C3 Super Mini only** (4 MB flash, USB-C powered, no screen). See [tradeoffs.md](tradeoffs.md) for why other
chips and boards are out of scope.

## Build order (progress)

| # | Step | State |
|---|------|-------|
| 1 | Pin table, input scan core (debounce, encoder, analog), host tests, on-board self-test | done |
| 2 | Mapping model: 4 layers, actions, NVS storage, analog mapping, factory reset (see [config-format.md](config-format.md)) | done |
| 3 | BLE HID composite device: keyboard, mouse, consumer, gamepad (verified with the PC's BlueZ, see [testing.md](testing.md)) | done |
| 4 | Config GATT service (always on, HID paused while a config session is active), see [protocol.md](protocol.md) | done |
| 5 | Web page (GitHub Pages, `web/`): pin discovery and live view, layout grid, layers and key editor, analog calibration, backup/restore, name | done, simulated board only: needs a first check in a real browser |
| 6 | BLE OTA: streamed transfer with loss recovery, page upload, automatic rollback (see [protocol.md](protocol.md)); verified on a board incl. a crashing image | done |
| 7 | XInput mode (Xbox-style gamepad, own address, applied after restart; verified over the air and with the Linux kernel, not yet on Windows, see [tradeoffs.md](tradeoffs.md)) | done |
| 8 | Web page redesign (after features 6 and 7): mobile-first layout, English and Traditional Chinese (zh-TW); design reviewed with the Fable model | done in code (headless tests + screenshots at 390 px); real-phone check pending, see docs/web-i18n.md |

## Future plans (NOT implemented, deliberately)

- **Key matrix (rows x columns).** Wanted for pads with more keys than free GPIOs. Not implemented now. The 13 usable pins
  already cover buttons plus an encoder, and a matrix needs diodes and a scan with ghosting rules. Room left for it: pin roles are a
  per-pin enum (add ROW/COL roles), and the layer table is indexed by a *source id* (button pin, encoder CW, encoder CCW), so matrix
  keys would be new source ids appended after the existing ones with a format version bump.
- **I2C IO expanders** (PCF8574, MCP23017, TCA9555 and similar). Not implemented. They would give more buttons than the 13 GPIOs
  without a matrix, at the cost of two pins for the bus, an interrupt or polling scheme, and an address/chip setting in the config.
  Room left for it: a source id space that can grow (see the matrix item) and a pin table that is data. Until then, 13 pins is the limit.
- Analog value turned into a button by a threshold (an analog-capable pin used as a plain digital button already works today).
- Key chords/combos that switch layers (today a layer is switched by one held key, VIA style).
- Macros, tap/hold, auto-repeat, combos.
- Analog bindings per layer (today analog bindings are global).
- More than 4 layers.
- Other chips (S3, C6, S31 ...). See tradeoffs.md.
- Multiple saved profiles on one board (today: one config per board, copied between boards with the web backup/restore).
