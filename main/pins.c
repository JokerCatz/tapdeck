// SPDX-License-Identifier: MIT
#include "pins.h"

#define S TDK_PINF_STRAP
#define I TDK_PINF_INPUT_ONLY
#define R TDK_PINF_RISKY

#if TDK_CHIP == TDK_CHIP_ESP32C6
// Not tested on hardware. GPIO12/13 are USB D-/D+, GPIO24..30 are the SPI flash. GPIO16/17 (UART0) are free because the console is USB-Serial-JTAG.
// Strapping: GPIO4, 5, 8, 9, 15. ADC1 = GPIO0..6.
const tdk_pin_info_t tdk_pin_info[TDK_NPINS] = {
    { 0, 0, 0 }, { 1, 1, 0 }, { 2, 2, 0 }, { 3, 3, 0 }, { 4, 4, S }, { 5, 5, S }, { 6, 6, 0 }, { 7, -1, 0 }, { 8, -1, S }, { 9, -1, S }, { 10, -1, 0 }, { 11, -1, 0 },
    { 14, -1, 0 }, { 15, -1, S }, { 16, -1, 0 }, { 17, -1, 0 }, { 18, -1, 0 }, { 19, -1, 0 }, { 20, -1, 0 }, { 21, -1, 0 }, { 22, -1, 0 }, { 23, -1, 0 },
};
const tdk_chip_defaults_t tdk_chip_defaults = { 9, TDK_LED_WS2812, 8, 0 };   // ESP32-C6-DevKitC-1: BOOT on GPIO9, WS2812 on GPIO8
#elif TDK_CHIP == TDK_CHIP_ESP32C5
// Not tested on hardware (pin data from the datasheet). GPIO13/14 are USB D-/D+, GPIO16..22 are the SPI flash. Strapping: GPIO2, 7, 25, 26, 27, 28. ADC1 = GPIO1..6.
const tdk_pin_info_t tdk_pin_info[TDK_NPINS] = {
    { 0, -1, 0 }, { 1, 0, 0 }, { 2, 1, S }, { 3, 2, 0 }, { 4, 3, 0 }, { 5, 4, 0 }, { 6, 5, 0 }, { 7, -1, S }, { 8, -1, 0 }, { 9, -1, 0 }, { 10, -1, 0 }, { 11, -1, 0 }, { 12, -1, 0 },
    { 15, -1, 0 }, { 23, -1, 0 }, { 24, -1, 0 }, { 25, -1, S }, { 26, -1, S }, { 27, -1, S }, { 28, -1, S },
};
const tdk_chip_defaults_t tdk_chip_defaults = { 28, TDK_LED_WS2812, 27, 0 };   // ESP32-C5-DevKitC-1: BOOT on GPIO28, WS2812 on GPIO27
#elif TDK_CHIP == TDK_CHIP_ESP32S3
// GPIO19/20 are USB D-/D+ (the console is USB-Serial-JTAG), GPIO22..25 do not exist, GPIO26..37 are flash/PSRAM. ADC1 = GPIO1..10.
const tdk_pin_info_t tdk_pin_info[TDK_NPINS] = {
    { 0, -1, S }, { 1, 0, 0 }, { 2, 1, 0 }, { 3, 2, S }, { 4, 3, 0 }, { 5, 4, 0 }, { 6, 5, 0 }, { 7, 6, 0 }, { 8, 7, 0 }, { 9, 8, 0 }, { 10, 9, 0 },
    { 11, -1, 0 }, { 12, -1, 0 }, { 13, -1, 0 }, { 14, -1, 0 }, { 15, -1, 0 }, { 16, -1, 0 }, { 17, -1, 0 }, { 18, -1, 0 },
    { 21, -1, 0 },
    { 38, -1, 0 }, { 39, -1, 0 }, { 40, -1, 0 }, { 41, -1, 0 }, { 42, -1, 0 }, { 43, -1, 0 }, { 44, -1, 0 }, { 45, -1, S }, { 46, -1, S }, { 47, -1, 0 }, { 48, -1, 0 },
};
const tdk_chip_defaults_t tdk_chip_defaults = { 0, TDK_LED_NONE, 0xFF, 0 };
#elif TDK_CHIP == TDK_CHIP_ESP32
// GPIO1/3 are the console UART, GPIO6..11 are flash. GPIO16/17 are PSRAM on WROVER modules. GPIO34..39 are input only (no pull).
// ADC1 = GPIO36, 37, 38, 39, 32, 33, 34, 35 (channels 0..7). ADC2 is not used.
const tdk_pin_info_t tdk_pin_info[TDK_NPINS] = {
    { 0, -1, S }, { 2, -1, S }, { 4, -1, 0 }, { 5, -1, S }, { 12, -1, S }, { 13, -1, 0 }, { 14, -1, 0 }, { 15, -1, S },
    { 16, -1, R }, { 17, -1, R }, { 18, -1, 0 }, { 19, -1, 0 }, { 21, -1, 0 }, { 22, -1, 0 }, { 23, -1, 0 }, { 25, -1, 0 }, { 26, -1, 0 }, { 27, -1, 0 },
    { 32, 4, 0 }, { 33, 5, 0 }, { 34, 6, I }, { 35, 7, I }, { 36, 0, I }, { 39, 3, I },
};
const tdk_chip_defaults_t tdk_chip_defaults = { 0, TDK_LED_NONE, 0xFF, 0 };
#else
// GPIO18/19 are the USB D-/D+ pins, so they are not offered. GPIO20/21 are free because the console is USB-Serial-JTAG. ADC1 = GPIO0..4.
const tdk_pin_info_t tdk_pin_info[TDK_NPINS] = {
    { 0, 0, 0 }, { 1, 1, 0 }, { 2, 2, S }, { 3, 3, 0 }, { 4, 4, 0 }, { 5, -1, 0 }, { 6, -1, 0 }, { 7, -1, 0 },
    { 8, -1, S }, { 9, -1, S }, { 10, -1, 0 }, { 20, -1, 0 }, { 21, -1, 0 },
};
const tdk_chip_defaults_t tdk_chip_defaults = { 9, TDK_LED_GPIO, 8, 1 };   // ESP32-C3 Super Mini: BOOT on GPIO9, blue LED on GPIO8, active low
#endif

int tdk_pin_index(int gpio)
{
    for (int i = 0; i < TDK_NPINS; i++) if (tdk_pin_info[i].gpio == gpio) return i;
    return -1;
}
