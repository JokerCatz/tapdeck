// SPDX-License-Identifier: MIT
#include "input_core.h"
#include <stdio.h>
#include <string.h>

// quadrature: index = (prev << 2) | cur, state = (A << 1) | B; 00 -> 01 -> 11 -> 10 is +1. Double changes are invalid (0).
static const int8_t quad[16] = { 0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0 };

static void emit(tdk_ev_cb cb, void *ctx, int type, int pin, int value);

void tdk_input_init(tdk_input_t *s, const tdk_pin_cfg_t *cfg)
{
    memset(s, 0, sizeof *s);
    s->cfg = cfg;
    s->mx_debounce = 5;
}

void tdk_input_set_matrix(tdk_input_t *s, int mode, int debounce_ms)
{
    s->mx_mode = (uint8_t)mode;
    s->mx_debounce = (uint8_t)(debounce_ms ? debounce_ms : 1);
}

void tdk_mx_geom(const tdk_pin_cfg_t *cfg, int mode, tdk_mx_geom_t *g)
{
    memset(g, 0, sizeof *g);
    for (int i = 0; i < TDK_MX_MAX; i++) g->row_pin[i] = g->col_pin[i] = -1;
    for (int i = 0; i < TDK_NPINS; i++) {
        int r = cfg[i].role, k = cfg[i].peer;
        if ((r == TDK_ROLE_MROW || r == TDK_ROLE_MCOL) && k < TDK_MX_MAX) {
            if (r == TDK_ROLE_MROW) { g->row_pin[k] = (int8_t)i; if (k + 1 > g->nr) g->nr = (uint8_t)(k + 1); }
            else { g->col_pin[k] = (int8_t)i; if (k + 1 > g->nc) g->nc = (uint8_t)(k + 1); }
        }
    }
    g->rows_driven = mode != TDK_MX_COLS_DRIVEN;
}

void tdk_input_matrix(tdk_input_t *s, const uint8_t raw[TDK_MX_MAX], tdk_ev_cb cb, void *ctx)
{
    uint8_t r8[TDK_MX_MAX];
    int total = 0;
    for (int r = 0; r < TDK_MX_MAX; r++) { r8[r] = raw[r]; for (int c = 0; c < TDK_MX_MAX; c++) total += (raw[r] >> c) & 1; }
    if (s->mx_mode == TDK_MX_NODIODE && total > 1)   // ghosts are possible: believe nobody new, but let go of what was held
        for (int r = 0; r < TDK_MX_MAX; r++) r8[r] &= (uint8_t)(s->mx_pressed >> (r * 8));
    for (int k = 0; k < TDK_NMKEY; k++) {
        int down = (r8[k >> 3] >> (k & 7)) & 1, cur = (int)((s->mx_pressed >> k) & 1);
        if (down == cur) { s->mx_cnt[k] = 0; continue; }
        if (++s->mx_cnt[k] >= s->mx_debounce) {
            s->mx_cnt[k] = 0;
            s->mx_pressed ^= 1ULL << k;
            emit(cb, ctx, down ? TDK_EV_BTN_DOWN : TDK_EV_BTN_UP, TDK_NPINS + k, 0);
        }
    }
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
        case TDK_ROLE_BUTTON: case TDK_ROLE_SWITCH: {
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
        if ((c->role == TDK_ROLE_MROW || c->role == TDK_ROLE_MCOL) && c->peer >= TDK_MX_MAX) return fail(err, errlen, i, "bad matrix position");
        if (c->role == TDK_ROLE_SWITCH) {
            if (c->peer < 1 || c->peer >= 4) return fail(err, errlen, i, "a switch selects layer 2, 3 or 4");
            for (int j = 0; j < i; j++) if (cfg[j].role == TDK_ROLE_SWITCH && cfg[j].peer == c->peer) return fail(err, errlen, i, "two switch positions select the same layer");
        }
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

int tdk_cfg_validate_matrix(const tdk_pin_cfg_t *cfg, int mode, char *err, size_t errlen)
{
    if (mode < 0 || mode >= TDK_MX_MODES) { if (err && errlen) snprintf(err, errlen, "bad matrix mode"); return -1; }
    int seen_r = 0, seen_c = 0, nr = 0, nc = 0;
    for (int i = 0; i < TDK_NPINS; i++) {
        int r = cfg[i].role;
        if (r != TDK_ROLE_MROW && r != TDK_ROLE_MCOL) continue;
        int isrow = r == TDK_ROLE_MROW, bit = 1 << cfg[i].peer, *seen = isrow ? &seen_r : &seen_c;
        if (*seen & bit) return fail(err, errlen, i, "matrix position used twice");
        *seen |= bit; if (isrow) nr++; else nc++;
        int driven = isrow ? mode != TDK_MX_COLS_DRIVEN : mode == TDK_MX_COLS_DRIVEN;
        if (driven && (tdk_pin_info[i].flags & TDK_PINF_INPUT_ONLY)) return fail(err, errlen, i, "an input-only pin cannot be a driven matrix line");
    }
    if ((nr == 0) != (nc == 0)) { if (err && errlen) snprintf(err, errlen, "a matrix needs rows and columns"); return -1; }
    if (seen_r != (1 << nr) - 1 || seen_c != (1 << nc) - 1) { if (err && errlen) snprintf(err, errlen, "matrix rows / columns must be numbered from 0 without gaps"); return -1; }
    return 0;
}
