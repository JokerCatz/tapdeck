// SPDX-License-Identifier: MIT
// ESP32-C3 Super Mini pin table. This is the ONLY place that knows which GPIOs the board offers; the web page asks the firmware
// for it (capabilities as data), so the page never hardcodes C3.
#pragma once
#include <stdint.h>

#define TDK_NPINS 13

#define TDK_PINF_STRAP (1u << 0)  // strapping pin: a button pulling it low at power-up can break booting (GPIO2, 8, 9)
#define TDK_PINF_LED   (1u << 1)  // shares the onboard blue LED (GPIO8, active low)
#define TDK_PINF_BOOT  (1u << 2)  // onboard BOOT button (GPIO9); low at reset = ROM download mode

typedef struct {
    uint8_t gpio;
    int8_t adc_ch;   // ADC1 channel, -1 if the pin has no usable analog input
    uint8_t flags;
} tdk_pin_info_t;

extern const tdk_pin_info_t tdk_pin_info[TDK_NPINS];
