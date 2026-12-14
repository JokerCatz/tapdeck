# Config blob format, version 8

One blob per chip, little endian, no padding. Stored in NVS (namespace `tapdeck`, key `cfg`) and exchanged with the web page. Source of truth:
`main/config.h`. Any layout change bumps `version`. The size depends on the number of usable GPIOs `N` of the chip (the pin table in
`main/pins.c`): **ESP32-C3 N = 13 → 3670 bytes, ESP32-S3 N = 31 → 5416 bytes, ESP32 N = 24 → 4737 bytes, ESP32-C6 N = 22 → 4543 bytes, ESP32-C5 N = 20 → 4349 bytes**. The firmware only accepts a blob made
for its own chip (`chip` field); the web page converts a backup of another chip by GPIO number when restoring (`convertConfig` in `web/tapdeck.js`).

**Buttons** are the `N` pins followed by the 64 keys of the key matrix: button index `N + row * 8 + column` (fixed stride 8, rows and columns 0..7). `NBTN = N + 64`.
`NSRC = 3 N + 64` sources per plane: `pin` = pin button, `N + pin` = encoder CW (pin = the A pin), `2N + pin` = encoder CCW, `3N + 8 * row + column` = matrix key.

| Offset | Size | Field |
|-------:|-----:|-------|
| 0 | 2 | `magic` = 0x4B54 |
| 2 | 1 | `version` = 8 (the web page migrates older saved files step by step, `MIGRATIONS` in `web/tapdeck.js`; versions up to 4 were ESP32-C3 only) |
| 3 | 1 | `chip`: image-header chip id of the firmware that wrote it (5 ESP32-C3, 9 ESP32-S3, 0 ESP32) |
| 4 | 2 | `size` of the whole blob |
| 6 | 4 | `crc` = CRC32 (zlib/IEEE, init and xor-out 0xFFFFFFFF) of bytes 10..size-1 |
| 10 | 1 | `gamepad_mode`: 0 generic HID, 1 XInput. Committing a config with a different mode makes the board restart by itself |
| 11 | 1 | `boot_gpio`: GPIO of the BOOT button, 0xFF = none. **Never a key**: held 3..10 s and released it types the config page address, held 10 s it resets the board to defaults. 0xFF disables both |
| 12 | 1 | `led_type`: 0 none, 1 plain LED, 2 one WS2812 |
| 13 | 1 | `led_gpio`: 0xFF = none |
| 14 | 17 | `device_name`: printable ASCII, NUL terminated, 1..16 chars. The advertised BLE name is this plus `-` and the last two MAC bytes (e.g. `tapdeck-2A32`) |
| 31 | 1 | `led_flags`: bit 0 a plain LED lights when the pin is LOW; bits 1..3 WS2812 colour order (0 GRB, 1 RGB, 2 BRG, 3 RBG, 4 GBR, 5 BGR; the order the colours go over the wire); bit 4 after a layer change flash 1 long + (layer + 1) short; bit 5 one short flash when a key sends something; bit 6 no periodic layer burst every 10 s; bit 7 must be 0. A fresh config has bits 4, 5, 6 set |
| 32 | 2 | `board_id`: which board of the page's catalog was picked (FNV-1a of its id, 0 = generic). Informational: the page uses it to hide the pins the board does not have |
| 34 | 1 | `mx_mode`: 0 rows driven, columns read (diodes with the cathode on the row side, QMK COL2ROW); 1 columns driven, rows read (ROW2COL); 2 no diodes (rows driven, one key at a time) |
| 35 | 1 | `mx_debounce`: matrix debounce in ms, 1..50 (default 5) |
| 36 | 1 | `ir_tx_gpio`: GPIO that drives the infrared LED (high = LED on, usually through a transistor), 0xFF = none. The action "send infrared" needs it |
| 37 | 1 | `ir_rx_gpio`: GPIO of an infrared receiver (VS1838B type, low while it sees light), used only to learn signals, 0xFF = none |
| 38 | N x 15 | pins, in pin-table order of the chip (the table is sent in INFO) |
| 38 + 15N | 5 x NSRC x 3 | keymap, plane-major: `keymap[plane][source]`; planes 0..3 are layers A..D, plane 4 holds the Fn hotkeys |
| after keymap | N x 10 | analog bindings, one per pin index |
| after analog | 2 + 2 NBTN | layout: `cols` u8, `rows` u8, then NBTN x (`col` u8, `row` u8) per button index; 0xFF/0xFF = not placed |
| after layout | 2 x 128 | text slots for action 13: printable ASCII (0x20..0x7E), NUL terminated, zero padded, up to 127 characters. Slot 0 defaults to `https://jokercatz.github.io/tapdeck/` |
| after text | 5 x NBTN x 3 | long-press actions, plane-major, one per button index (`hold[plane][button]`, actions as below; none = no long press). Only for buttons: pins with the button role and matrix keys inside the matrix |
| after hold | NBTN | long-press time per button index, units of 10 ms, 5..255 (default 25 = 250 ms) |
| after that | N x 9 | analog extras per pin: `rate` u16 (units per second at full push, 1..2000), `curve` u8 (0 linear, 1 soft), `neg` action (3 bytes), `pos` action (3 bytes) |
| last byte | 1 | `input_flags`: bit 0 only one key at a time (see below); other bits must be 0 |

(ESP32-C3 offsets: pins 38, keymap 233, analog 1778, layout 1908, text 2064, hold 2320, long-press time 3475, analog extras 3552, size 3670; the last byte is `input_flags`.)

