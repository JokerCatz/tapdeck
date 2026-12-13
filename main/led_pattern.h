// SPDX-License-Identifier: MIT
// Event blink patterns of the status LED (pure logic, unit-tested on the PC): after a layer change one long flash and then layer + 1 short ones;
// one short flash when a key sends something. A flash never interrupts a layer pattern.
#pragma once
#include <stdint.h>

typedef struct { int64_t t0; uint8_t n, i; uint16_t on[6], off[6]; } tdk_lp_t;

void tdk_lp_layer(tdk_lp_t *p, int64_t now_ms, int layer);   // starts (or restarts) the layer pattern: 1 long + (layer + 1) short flashes
void tdk_lp_flash(tdk_lp_t *p, int64_t now_ms);              // one short flash; ignored while a layer pattern is running
// 1 = LED on, 0 = LED off while a pattern runs, -1 = no pattern (idle).
int tdk_lp_state(tdk_lp_t *p, int64_t now_ms);
