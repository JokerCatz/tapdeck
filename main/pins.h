// SPDX-License-Identifier: MIT
// Per-chip pin table: every GPIO the firmware may use as an input on this chip (one table per target, chosen by the build target).
// This is the ONLY place that knows what the chip offers; the web page asks the firmware for it (capabilities as data) and a "board"
// is only a mask over this table on the page side. Which GPIO is the BOOT button or the status LED is configuration, not a constant.
#pragma once
#include <stdint.h>

// Chip ids = the chip_id field of the app image header (esp_app_format.h), so the web page can match an image to a board.
#define TDK_CHIP_ESP32   0x0000
#define TDK_CHIP_ESP32S3 0x0009
#define TDK_CHIP_ESP32C3 0x0005
#define TDK_CHIP_ESP32C6 0x000D   // C6 and C5: built, never run on hardware (docs/multi-chip.md)
#define TDK_CHIP_ESP32C5 0x0017

#if defined(CONFIG_IDF_TARGET_ESP32C6) || defined(TDK_HOST_C6)
#define TDK_CHIP TDK_CHIP_ESP32C6
#define TDK_NPINS 22
#define TDK_NADC 7           // ADC1 channels 0..6 = GPIO0..6
#elif defined(CONFIG_IDF_TARGET_ESP32C5) || defined(TDK_HOST_C5)
#define TDK_CHIP TDK_CHIP_ESP32C5
#define TDK_NPINS 20
#define TDK_NADC 6           // ADC1 channels 0..5 = GPIO1..6
#elif defined(CONFIG_IDF_TARGET_ESP32S3) || defined(TDK_HOST_S3)
#define TDK_CHIP TDK_CHIP_ESP32S3
#define TDK_NPINS 31
#define TDK_NADC 10          // ADC1 channels 0..9 = GPIO1..10
#elif defined(CONFIG_IDF_TARGET_ESP32) || defined(TDK_HOST_ESP32)
#define TDK_CHIP TDK_CHIP_ESP32
#define TDK_NPINS 24
#define TDK_NADC 8           // ADC1 channels 0..7 = GPIO36, 37, 38, 39, 32, 33, 34, 35
#else
#define TDK_CHIP TDK_CHIP_ESP32C3
#define TDK_NPINS 13
#define TDK_NADC 5           // ADC1 channels 0..4 = GPIO0..4
#endif

#define TDK_PINF_STRAP      (1u << 0)  // strapping pin: a button pulling it the wrong way at power-up can break booting
#define TDK_PINF_INPUT_ONLY (1u << 1)  // input only, and no internal pull-up/pull-down (classic ESP32 GPIO34..39)
#define TDK_PINF_RISKY      (1u << 2)  // in use on some modules (PSRAM on WROVER: GPIO16/17); the page warns, the board mask decides

typedef struct {
    uint8_t gpio;
    int8_t adc_ch;   // ADC1 channel (= ADC slot in the live frame), -1 if the pin has no usable analog input
    uint8_t flags;
} tdk_pin_info_t;

extern const tdk_pin_info_t tdk_pin_info[TDK_NPINS];

// What the config says for a fresh board of this chip (the page's board picker replaces these).
#define TDK_LED_NONE   0
#define TDK_LED_GPIO   1   // plain LED
#define TDK_LED_WS2812 2   // one addressable RGB LED
typedef struct { uint8_t boot_gpio, led_type, led_gpio, led_flags; } tdk_chip_defaults_t;   // 0xFF = none; led_flags: bit0 active low, bits 1..3 colour order for WS2812
extern const tdk_chip_defaults_t tdk_chip_defaults;
int tdk_pin_index(int gpio);   // index in tdk_pin_info, or -1
