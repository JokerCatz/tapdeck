// SPDX-License-Identifier: MIT
#include "hid_state.h"
#include <string.h>

static void send_kb(tdk_hid_t *h)
{
    uint8_t r[8] = { 0 };
    for (int i = 0; i < 8; i++) if (h->mod_cnt[i]) r[0] |= (uint8_t)(1u << i);
    memcpy(&r[2], h->keys, 6);
    h->emit(h->ctx, TDK_RPT_KB, r, sizeof r);
}

static void send_mouse_xy(tdk_hid_t *h, int x, int y, int wheel, int pan)
{
    uint8_t r[5] = { 0 };
    for (int i = 0; i < 5; i++) if (h->btn_cnt[i]) r[0] |= (uint8_t)(1u << i);
    r[1] = (uint8_t)(int8_t)x;
    r[2] = (uint8_t)(int8_t)y;
    r[3] = (uint8_t)(int8_t)wheel;
    r[4] = (uint8_t)(int8_t)pan;
    h->emit(h->ctx, TDK_RPT_MOUSE, r, sizeof r);
}
static void send_mouse(tdk_hid_t *h, int wheel, int pan) { send_mouse_xy(h, 0, 0, wheel, pan); }

static void send_consumer(tdk_hid_t *h)
{
    uint8_t r[2] = { (uint8_t)(h->consumer & 0xFF), (uint8_t)(h->consumer >> 8) };
    h->emit(h->ctx, TDK_RPT_CONSUMER, r, sizeof r);
}

static int hat_value(const tdk_hid_t *h)
{
    int u = h->hat_cnt[0] > 0, r = h->hat_cnt[1] > 0, d = h->hat_cnt[2] > 0, l = h->hat_cnt[3] > 0;
    int U = u && !d, D = d && !u, R = r && !l, L = l && !r;   // opposite directions cancel
    if (U && R) return 2;
    if (R && D) return 4;
    if (D && L) return 6;
    if (L && U) return 8;
    if (U) return 1;
    if (R) return 3;
    if (D) return 5;
    if (L) return 7;
    return 0;
}

static int16_t axis_value(const tdk_hid_t *h, int i)
{
    int v = (int)h->axis_dig[i] + (int)h->axis_an[i];
    if (i >= 4) return (int16_t)(v < 0 ? 0 : v > 32767 ? 32767 : v);   // triggers: 0..32767
    return (int16_t)(v < -32767 ? -32767 : v > 32767 ? 32767 : v);
}

// Xbox button bit for our gamepad button numbers 1..11 (A B X Y LB RB View Menu Xbox LS RS); the rest have no place on that pad.
static const int8_t xb_bit[33] = { -1, 0, 1, 3, 4, 6, 7, 10, 11, 12, 13, 14, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };

static void send_xbox(tdk_hid_t *h)
{
    uint8_t r[TDK_XB_RPT_LEN] = { 0 };
    uint16_t b = 0;
    for (int i = 0; i < 32; i++) if (h->gp_cnt[i] && xb_bit[i + 1] >= 0) b |= (uint16_t)(1u << xb_bit[i + 1]);
    for (int k = 0; k < 4; k++) {
        int v = axis_value(h, k) + 32768;
        v = v < 0 ? 0 : v > 65535 ? 65535 : v;
        r[2 * k] = (uint8_t)(v & 0xFF); r[2 * k + 1] = (uint8_t)(v >> 8);
    }
    for (int k = 0; k < 2; k++) {
        int v = axis_value(h, 4 + k) * 1023 / 32767;
        r[8 + 2 * k] = (uint8_t)(v & 0xFF); r[9 + 2 * k] = (uint8_t)(v >> 8);
    }
    r[12] = (uint8_t)hat_value(h);
    r[13] = (uint8_t)(b & 0xFF); r[14] = (uint8_t)(b >> 8);
    h->emit(h->ctx, TDK_XB_RPT_ID, r, sizeof r);
    h->analog_dirty = 0;
}

static void send_gamepad(tdk_hid_t *h)
{
    if (h->xbox) { send_xbox(h); return; }
    uint8_t r[17] = { 0 };
    uint32_t b = 0;
    for (int i = 0; i < 32; i++) if (h->gp_cnt[i]) b |= 1u << i;
    memcpy(r, &b, 4);                                   // little endian target
    r[4] = (uint8_t)hat_value(h);
    static const uint8_t order[6] = { 0, 1, 2, 3, 4, 5 };   // X Y Z Rz Rx Ry in descriptor order = LX LY RX RY LT RT
    for (int k = 0; k < 6; k++) {
        int16_t v = axis_value(h, order[k]);
        r[5 + 2 * k] = (uint8_t)(v & 0xFF);
        r[6 + 2 * k] = (uint8_t)((uint16_t)v >> 8);
    }
    h->emit(h->ctx, TDK_RPT_GAMEPAD, r, sizeof r);
    h->analog_dirty = 0;
}

void tdk_hid_init(tdk_hid_t *h, tdk_hid_emit_fn emit, void *ctx)
{
    memset(h, 0, sizeof *h);
    h->emit = emit;
    h->ctx = ctx;
}

static void key_down(tdk_hid_t *h, uint8_t usage)
{
    if (!usage) return;
    if (h->key_cnt[usage]++ != 0) return;
    for (int i = 0; i < 6; i++) if (!h->keys[i]) { h->keys[i] = usage; return; }   // a 7th key is ignored (6KRO)
}

