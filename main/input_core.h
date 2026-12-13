// SPDX-License-Identifier: MIT
// Platform-independent input scanning: button debounce, quadrature encoder decode, analog smoothing.
// Call tdk_input_tick() every 1 ms with the raw pin levels; no ESP-IDF dependency, so it is unit-tested on the PC (test/).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "pins.h"

enum { TDK_ROLE_UNUSED = 0, TDK_ROLE_BUTTON, TDK_ROLE_ENC_A, TDK_ROLE_ENC_B, TDK_ROLE_ANALOG, TDK_ROLE_MROW, TDK_ROLE_MCOL, TDK_ROLE_SWITCH, TDK_ROLE_COUNT };
// TDK_ROLE_SWITCH: a selector switch position. Debounced like a button (active = low with a pull-up, or high with `invert`); while it is active the
// board is on layer `peer` (1..3, each used once). Nothing active = layer 0 (the first layer). It is not a key: it has no keymap entry.

// Key matrix: up to 8 rows x 8 columns, each crossing is a virtual button (button index TDK_NPINS + row * 8 + column). MROW / MCOL pins carry their
// position in `peer` (0-based, each number once). Modes: rows driven low one at a time and columns read (diodes pointing to the row), columns
// driven and rows read (diodes pointing to the column), or no diodes (rows driven, only one key at a time). Never driven high: a pin is low or high-Z.
#define TDK_MX_MAX 8
#define TDK_NMKEY (TDK_MX_MAX * TDK_MX_MAX)
#define TDK_NBTN (TDK_NPINS + TDK_NMKEY)   // button index space: the pins, then the matrix keys
enum { TDK_MX_ROWS_DRIVEN = 0, TDK_MX_COLS_DRIVEN, TDK_MX_NODIODE, TDK_MX_MODES };
enum { TDK_PULL_NONE = 0, TDK_PULL_UP, TDK_PULL_DOWN, TDK_PULL_COUNT };

#define TDK_NAME_LEN 8
#define TDK_DEBOUNCE_MAX 50
#define TDK_ANALOG_MAX 4095
#define TDK_ANALOG_HYST 4   // an ANALOG event is sent only when the smoothed value moved by at least this many counts

typedef struct {
    uint8_t role;         // TDK_ROLE_*
    uint8_t pull;         // TDK_PULL_*
    uint8_t invert;       // BUTTON / SWITCH: pressed = high | ENC_A: reverse direction | ANALOG: flip the axis | else ignored
    uint8_t debounce_ms;  // BUTTON only, 0..50 (0 acts as 1)
    uint8_t peer;         // ENC_A: pin index of its ENC_B; ENC_B: pin index of its ENC_A | MROW / MCOL: its row / column number 0..7 | SWITCH: the layer (1..3) it selects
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
    uint64_t mx_pressed;       // debounced matrix keys, bit row * 8 + column
    uint8_t mx_cnt[TDK_NMKEY];
    uint8_t mx_mode, mx_debounce;
} tdk_input_t;

// The matrix as the pin table describes it: which pin is each row / column, and which of the two sets is driven.
typedef struct { uint8_t nr, nc, rows_driven; int8_t row_pin[TDK_MX_MAX], col_pin[TDK_MX_MAX]; } tdk_mx_geom_t;
void tdk_mx_geom(const tdk_pin_cfg_t *cfg, int mode, tdk_mx_geom_t *g);
void tdk_input_set_matrix(tdk_input_t *s, int mode, int debounce_ms);   // after tdk_input_init
// raw[r] bit c = the switch of row r and column c is closed (the electrical scan has already allowed for which set was driven). Debounces and emits
// TDK_EV_BTN_DOWN / UP with pin = TDK_NPINS + r * 8 + c. In the no-diode mode a scan with more than one key closed can only release keys.
void tdk_input_matrix(tdk_input_t *s, const uint8_t raw[TDK_MX_MAX], tdk_ev_cb cb, void *ctx);

void tdk_input_init(tdk_input_t *s, const tdk_pin_cfg_t *cfg);
// levels: bit i = raw level of pin index i (1 = high). adc: raw 12-bit reading per pin index, or NULL on ticks without a sample.
void tdk_input_tick(tdk_input_t *s, uint32_t levels, const uint16_t *adc, tdk_ev_cb cb, void *ctx);
uint16_t tdk_input_analog(const tdk_input_t *s, int pin);
// 0 if the config is usable, else -1 and a short reason in err.
int tdk_cfg_validate(const tdk_pin_cfg_t *cfg, char *err, size_t errlen);
int tdk_cfg_validate_matrix(const tdk_pin_cfg_t *cfg, int mode, char *err, size_t errlen);   // row / column numbers, counts, driven pins that can output
