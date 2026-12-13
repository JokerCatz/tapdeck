# Config GATT protocol, version 1 (+ infrared operations 0x0F..0x18)

A vendor service that is always available (no pairing needed, no mode switch). The web page talks to it with Web Bluetooth.

| | UUID |
|--|--|
| Service | `7e4f0001-9b2a-4c3d-8e1f-746170646563` |
| CMD characteristic (write, write without response) | `7e4f0002-9b2a-4c3d-8e1f-746170646563` |
| EVT characteristic (notify) | `7e4f0003-9b2a-4c3d-8e1f-746170646563` |

Writing to CMD requires an encrypted (paired) link: the stack answers "insufficient encryption" otherwise, which makes phones and browsers start pairing by themselves. Enable notifications on EVT first. **While EVT notifications are enabled (a "config session"), the device pauses HID output** and
releases everything held; it resumes when the page unsubscribes or disconnects.

## Frames
Request (CMD): `op u8, seq u8, payload...` One request at a time; wait for the response before the next.
Response (EVT): `op|0x80, seq, status u8, data...` with the request's `seq`.
Live frame (EVT, unsolicited): `0x40, 0x00, ...` (see MONITOR).
All integers are little endian. A frame must fit in one notification: the page chooses chunk sizes <= MTU - 3 - 6.

Status: 0 ok, 1 bad request, 2 invalid config (data = message text), 3 storage error, 4 wrong state.

## Operations
| op | name | payload | response data |
|---:|------|---------|---------------|
| 0x01 | INFO | - | `proto u8 (=1), cfg_size u16, npins u8, nlayers u8, nsrc u8, mtu u16, fwlen u8, fw[fwlen], npins x (gpio u8, adc_ch i8, flags u8)`. flags: bit0 strapping, bit1 input only (no pull resistors), bit2 in use on some modules (e.g. PSRAM pins of a WROVER); then `ota_max u32` = size of the slot an update goes into (0 = updates unsupported), then `chip u16` (image-header chip id: 5 ESP32-C3, 9 ESP32-S3, 0 ESP32) and `nadc u8` (number of ADC1 channels = values in the live frame); older pages ignore the trailing fields. `npins` and `cfg_size` depend on the chip |
| 0x02 | READ | `offset u16, len u8` (len <= 200) | bytes of the current config blob (see config-format.md) |
| 0x03 | WRITE_BEGIN | `total u16` (must equal cfg_size) | - |
| 0x04 | WRITE_CHUNK | `offset u16, bytes...` (strictly sequential from 0) | - |
| 0x05 | WRITE_COMMIT | - | status 2 + message if the blob fails validation. On success it is stored in NVS and applied immediately (no reboot) |
| 0x06 | MONITOR | `mode u8 (0 off, 1 on), pull u8 (0 none, 1 up, 2 down)` | - |
| 0x07 | FACTORY_RESET | - | response, then the stored config is erased and the board reboots |
| 0x08 | REBOOT | - | response, then reboot |
| 0x09 | FORGET_HOSTS | - | removes all stored Bluetooth bonds |
| 0x0A | OTA_BEGIN | `size u32` | - ; starts a firmware update into the inactive app slot (status 1 if `size` is 0 or bigger than the slot, 3 if the flash cannot be opened) |
| 0x0B | OTA_CHUNK | `offset u32, bytes...` (<= 238 bytes) | `next u32` (the offset the board expects next). A chunk whose offset is not the expected one is **not written** and answered with status 4 and the same `next`; status 3 = flash error (the transfer is dropped) |
| 0x0C | OTA_END | - | status 4 + `next` if not all bytes arrived; status 2 if the image is rejected (header, chip, SHA-256 the build appended); otherwise ok, then the board restarts into the new image |
| 0x0D | OTA_ABORT | - | drops the transfer |
| 0x0E | LED_TEST | `mode u8, gpio u8, a u8, r u8, g u8, b u8, duration u16 ms` | Hardware test for the page's wizard. mode 0 stops a test; mode 1 drives the GPIO raw to level `a` (no polarity); mode 2 shows one WS2812 on that GPIO with colour `r g b` sent in colour order `a` (0 GRB, 1 RGB, ...). After `duration` (<= 10 s) the pin is let go (a WS2812 is blanked) and the normal status LED resumes. Status 1 for a GPIO the chip does not offer, one that is in use as a key in the stored config, an input-only pin (mode 1), or bad arguments |
| 0x0F | IR_META | `slot u8` (0..15, 0xFF = the learned draft) | `n u16` (entries, 0 = empty), `carrier u8` (kHz, 0 = none), `name[16]` (NUL padded) |
| 0x10 | IR_READ | `slot u8, first u16, count u8` (count <= 100, entries) | `count x u16` mark / space times in microseconds, starting with a mark. Status 1 past the end |
| 0x11 | IR_WRITE_BEGIN | `slot u8, n u16 (1..1200), carrier u8 (0 or 20..60), name[16]` (printable ASCII, NUL padded) | - |
| 0x12 | IR_WRITE_CHUNK | `first u16, values u16...` (strictly sequential) | - |
| 0x13 | IR_WRITE_COMMIT | - | status 4 if not all entries arrived; stores the signal in NVS (key `irN`), replacing the slot |
| 0x14 | IR_DELETE | `slot u8` | - |
| 0x15 | IR_SEND | `slot u8` (0xFF = the draft) | queues a send; status 4 for an empty slot. Needs the transmit pin in the stored config |
| 0x16 | IR_LEARN | `on u8` (1 listen for up to 20 s, 0 stop) | status 4 if the stored config has no receiver pin. The channel is opened only while listening; key presses during that time do not send |
| 0x17 | IR_POLL | - | `state u8` (0 idle, 1 listening, 2 got a signal = the draft, 3 gave up), `n u16`, `carrier u8` (38) |
| 0x18 | IR_SAVE | `slot u8 (0..15), name[16]` | copies the draft into the slot; status 4 if there is no draft |