static void key_up(tdk_hid_t *h, uint8_t usage)
{
    if (!usage || !h->key_cnt[usage]) return;
    if (--h->key_cnt[usage] != 0) return;
    int n = 0;
    for (int i = 0; i < 6; i++) if (h->keys[i] != usage) h->keys[n++] = h->keys[i];
    while (n < 6) h->keys[n++] = 0;
}

void tdk_hid_set_mode(tdk_hid_t *h, int xbox) { h->xbox = xbox ? 1 : 0; }

static int xbox_ignores(const tdk_hid_t *h, tdk_action_t a) { return h->xbox && a.type != TDK_ACT_GP_BTN && a.type != TDK_ACT_GP_HAT && a.type != TDK_ACT_GP_AXIS; }

void tdk_hid_press(tdk_hid_t *h, tdk_action_t a)
{
    if (xbox_ignores(h, a)) return;
    int8_t lo = (int8_t)(a.param & 0xFF);
    switch (a.type) {
    case TDK_ACT_KEY:
        for (int i = 0; i < 8; i++) if (a.param & (0x100u << i)) h->mod_cnt[i]++;
        key_down(h, (uint8_t)(a.param & 0xFF));
        send_kb(h);
        break;
    case TDK_ACT_MOUSE_BTN:
        for (int i = 0; i < 5; i++) if (a.param & (1u << i)) h->btn_cnt[i]++;
        send_mouse(h, 0, 0);
        break;
    case TDK_ACT_WHEEL: send_mouse(h, (int16_t)a.param, 0); break;     // one shot per press; no auto-repeat
    case TDK_ACT_HWHEEL: send_mouse(h, 0, (int16_t)a.param); break;
    case TDK_ACT_CONSUMER: h->consumer = a.param; send_consumer(h); break;
    case TDK_ACT_GP_BTN: if (a.param >= 1 && a.param <= 32) h->gp_cnt[a.param - 1]++; send_gamepad(h); break;
    case TDK_ACT_GP_HAT:
        for (int i = 0; i < 4; i++) if (a.param & (1u << i)) h->hat_cnt[i]++;
        send_gamepad(h);
        break;
    case TDK_ACT_GP_AXIS:
        if ((a.param >> 8) < 6) h->axis_dig[a.param >> 8] = (int16_t)(h->axis_dig[a.param >> 8] + lo * 258);
        send_gamepad(h);
        break;
    default: break;
    }
}

void tdk_hid_release(tdk_hid_t *h, tdk_action_t a)
{
    if (xbox_ignores(h, a)) return;
    int8_t lo = (int8_t)(a.param & 0xFF);
    switch (a.type) {
    case TDK_ACT_KEY:
        for (int i = 0; i < 8; i++) if ((a.param & (0x100u << i)) && h->mod_cnt[i]) h->mod_cnt[i]--;
        key_up(h, (uint8_t)(a.param & 0xFF));
        send_kb(h);
        break;
    case TDK_ACT_MOUSE_BTN:
        for (int i = 0; i < 5; i++) if ((a.param & (1u << i)) && h->btn_cnt[i]) h->btn_cnt[i]--;
        send_mouse(h, 0, 0);
        break;
    case TDK_ACT_CONSUMER:
        if (h->consumer == a.param) { h->consumer = 0; send_consumer(h); }
        break;
    case TDK_ACT_GP_BTN: if (a.param >= 1 && a.param <= 32 && h->gp_cnt[a.param - 1]) h->gp_cnt[a.param - 1]--; send_gamepad(h); break;
    case TDK_ACT_GP_HAT:
        for (int i = 0; i < 4; i++) if ((a.param & (1u << i)) && h->hat_cnt[i]) h->hat_cnt[i]--;
        send_gamepad(h);
        break;
    case TDK_ACT_GP_AXIS:
        if ((a.param >> 8) < 6) h->axis_dig[a.param >> 8] = (int16_t)(h->axis_dig[a.param >> 8] - lo * 258);
        send_gamepad(h);
        break;
    default: break;   // wheel actions have nothing to release: the next report already carries wheel = 0
    }
}

void tdk_hid_set_axis(tdk_hid_t *h, int axis, int16_t value)
{
    if (axis < 0 || axis >= 6 || h->axis_an[axis] == value) return;
    h->axis_an[axis] = value;
    h->analog_dirty = 1;
}

void tdk_hid_flush(tdk_hid_t *h)
{
    if (h->analog_dirty) send_gamepad(h);
}

void tdk_hid_resend_all(tdk_hid_t *h)
{
    if (h->xbox) { send_xbox(h); return; }
    send_kb(h); send_mouse(h, 0, 0); send_consumer(h); send_gamepad(h);
}

void tdk_hid_reset(tdk_hid_t *h)
{
    tdk_hid_emit_fn e = h->emit; void *c = h->ctx; uint8_t x = h->xbox;
    tdk_hid_init(h, e, c);
    h->xbox = x;
    tdk_hid_resend_all(h);
}

void tdk_hid_mouse_move(tdk_hid_t *h, int dx, int dy, int wheel, int pan)
{
    if (h->xbox) return;
    while (dx || dy || wheel || pan) {   // one report carries -127..127 of each; send more than one for a bigger step
        int cx = dx > 127 ? 127 : dx < -127 ? -127 : dx, cy = dy > 127 ? 127 : dy < -127 ? -127 : dy;
        int cw = wheel > 127 ? 127 : wheel < -127 ? -127 : wheel, cp = pan > 127 ? 127 : pan < -127 ? -127 : pan;
        send_mouse_xy(h, cx, cy, cw, cp);
        dx -= cx; dy -= cy; wheel -= cw; pan -= cp;
    }
}
