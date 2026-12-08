# Classic ESP32 (ESP32-D0WD / WROOM-32 / WROVER) chip-level facts

## Strapping pins
- GPIO0, 2, 5, 12, 15 (Espressif datasheet; some community pages also list GPIO4 or 14, which is wrong/unconfirmed).
- GPIO0: LOW at reset = download mode (BOOT button). Has internal pull-up. Do not hold low at power-up.
- GPIO2: must be LOW/floating to enter download mode; ignored in normal boot. Safe for an LED.
- GPIO5: SDIO slave timing; default pull-up; low-impact for normal boot.
- GPIO12 (MTDI): level at reset selects flash voltage: HIGH = 1.8V, LOW/NC = 3.3V (internal pull-down). On 3.3V flash modules (WROOM-32/32E/32D) a HIGH here at reset browns out the flash -> boot loop / "invalid header". Keep low/open at reset (no external pull-up, no button to 3V3). eFuse `espefuse set_flash_voltage 3.3V` fixes it permanently (irreversible; wrong for 1.8V WROVER flash).
- GPIO15 (MTDO): HIGH (default pull-up) = normal boot log; LOW silences ROM boot log. Low-impact.
- All five behave as normal GPIOs after reset. Safest for buttons: avoid 0,2,12,15 at boot unless the circuit is idle-safe.

## Flash/PSRAM pins
- GPIO6-11 are wired to the module's SPI flash: unusable. (Esp-idf GPIO docs: "SPI0/1".) GPIO6-11 are exposed on DevKitC and 38-pin clones but must not be used; 30-pin boards do not expose them.
- GPIO16/17: PSRAM (WROVER) on WROVER/PSRAM modules; usable on WROOM-32. Espressif DevKitC guide states IO16/IO17 only available on WROOM/SOLO-1 boards. (Octal-PSRAM caveat is S3-only, not applicable.)
- GPIO20, 24, 28-31 do not exist on pads exposed; GPIO37/38 not exposed on these boards.

## Input-only
- GPIO34, 35, 36 (VP), 39 (VN) are input-only, with NO internal pull-up/pull-down (ESP-IDF GPIO docs). A pad needs an external pull resistor. (GPIO37/38 also input-only but not broken out.)

## ADC
- ADC1: ch0..7 = GPIO36, 37, 38, 39, 32, 33, 34, 35 (exposed: 32-36, 39).
- ADC2: ch0..9 = GPIO4, 0, 2, 15, 13, 12, 14, 27, 25, 26.
- ADC2 restriction: ESP-IDF/FAQ: ADC2 cannot be used while Wi-Fi driver is active (Wi-Fi has priority; reads can return ESP_ERR_TIMEOUT).
- Bluetooth/BLE: Espressif ESP FAQ explicitly answers "Does ESP32 support using ADC2 and Bluetooth simultaneously?" with "Yes". Also an Espressif engineer on esp32.com said BT does not use ADC2. A few community reports of odd ADC2 readings with BT exist but none confirmed as cause (confidence: medium-high that ADC2 works with BLE-only, no Wi-Fi). Verify on hardware if analog is needed; prefer ADC1 for analog sticks. ADC itself is non-linear and noisy; use calibration (attenuation 11 dB for 0-3.3V).
- Pads used as ADC2 digital inputs are unaffected anyway; the restriction only concerns analog reads.

## DAC
- DAC1 = GPIO25, DAC2 = GPIO26 (8-bit). Also ADC2 pins.

## Other
- Default UART0: GPIO1 (TX), GPIO3 (RX) to USB bridge; avoid or expect console noise/boot output on GPIO1.
- Touch: GPIO4,0,2,15,13,12,14,27,33,32.
- GPIO12-15 are also JTAG (MTDI/MTCK/MTMS/MTDO); free as GPIO unless debugging.

## BLE HID with NimBLE on classic ESP32
- Works. NimBLE-Arduino (h2zero) is supported on the original ESP32; lemmingDev ESP32-BLE-Gamepad (NimBLE, "Compatible with ESP32, ESP32-C3, ESP32-S3"), T-vK/otamachan ESP32-BLE-Keyboard (NimBLE option) and Mystfit ESP32-BLE-CompositeHID (gamepad+keyboard+mouse) run on classic ESP32. NimBLE uses much less RAM than Bluedroid. BLE only: hosts supporting only Classic HID will not see it. Classic ESP32 does not support BLE 5 coded-PHY/2M features (BT 4.2 only), irrelevant for HID.

## Sources
- https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/gpio.html
- https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/adc/index.html
- https://docs.espressif.com/projects/esp-faq/en/latest/software-framework/peripherals/adc.html
- https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/efuse.html
- https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html (via search; GPIO12 flash voltage)
- https://randomnerdtutorials.com/esp32-pinout-reference-gpios/ ; https://lastminuteengineers.com/esp32-pinout-reference/
- https://github.com/lemmingDev/ESP32-BLE-Gamepad ; https://github.com/Mystfit/ESP32-BLE-CompositeHID
