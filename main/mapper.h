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
    uint8_t sw_mask;                 // selector-switch positions that are active, bit n = the position that selects layer n (1..3)
    int16_t one_key;                 // one-key-at-a-time mode (cfg->input_flags): the button index that is held and owns the output, -1 = none
    uint8_t fn_cnt;                  // Fn keys held; while > 0 every other key uses the Fn plane
    tdk_action_t held[TDK_NSRC];     // the action each source resolved to when pressed, released with the same one
    struct {                         // a dual-function button waiting to be told tap from long press (at most one)
        uint8_t active, src;
        uint32_t t0, thr_ms;
        tdk_action_t tap, hold;
    } pend;
} tdk_map_t;

void tdk_map_init(tdk_map_t *m, const tdk_config_t *cfg, tdk_sink_t sink);
// now_ms: any monotonic millisecond clock. A button with a long-press action (cfg->hold) waits: released early = its normal action as a
// tap; held for the threshold = the long-press action, held until release. Another key pressed meanwhile settles it at once: as a long
// press when that action is Fn, "go to layer" or modifiers only, otherwise as a tap.
void tdk_map_event(tdk_map_t *m, tdk_ev_t ev, uint32_t now_ms);   // button down/up, encoder CW/CCW (a tap); analog events are ignored here
// A pin with the switch role (TDK_ROLE_SWITCH) is not a key: its down / up events set the layer to the highest active position, or layer 0.
void tdk_map_tick(tdk_map_t *m, uint32_t now_ms);                  // call every ~10 ms: turns a waiting button into a long press
void tdk_map_release_all(tdk_map_t *m);          // releases everything held (used when HID pauses for a config session)
uint8_t tdk_map_active_layers(const tdk_map_t *m); // 1 << current layer, plus 0x10 while Fn is held
