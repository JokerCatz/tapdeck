// SPDX-License-Identifier: MIT
// The status LED: a plain GPIO LED or one WS2812, on a GPIO the config names; plus a timed test mode driven from the config page.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// (Re)configures the status LED from the config (type TDK_LED_*, gpio or 0xFF, flags as in the config). Releases the previous pin.
void tdk_led_config(uint8_t type, uint8_t gpio, uint8_t flags);
// The status pattern: a burst of n quick flashes every 10 s (n = layer + 1, or 5 in XInput mode), colour per layer on a WS2812.
void tdk_led_status(int64_t now_ms, int layer, int xinput);
// Event patterns (flags TDK_LEDF_*): after a layer change 1 long + (layer + 1) short flashes; one short flash when a key sends something.
void tdk_led_event_layer(int64_t now_ms, int layer);
void tdk_led_event_flash(int64_t now_ms);
// Slow blinks at power-up for host slots 2 and 3.
void tdk_led_blink(int times);
// Config-page test, runs for duration_ms then lets go of the pin and the status pattern resumes. mode 1: drive the GPIO to `level`
// (raw, no polarity). mode 2: one WS2812 on that GPIO shows (r, g, b) with colour order `order` (0 GRB, 1 RGB, 2 BRG, 3 RBG, 4 GBR, 5 BGR).
// mode 0 stops a running test. Returns 0, or -1 for bad arguments.
int tdk_led_test(uint8_t mode, uint8_t gpio, uint8_t level_or_order, uint8_t r, uint8_t g, uint8_t b, uint16_t duration_ms, int64_t now_ms);
void tdk_led_service(int64_t now_ms);   // call every loop: ends a finished test
bool tdk_led_testing(void);
