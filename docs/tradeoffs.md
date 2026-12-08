# Tradeoffs and deliberate limits

Decisions the owner already made; they are written down so they do not have to be asked again.

| Topic | Decision | Why / cost |
|-------|----------|-----------|
| Hardware | ESP32-C3 Super Mini only | Very cheap board; S3/S31 would be wasteful. The pin table (`main/pins.c`) is data, but there is no multi-chip abstraction, no `#ifdef` per chip. A port means rewriting that table, the partition table and `sdkconfig.defaults`. |
| Usable pins | 13: GPIO0-10, 20, 21 | GPIO18/19 are USB. GPIO2, 8, 9 are strapping pins: a button pulling one low during power-up can break booting. GPIO8 shares the blue LED, GPIO9 is the BOOT button. |
| More inputs | No key matrix, no I2C IO expanders (PCF8574, MCP23017, ...) | 13 GPIOs is the limit for now; both are listed as future plans in ROADMAP.md. |
| Analog | ADC1 only: GPIO0-4 (5 channels, 12 bit) | ADC2 is unreliable on the C3. 12 bit with noise: firmware smooths, the mapping has min/max/center/deadzone. |
| Bluetooth | BLE only | The C3 has no Classic Bluetooth, so HID is HID-over-GATT. |
| Browser | Web Bluetooth: desktop Chrome/Edge and Android Chrome | Safari/iOS do not support it. |
| Config channel | Always on, no pairing needed for the config service | The owner does not care about security here. HID itself still needs the host's pairing. OTA has an explicit start command and rollback so a bad upload cannot brick the board. |
| Linux hosts | Configuring needs the device paired first | BlueZ connects the HID profile on every connection and waits for pairing, so an unpaired device cannot be reached from a Linux browser either. Windows, Android and macOS were not tested yet. |
| Config vs HID | While a web config session is active, HID reports are paused | Simpler and safer than two live roles; the link to the host stays up. |
| Report map | One fixed composite descriptor per mode | Hosts cache it; changing it needs forget + re-pair. So config only changes the *mapping*, never which devices exist. |
| XInput | A second mode (config `gamepad_mode` 1), exclusive with the generic composite, applied after a restart. It is an Xbox Wireless Controller look-alike: the Xbox report layout, and **Microsoft's USB vendor/product id (045E:0B13)** in the Device Information service | Hosts decide "this is an Xbox controller" (and, on Windows, whether to use the XInput driver) from that id and the descriptor, so a plain own-id gamepad would not be XInput. Borrowing the id is common among hobby projects and the board says "tapdeck" everywhere else, but it is someone else's identifier: use it for your own pad, do not sell it. Owner decision 2026-12-08: borrowing is accepted. In this mode the board uses its own static random BLE address, so a host that knows the generic pad does not mix the two up (pair again; the old pairing stays valid for the other mode). Verified: report bytes over the air (test central) and that the Linux kernel makes a gamepad of it (045e:0b13, 6 axes, hat, 15 buttons). **Not verified on Windows** (no machine available): whether it then shows up in XInput games is untested. Rumble is accepted and ignored. Only gamepad actions work in this mode; gamepad buttons 1–11 map to A B X Y LB RB View Menu Xbox L3 R3. |
| Layers | 4, VIA-like: transparent falls through, MO / TG / TO | Data format reserves exactly this; more layers need a format version bump. |
| Analog bindings | Global, not per layer | Keeps the layer table small and the semantics simple. |
| Profiles | One config per board; backup and restore via a file | Copy a file to clone a board. Import does not overwrite the device name. |
| Config format | Fixed-size little-endian binary blob (version + CRC32) in NVS | Compact for BLE (one MTU-sized chunk at a time); the web page encodes and decodes it. Backup files are readable JSON produced by the page. |
| Encoder | Two virtual buttons (CW / CCW) that tap | Same mapping model as buttons; no encoder-specific actions. |
| Factory reset | Hold BOOT (GPIO9) 10 s after boot | Holding it *during* power-up or reset enters the ROM download mode instead. |
| Libraries | Own code for HID, GATT, OTA, input | The feature set is small; existing libraries are reference only. |
| Firmware update security | Updates are not signed. Writing to the config service needs an encrypted (paired) link, so a stranger cannot flash the board, but anyone who can pair with it can. | Pairing is "just works" (no PIN, the board has no display), so there is a short window for anyone nearby while you pair. A signed-image scheme needs secure boot or an app-level signature plus key handling: a lot of machinery for a hobby pad. Unplug and pair at home. |
| Updating needs 10 s of uptime | A new image that is reset (or unplugged) within 10 s of its first start is rolled back to the old one | That is the safety net: only an image that ran with Bluetooth up for 10 s is kept. Just wait before unplugging. |
