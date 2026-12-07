// SPDX-License-Identifier: MIT
#include "input_core.h"
#include <stdio.h>
#include <string.h>

// quadrature: index = (prev << 2) | cur, state = (A << 1) | B; 00 -> 01 -> 11 -> 10 is +1. Double changes are invalid (0).
static const int8_t quad[16] = { 0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0 };

void tdk_input_init(tdk_input_t *s, const tdk_pin_cfg_t *cfg)
{
    memset(s, 0, sizeof *s);
    s->cfg = cfg;
}

uint16_t tdk_input_analog(const tdk_input_t *s, int pin)
{
    return (uint16_t)(s->ema[pin] >> 4);
}

static void emit(tdk_ev_cb cb, void *ctx, int type, int pin, int value)
{
    if (cb) cb(ctx, (tdk_ev_t){ .type = (uint8_t)type, .pin = (uint8_t)pin, .value = (uint16_t)value });
}

void tdk_input_tick(tdk_input_t *s, uint32_t levels, const uint16_t *adc, tdk_ev_cb cb, void *ctx)
{
    for (int i = 0; i < TDK_NPINS; i++) {
        const tdk_pin_cfg_t *c = &s->cfg[i];
        switch (c->role) {
        case TDK_ROLE_BUTTON: {
            int lvl = (levels >> i) & 1;
            int down = c->invert ? lvl : !lvl;
            int cur = (s->pressed >> i) & 1;
            if (down == cur) { s->cnt[i] = 0; break; }
            uint8_t need = c->debounce_ms ? c->debounce_ms : 1;
            if (++s->cnt[i] >= need) {
                s->cnt[i] = 0;
                s->pressed ^= 1u << i;
                emit(cb, ctx, down ? TDK_EV_BTN_DOWN : TDK_EV_BTN_UP, i, 0);
            }
            break;
        }
        case TDK_ROLE_ENC_A: {
            int cur = (((levels >> i) & 1) << 1) | ((levels >> c->peer) & 1);
            if (!s->enc_init[i]) { s->enc_init[i] = 1; s->enc_prev[i] = (uint8_t)cur; break; }
            if (cur == s->enc_prev[i]) break;
            int d = quad[(s->enc_prev[i] << 2) | cur];
            s->enc_prev[i] = (uint8_t)cur;
            if (c->invert) d = -d;
            s->enc_acc[i] = (int8_t)(s->enc_acc[i] + d);
            int det = c->detent ? c->detent : 4;
            if (s->enc_acc[i] >= det) { s->enc_acc[i] = 0; emit(cb, ctx, TDK_EV_ENC_CW, i, 0); }
            else if (s->enc_acc[i] <= -det) { s->enc_acc[i] = 0; emit(cb, ctx, TDK_EV_ENC_CCW, i, 0); }
            break;
        }
        case TDK_ROLE_ANALOG: {
            if (!adc) break;
            int raw = adc[i] > TDK_ANALOG_MAX ? TDK_ANALOG_MAX : adc[i];
            if (!s->an_init[i]) s->ema[i] = (uint16_t)(raw << 4);
            else s->ema[i] = (uint16_t)((int)s->ema[i] + (((raw << 4) - (int)s->ema[i]) / 8));
            int v = s->ema[i] >> 4;
            if (c->invert) v = TDK_ANALOG_MAX - v;
            int diff = v - (int)s->last[i];
            if (!s->an_init[i] || diff >= TDK_ANALOG_HYST || -diff >= TDK_ANALOG_HYST) {
                s->an_init[i] = 1;
                s->last[i] = (uint16_t)v;
                emit(cb, ctx, TDK_EV_ANALOG, i, v);
            }
            break;
        }
        default: break;
        }
    }
}

static int fail(char *err, size_t n, int pin, const char *why)
{
    if (err && n) snprintf(err, n, "pin %d: %s", pin, why);
    return -1;
}

int tdk_cfg_validate(const tdk_pin_cfg_t *cfg, char *err, size_t errlen)
{
    for (int i = 0; i < TDK_NPINS; i++) {
        const tdk_pin_cfg_t *c = &cfg[i];
        if (c->role >= TDK_ROLE_COUNT) return fail(err, errlen, i, "bad role");
        if (c->pull >= TDK_PULL_COUNT) return fail(err, errlen, i, "bad pull");
        if (c->debounce_ms > TDK_DEBOUNCE_MAX) return fail(err, errlen, i, "debounce too long");
        int terminated = 0;
        for (int k = 0; k <= TDK_NAME_LEN; k++) {
            if (c->name[k] == 0) { terminated = 1; break; }
            if ((unsigned char)c->name[k] < 0x20 || (unsigned char)c->name[k] > 0x7e) return fail(err, errlen, i, "bad name character");
        }
        if (!terminated) return fail(err, errlen, i, "name not terminated");
        if (c->role == TDK_ROLE_ANALOG && tdk_pin_info[i].adc_ch < 0) return fail(err, errlen, i, "no analog input on this pin");
        if (c->role == TDK_ROLE_ENC_A || c->role == TDK_ROLE_ENC_B) {
            int want = c->role == TDK_ROLE_ENC_A ? TDK_ROLE_ENC_B : TDK_ROLE_ENC_A;
            if (c->peer >= TDK_NPINS || c->peer == i) return fail(err, errlen, i, "bad encoder peer");
            if (cfg[c->peer].role != want || cfg[c->peer].peer != i) return fail(err, errlen, i, "encoder pair mismatch");
            if (c->role == TDK_ROLE_ENC_A && c->detent != 1 && c->detent != 2 && c->detent != 4) return fail(err, errlen, i, "detent must be 1, 2 or 4");
        }
    }
    return 0;
}
