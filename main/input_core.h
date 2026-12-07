// SPDX-License-Identifier: MIT
// Platform-independent input scanning: button debounce, quadrature encoder decode, analog smoothing.
// Call tdk_input_tick() every 1 ms with the raw pin levels; no ESP-IDF dependency, so it is unit-tested on the PC (test/).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "pins.h"

enum { TDK_ROLE_UNUSED = 0, TDK_ROLE_BUTTON, TDK_ROLE_ENC_A, TDK_ROLE_ENC_B, TDK_ROLE_ANALOG, TDK_ROLE_COUNT };
enum { TDK_PULL_NONE = 0, TDK_PULL_UP, TDK_PULL_DOWN, TDK_PULL_COUNT };

#define TDK_NAME_LEN 8
#define TDK_DEBOUNCE_MAX 50
#define TDK_ANALOG_MAX 4095
#define TDK_ANALOG_HYST 4   // an ANALOG event is sent only when the smoothed value moved by at least this many counts

typedef struct {
    uint8_t role;         // TDK_ROLE_*
    uint8_t pull;         // TDK_PULL_*
    uint8_t invert;       // BUTTON: pressed = high | ENC_A: reverse direction | ANALOG: flip the axis | else ignored
    uint8_t debounce_ms;  // BUTTON only, 0..50 (0 acts as 1)
    uint8_t peer;         // ENC_A: pin index of its ENC_B; ENC_B: pin index of its ENC_A
    uint8_t detent;       // ENC_A only: quadrature transitions per detent (1, 2 or 4)
    char name[TDK_NAME_LEN + 1];
} tdk_pin_cfg_t;

typedef enum { TDK_EV_BTN_DOWN = 1, TDK_EV_BTN_UP, TDK_EV_ENC_CW, TDK_EV_ENC_CCW, TDK_EV_ANALOG } tdk_ev_type_t;

typedef struct {
    uint8_t type;   // tdk_ev_type_t
    uint8_t pin;    // pin index (encoder events carry the ENC_A pin)
    uint16_t value; // ANALOG: smoothed 0..4095
} tdk_ev_t;

typedef void (*tdk_ev_cb)(void *ctx, tdk_ev_t ev);

typedef struct {
    const tdk_pin_cfg_t *cfg;  // TDK_NPINS entries, must outlive the state
    uint32_t pressed;          // debounced button state, bit per pin index
    uint8_t cnt[TDK_NPINS];
    uint8_t enc_prev[TDK_NPINS];
    int8_t enc_acc[TDK_NPINS];
    uint8_t enc_init[TDK_NPINS];
    uint16_t ema[TDK_NPINS];   // smoothed analog, value * 16
    uint16_t last[TDK_NPINS];  // last reported analog value
    uint8_t an_init[TDK_NPINS];
} tdk_input_t;

void tdk_input_init(tdk_input_t *s, const tdk_pin_cfg_t *cfg);
// levels: bit i = raw level of pin index i (1 = high). adc: raw 12-bit reading per pin index, or NULL on ticks without a sample.
void tdk_input_tick(tdk_input_t *s, uint32_t levels, const uint16_t *adc, tdk_ev_cb cb, void *ctx);
uint16_t tdk_input_analog(const tdk_input_t *s, int pin);
// 0 if the config is usable, else -1 and a short reason in err.
int tdk_cfg_validate(const tdk_pin_cfg_t *cfg, char *err, size_t errlen);