**Validation (firmware and page):** matrix: row and column positions (`peer` of a role 5 / 6 pin) each used once and numbered 0..n-1 without gaps, at most 8 rows and 8 columns, rows and columns both present or both absent, `mx_mode` <= 2, `mx_debounce` 1..50, a driven line cannot be on an input-only pin; matrix keys outside the matrix have no action, long press or layout cell; the BOOT and LED GPIOs cannot have a role (they are not keys); a pin without internal pull resistors (classic ESP32
GPIO34..39) must have pull 0; an LED cannot sit on such a pin; `led_flags` colour order <= 5 and bit 7 clear; infrared pins: a pin the chip offers, not the BOOT or LED pin, not a key, transmit and receive different, transmit not on an input-only pin; an infrared action (also as a long press) needs a transmit pin; selector switch positions (role 7, `peer` = layer 1..3) each layer once.

**Pin (15 bytes):** role u8 (0 unused, 1 button, 2 encoder A, 3 encoder B, 4 analog, 5 matrix row, 6 matrix column, 7 selector switch position), pull u8 (0 none, 1 up, 2 down), invert u8
(button and switch: active high; encoder A: reverse; analog: flip), debounce_ms u8 (0..50), peer u8 (encoder: pin index of the other half; matrix row / column: its number 0..7; switch: the layer it selects, 1..3 = layers B, C, D),
detent u8 (encoder A: transitions per detent 1, 2 or 4), name char[9] (8 chars + NUL).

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
| 14 | switch host | host slot 0..2, only in plane 4. Stores the slot and restarts; slot n advertises with its own address (public MAC for slot 0 in generic mode, a derived random one otherwise) and the name gets ` 2` / ` 3` appended |
| 15 | send infrared | `slot | (repeat << 8)`: slot 0..15 of the stored signals (kept in NVS apart from this blob, see protocol.md IR_*), repeat 0 = send once on press, else 5..100 = send again every `repeat` x 10 ms while the key is held. Needs `ir_tx_gpio`. A key release stops the repeat; a signal that is empty is skipped |
| 13 | type text | text slot 0..1. Only valid in plane 4 (Fn hotkeys). The board presses and releases the keys of the text one after another (US layout, about 40 ms per character); XInput mode ignores it. A new press while typing is ignored or restarts it, a config session stops it |

Layer rules: there is one current layer (starts at 0, changed by actions 11 and 12). Layers stand alone: an empty (none) key does nothing. While an Fn key is held (it is pressed on the current layer), every other key resolves in plane 4 instead; an empty hotkey does nothing. Release uses the action resolved at press time. Encoder sources are taps (press immediately followed by release); Fn on an encoder does nothing. Config **version 2** (size 972); version 1 files are not accepted.

**Analog (10 bytes):** target u8 (0 none, 1 gamepad axis), axis u8 (0..5), in_min u16, in_max u16, in_center u16, deadzone u16 (counts,
max 1000). Bipolar axes map min..center..max to -32768..0..32767; triggers map min..max to 0..32767.

**Key matrix:** the firmware scans one line set at a time: every driven line idles as high-Z, is pulled low (never high) for ~10 µs while the read lines (internal pull-up) are sampled, then goes back to high-Z. A key is closed when a read line is low. With diodes, any number of keys can be down; without diodes (mode 2) a scan with more than one key closed can only release keys, so held keys stay and new presses are ignored. Keys are debounced like buttons (`mx_debounce`). Changing the matrix applies at once on commit (no restart); the web page shows it as scanning only after it is written.

**Layout (2 + 2 NBTN bytes):** the "hardware definition" drawn by the web page: a `cols` x `rows` grid (max 16 x 24; 0 x 0 = none) with a cell per
pin, blanks allowed, one pin per cell. An encoder is drawn at its A pin (its B pin stays unplaced). The firmware only stores it.

**Analog targets** (`analog.target`): 0 none, 1 gamepad axis, 2 mouse X, 3 mouse Y, 4 wheel, 5 horizontal wheel, 6 two keys. The calibration (min, center, max, dead zone) and the pin's invert flag apply to all of them. Mouse and wheel targets add `rate x deflection` per second (fractions are carried over, so a light push still moves), generic mode only. Two keys: `neg` / `pos` (key, mouse button, media key, gamepad button or hat only) are held while the stick is pushed past 60% to that side and let go under 40%.

**Long press:** when a button has a long-press action in the plane that applies (the current layer, or plane 4 while Fn is held), pressing it only starts a wait. Released before the time: the normal action is pressed and released at once. Held for the time: the long-press action starts and is released with the key. If another key is pressed during the wait, it settles at once: as a long press when the long-press action is Fn, go-to-layer or modifiers only, otherwise as a quick press. Encoder turns have no long press.

**Safety net:** holding BOOT (GPIO9) for 3..10 s and letting go types the config page address, whatever the config says (10 s still means factory reset).

**Selector switch (role 7):** a debounced input like a button (`pull`, `invert`, `debounce_ms`). While it is active the board is on layer `peer` (1..3); with none active it is on layer 0 (A). Several positions at once: the highest layer wins. It has no keymap entry and is not drawn in the layout. A key's "go to layer" action still works; the last change wins.

**One key at a time (`input_flags` bit 0):** for hardware that cannot tell simultaneous keys apart (a remote's matrix without diodes, an unknown board). The first button or matrix key pressed owns the output; every other button is ignored until it is released, and so is its release (a key still held when the owner lets go does not start late). Encoders, analog inputs and selector switch positions are not affected. An Fn action (keymap or long press) is refused with this flag, since Fn needs a second key. Off by default.

**Status LED patterns:** after a layer change `1 long (400 ms) + (layer + 1) short (100 ms)` flashes (bit 4); one 80 ms flash when a key sends something, e.g. a keystroke or an infrared signal (bit 5); a flash never interrupts the layer pattern.
