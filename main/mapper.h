// SPDX-License-Identifier: MIT
// Turns input events into actions: one current layer, an Fn key that switches to the Fn hotkey plane while held, encoder taps.
// The sink gets only real output actions (keys, mouse, gamepad...); layer actions are consumed here.
#pragma once
#include "config.h"

typedef struct {
    void (*press)(void *ctx, tdk_action_t a);
    void (*release)(void *ctx, tdk_action_t a);
    void *ctx;
} tdk_sink_t;

typedef struct {
    const tdk_config_t *cfg;
    tdk_sink_t sink;
    uint8_t layer;                   // current layer 0..3
    uint8_t fn_cnt;                  // Fn keys held; while > 0 every other key uses the Fn plane
    tdk_action_t held[TDK_NSRC];     // the action each source resolved to when pressed, released with the same one
} tdk_map_t;

void tdk_map_init(tdk_map_t *m, const tdk_config_t *cfg, tdk_sink_t sink);
void tdk_map_event(tdk_map_t *m, tdk_ev_t ev);   // button down/up, encoder CW/CCW (a tap); analog events are ignored here
void tdk_map_release_all(tdk_map_t *m);          // releases everything held (used when HID pauses for a config session)
uint8_t tdk_map_active_layers(const tdk_map_t *m); // 1 << current layer, plus 0x10 while Fn is held
