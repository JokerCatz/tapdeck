# Config blob format, version 2

One fixed-size blob, **972 bytes**, little endian, no padding. Stored in NVS (namespace `tapdeck`, key `cfg`) and exchanged with the web
page. Source of truth: `main/config.h` (a `_Static_assert` pins the size). Any layout change bumps `version`.

| Offset | Size | Field |
|-------:|-----:|-------|
| 0 | 2 | `magic` = 0x4B54 |
| 2 | 1 | `version` = 2 (the web page migrates older saved files step by step, `MIGRATIONS` in `web/tapdeck.js`) |
| 3 | 1 | reserved (0) |
| 4 | 2 | `size` = 972 |
| 6 | 4 | `crc` = CRC32 (zlib/IEEE, init and xor-out 0xFFFFFFFF) of bytes 10..971 |
| 10 | 1 | `gamepad_mode`: 0 generic HID, 1 XInput. Committing a config with a different mode makes the board restart by itself |
| 11 | 3 | reserved |
| 14 | 17 | `device_name`: printable ASCII, NUL terminated, 1..16 chars. The advertised BLE name is this plus `-` and the last two MAC bytes (e.g. `tapdeck-2A32`) |
| 31 | 3 | reserved |
| 34 | 13 x 15 | pins, in pin-table order (index 0..12 = GPIO 0,1,2,3,4,5,6,7,8,9,10,20,21) |
| 229 | 5 x 39 x 3 | keymap, plane-major: `keymap[plane][source]`; planes 0..3 are layers A..D, plane 4 holds the Fn hotkeys |
| 814 | 13 x 10 | analog bindings, one per pin index |
| 944 | 28 | layout: `cols` u8, `rows` u8, then 13 x (`col` u8, `row` u8) per pin index; 0xFF/0xFF = not placed |

**Pin (15 bytes):** role u8 (0 unused, 1 button, 2 encoder A, 3 encoder B, 4 analog), pull u8 (0 none, 1 up, 2 down), invert u8
(button: active high; encoder A: reverse; analog: flip), debounce_ms u8 (0..50), peer u8 (encoder: pin index of the other half),
detent u8 (encoder A: transitions per detent 1, 2 or 4), name char[9] (8 chars + NUL).

**Source index:** `pin` = button, `13 + pin` = encoder CW (pin = the A pin), `26 + pin` = encoder CCW.

**Action (3 bytes):** type u8, param u16.

| type | meaning | param |
|-----:|---------|-------|
| 0 | none (blocks fall-through) | 0 |
| 1 | reserved (was transparent); rejected | - |
| 2 | keyboard key | `(modifier mask << 8) | usage`; usage <= 0xE7; modifier mask: 1 ctrl, 2 shift, 4 alt, 8 gui, +0x10 for the right-hand ones |
| 3 | mouse button | mask 1..0x1F (left, right, middle, back, forward) |
| 4 / 5 | wheel / horizontal wheel | signed step -127..127, not 0 |
| 6 | consumer control | usage 1..0x3FF (e.g. 0xE9 volume up) |
| 7 | gamepad button | 1..32 |
| 8 | gamepad hat | direction mask 1 up, 2 right, 4 down, 8 left |
| 9 | gamepad axis | `(axis << 8) | signed 8-bit deflection`; axis 0 LX, 1 LY, 2 RX, 3 RY, 4 LT, 5 RT |
| 10 | Fn key: while held, other keys use plane 4. Alone it does nothing. Valid on layers 0..3 only | 0 |
| 11 | go to layer | 0..3 |
| 12 | previous / next layer (wraps) | 0 previous, 1 next |

Layer rules: there is one current layer (starts at 0, changed by actions 11 and 12). Layers stand alone: an empty (none) key does nothing. While an Fn key is held (it is pressed on the current layer), every other key resolves in plane 4 instead; an empty hotkey does nothing. Release uses the action resolved at press time. Encoder sources are taps (press immediately followed by release); Fn on an encoder does nothing. Config **version 2** (size 972); version 1 files are not accepted.

**Analog (10 bytes):** target u8 (0 none, 1 gamepad axis), axis u8 (0..5), in_min u16, in_max u16, in_center u16, deadzone u16 (counts,
max 1000). Bipolar axes map min..center..max to -32768..0..32767; triggers map min..max to 0..32767.

**Layout (28 bytes):** the "hardware definition" drawn by the web page: a `cols` x `rows` grid (max 16 x 24; 0 x 0 = none) with a cell per
pin, blanks allowed, one pin per cell. An encoder is drawn at its A pin (its B pin stays unplaced). The firmware only stores it.
