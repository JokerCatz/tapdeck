// SPDX-License-Identifier: MIT
// Analog input as a mouse, a wheel or keys. Platform independent; unit-tested on the PC.
#pragma once
#include <stdint.h>
#include "config.h"

typedef struct { int64_t acc; uint8_t dir; /* keys: 0 off, 1 negative pressed, 2 positive pressed */ } tdk_aout_t;

// Rate targets (mouse x/y, wheel, horizontal wheel): `v` is the mapped deflection (tdk_analog_map, -32768..32767). Returns the whole units to
// send for the dt_ms that passed; the fraction stays in st, so a slow push still moves.
int tdk_aout_rate(const tdk_analog2_t *cfg, tdk_aout_t *st, int16_t v, uint32_t dt_ms);
// Keys target: updates st->dir with 60% / 40% hysteresis and returns the new direction (see tdk_aout_t).
int tdk_aout_keys(tdk_aout_t *st, int16_t v);
