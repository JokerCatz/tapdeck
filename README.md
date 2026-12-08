# tapdeck

**English** · [繁體中文](README.zh-TW.md) · [简体中文](README.zh-CN.md)

tapdeck turns a cheap ESP32 board into a **wireless (Bluetooth LE) keyboard, mouse, media-key remote and gamepad, all at once**. Wire buttons, a rotary
encoder, a joystick or potentiometer, or a whole key matrix to its pins, then decide what each one does from a web page on your phone or computer. No
programming, no cables after the first flash.

Typical uses: a macro pad, a volume knob, a streaming deck, a one-handed keyboard, a custom game controller, an accessibility switch.

## What it can do

- **Inputs:** any free pin can be a button, one half of a rotary encoder, or an analog input (joystick, slider). Or build a **key matrix** of up to 8 × 8 = 64 keys, with or without diodes.
- **Outputs:** keyboard keys (with modifiers), mouse buttons and wheel, media keys, gamepad buttons, hat and axes (or an Xbox-style pad), typing a stored text.
- **Four layers** plus an Fn key with its own hotkeys, a **long press** on any key that does something else, and a picture of your own layout so you see what you are editing.
- **Live view:** the page shows which pin or key is pressed right now, which also makes it a pin and matrix tester.
- **Backup and restore** of the whole setup, and **firmware updates over Bluetooth** (with automatic rollback if the new firmware does not start).
- **Three page languages:** English, 繁體中文, 简体中文.

## What you need

- An **ESP32-C3, ESP32-S3 or classic ESP32** board with 4 MB flash (an ESP32-C3 Super Mini costs a few dollars). ESP32-C6 and C5 images exist but are untested.
- Buttons or switches, and jumper wires. Nothing else.
- A computer or phone with Bluetooth and **Chrome or Edge** (desktop or Android) for the config page. Safari and iOS do not support Web Bluetooth.

## Quick start

1. **Flash the board once.** Download the factory image for your chip from the [releases page](https://github.com/JokerCatz/tapdeck/releases) (for example `tapdeck-esp32c3-factory-0.1.0.bin`) and write it to address 0:

       pip install esptool
       esptool --chip esp32c3 write-flash 0x0 tapdeck-esp32c3-factory-0.1.0.bin

   Plug the board in *without* holding BOOT. A blank ESP32-S3 with native USB needs BOOT held while plugging in, the first time only. Later updates go over Bluetooth.
2. **Pair it.** In your computer's or phone's Bluetooth settings, pair with `tapdeck-XXXX`. On Linux this step is required before the page can connect.
3. **Open the config page:** <https://jokercatz.github.io/tapdeck/> and press **Connect**. (Holding the board's BOOT button 3 to 10 seconds and letting go types this address for you.)
4. **Go through the tabs from left to right:**
   - **Hardware:** pick your board (or "Generic"), check the BOOT button and LED, or build a key matrix (see below).
   - **Pins:** press a button on the board: its pin lights up in the list. Give it a role (button, encoder, analog) and a name.
   - **Layout:** draw your pad as a grid so the next tab looks like it.
   - **Keys:** tap a key, choose what it does, on which layer. Press **Write to board** when done; changes take effect at once.
   - **Device:** name, backup and restore, firmware update, Xbox mode, language.

## Wiring

- **Button:** one side to a pin, the other to **GND**, then choose "to GND" in the Pins tab. No resistor needed.
- **Rotary encoder:** its two outer pins to two GPIOs, the middle one to GND; pick "Encoder" on one pin and the page pairs the other.
- **Joystick / potentiometer:** the wiper to a pin marked **ADC**, the ends to 3.3 V and GND.
- **Key matrix:** in the Hardware tab choose "Use a matrix", add the **row** pins and the **column** pins in order, and pick the diode direction (the striped end of each diode on the row side is "Column to row", the usual way). Without diodes only one key works at a time. Write to the board, then press every key: the grid lights up and ticks the ones you have seen.
- Avoid the pins marked **strap**: a switch holding one at the wrong level during power-up can stop the board from booting.

## The BOOT button

It is never a key. Hold it **3–10 seconds** and let go: the board types the config page address. Hold it **10 seconds**: factory reset (also available in the page).

## Honest status (version 0.1.0)

Tested on real boards: ESP32-C3 (most), ESP32-S3 and ESP32 (Bluetooth configuration only). **Not yet tried:** a real key matrix with switches, the page in a full Chrome session on a phone, Windows, macOS, Android and iOS as the host, Xbox mode on Windows. ESP32-C6 / C5 build but were never run. Details: [docs/development.md](docs/development.md).

## For developers

Build, tests, config format, protocol, design decisions: [docs/development.md](docs/development.md), [docs/ROADMAP.md](docs/ROADMAP.md), [docs/tradeoffs.md](docs/tradeoffs.md), [docs/protocol.md](docs/protocol.md), [docs/config-format.md](docs/config-format.md), [docs/testing.md](docs/testing.md), [docs/releasing.md](docs/releasing.md).
