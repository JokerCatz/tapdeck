// SPDX-License-Identifier: MIT
// Turns output actions (from the mapper) into HID report snapshots. Every state change emits a full snapshot, so a press and a
// release inside one connection interval are both delivered, in order. Platform independent; unit-tested on the PC.
#pragma once
#include "config.h"
#include "hid_desc.h"

typedef void (*tdk_hid_emit_fn)(void *ctx, uint8_t report_id, const uint8_t *data, uint8_t len);

typedef struct {
    tdk_hid_emit_fn emit;
    void *ctx;
    uint8_t mod_cnt[8];
    uint8_t key_cnt[256];
    uint8_t keys[6];          // pressed usages in press order, 0 = free
    uint8_t btn_cnt[5];       // mouse
    uint16_t consumer;
    uint8_t gp_cnt[32];
    uint8_t hat_cnt[4];       // up, right, down, left
    int16_t axis_dig[6];      // digital deflections (sum)
    int16_t axis_an[6];       // analog values
    uint8_t analog_dirty;
    uint8_t xbox;             // 1 = XInput mode: only gamepad actions count, one Xbox-layout report (hid_desc.h)
} tdk_hid_t;

void tdk_hid_init(tdk_hid_t *h, tdk_hid_emit_fn emit, void *ctx);
void tdk_hid_set_mode(tdk_hid_t *h, int xbox);                  // 0 generic composite, 1 XInput; call right after init (a reset keeps it)
void tdk_hid_press(tdk_hid_t *h, tdk_action_t a);
void tdk_hid_release(tdk_hid_t *h, tdk_action_t a);
void tdk_hid_mouse_move(tdk_hid_t *h, int dx, int dy, int wheel, int pan);   // relative movement / wheel steps (generic mode only; sent now)
void tdk_hid_set_axis(tdk_hid_t *h, int axis, int16_t value);   // analog input; sent by the next tdk_hid_flush
void tdk_hid_flush(tdk_hid_t *h);                               // call every ~10 ms: sends a gamepad snapshot if an analog axis moved
void tdk_hid_resend_all(tdk_hid_t *h);                          // a host just subscribed: emit the current snapshot of every report
void tdk_hid_reset(tdk_hid_t *h);                               // forget everything held and emit empty reports