INFO ends with `nir u8` (slots, 0 = no infrared support) and `irmax u16` (longest signal, 1200). The pins are in the config (`ir_tx_gpio`, `ir_rx_gpio`): write the config first, then learn. Closing the session stops a running learn.

## Firmware update (OTA)
The page sends the whole app image for the board's chip (`tapdeck-CHIP.bin`, not the bootloader). The firmware checks the chip id in the image header with the first block and refuses an image for another chip (OTA_CHUNK status 3); the page checks it too before sending with OTA_BEGIN, many OTA_CHUNKs, OTA_END. Chunks are
sent with *write without response* a few at a time (the page used a window of 6) and the board answers every one, so a transfer of 460 KB
takes about 10 s. If a chunk is lost the next ones are refused with the offset to continue from, and the page rewinds to it; a window with
no answer at all (nothing arrived) is resent from the last acknowledged offset. Leaving the session (closing the page, losing the link)
drops a half-finished transfer; the running firmware is never touched until OTA_END succeeded.

Rollback: the new image starts as "pending verify". After 10 s of running with Bluetooth up it confirms itself. If it crashes, hangs, or
is reset before that (including unplugging within 10 s), the bootloader goes back to the previous image on its own.
Not provided: signatures. Anyone who can pair with the board can flash it (see tradeoffs.md).

## MONITOR (hardware discovery)
With monitoring on, the firmware samples **all pins of the chip**, the BOOT and LED pins included (so the wizard can find them by pressing): pins without a role are inputs with the chosen pull (input-only pins have none), and the raw ADC value
is reported for every ADC1 pin whether or not the pin is an analog input (so the page can show both the digital level and the analog value of
one pin; an analog-capable pin works as a plain button too). Live frame, sent about every 50 ms and on every change:

`0x40, 0x00, levels u32, pressed u32, layers u8, adc[nadc] u16, matrix u64` (matrix: debounced matrix keys pressed, bit `row * 8 + column`)

`levels` bit i = raw level of pin index i (1 = high); `pressed` = debounced buttons by the current config; `layers` = bit n set for the current layer (n = 0..3), bit 4 set while Fn is held
bitmask; `adc[k]` = raw 12-bit value of ADC1 channel k (INFO gives each pin's channel). Monitoring stops when the session ends.
