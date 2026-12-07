// SPDX-License-Identifier: MIT
// Host unit tests for input_core: tools/hosttest.sh
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/input_core.h"

static tdk_ev_t evs[2048]; static int nev;
static void cb(void *ctx, tdk_ev_t e) { (void)ctx; assert(nev < 2048); evs[nev++] = e; }
static tdk_pin_cfg_t cfg[TDK_NPINS];
static tdk_input_t st;
static uint32_t lv;   // raw levels, pull-up idle = all high

static void setup(void) { memset(cfg, 0, sizeof cfg); nev = 0; lv = 0x1fff; }
static void ticks(int n) { for (int i = 0; i < n; i++) tdk_input_tick(&st, lv, NULL, cb, NULL); }
static void setpin(int p, int v) { if (v) lv |= 1u << p; else lv &= ~(1u << p); }

static void t_button_debounce(void)
{
    setup(); cfg[3].role = TDK_ROLE_BUTTON; cfg[3].debounce_ms = 5; tdk_input_init(&st, cfg);
    ticks(3);
    // bounce: low 2 ticks, high 1, low 2 ... never 5 consecutive => no event
    for (int k = 0; k < 4; k++) { setpin(3, 0); ticks(2); setpin(3, 1); ticks(1); }
    assert(nev == 0);
    setpin(3, 0); ticks(4); assert(nev == 0); ticks(1); assert(nev == 1 && evs[0].type == TDK_EV_BTN_DOWN && evs[0].pin == 3);
    assert((st.pressed >> 3) & 1);
    setpin(3, 1); ticks(5); assert(nev == 2 && evs[1].type == TDK_EV_BTN_UP);
}
static void t_button_invert_zero_debounce(void)
{
    setup(); cfg[4].role = TDK_ROLE_BUTTON; cfg[4].invert = 1; tdk_input_init(&st, cfg);
    lv = 0; ticks(5); assert(nev == 0);           // active-high: low is released
    setpin(4, 1); ticks(1); assert(nev == 1 && evs[0].type == TDK_EV_BTN_DOWN);
}
static void t_unused_ignored(void)
{
    setup(); tdk_input_init(&st, cfg); lv = 0; ticks(10); lv = 0x1fff; ticks(10); assert(nev == 0);
}
static void enc_step(int a, int b) { setpin(5, a); setpin(6, b); ticks(2); }
static void enc_cfg(int detent, int rev)
{
    setup(); cfg[5].role = TDK_ROLE_ENC_A; cfg[5].peer = 6; cfg[5].detent = (uint8_t)detent; cfg[5].invert = (uint8_t)rev;
    cfg[6].role = TDK_ROLE_ENC_B; cfg[6].peer = 5; tdk_input_init(&st, cfg);
    enc_step(1, 1); nev = 0;      // rest state 11
}
static void cw_cycle(void) { enc_step(1, 0); enc_step(0, 0); enc_step(0, 1); enc_step(1, 1); }    // 11 10 00 01 11 (+1 per step)
static void ccw_cycle(void) { enc_step(0, 1); enc_step(0, 0); enc_step(1, 0); enc_step(1, 1); }   // 11 01 00 10 11 (-1 per step)
static void t_encoder(void)
{
    enc_cfg(4, 0);
    cw_cycle(); assert(nev == 1 && evs[0].type == TDK_EV_ENC_CW && evs[0].pin == 5);
    ccw_cycle(); assert(nev == 2 && evs[1].type == TDK_EV_ENC_CCW);
    cw_cycle(); cw_cycle(); assert(nev == 4);
    enc_cfg(2, 0); cw_cycle(); assert(nev == 2 && evs[0].type == TDK_EV_ENC_CW);   // 4 transitions = 2 detents
    enc_cfg(1, 0); cw_cycle(); assert(nev == 4);
    enc_cfg(4, 1); cw_cycle(); assert(nev == 1 && evs[0].type == TDK_EV_ENC_CCW);   // reversed
    // partial turn and back: wobble inside a detent emits nothing
    enc_cfg(4, 0); enc_step(0, 1); enc_step(0, 0); enc_step(0, 1); enc_step(1, 1); assert(nev == 0);
    // an invalid double change is ignored and does not emit
    enc_cfg(4, 0); enc_step(0, 0); assert(nev == 0);
}
static uint16_t adc_raw[TDK_NPINS];
static void atick(int n) { for (int i = 0; i < n; i++) tdk_input_tick(&st, lv, adc_raw, cb, NULL); }
static void t_analog(void)
{
    setup(); cfg[0].role = TDK_ROLE_ANALOG; tdk_input_init(&st, cfg);
    adc_raw[0] = 2000; atick(1);
    assert(nev == 1 && evs[0].type == TDK_EV_ANALOG && evs[0].value == 2000);   // first sample reported, no ramp from 0
    adc_raw[0] = 2002; atick(40); assert(nev == 1);                              // below hysteresis
    adc_raw[0] = 3000; atick(80); assert(nev > 1 && evs[nev - 1].value >= 2990 && evs[nev - 1].value <= 3000);
    adc_raw[0] = 9999; atick(200); assert(evs[nev - 1].value == TDK_ANALOG_MAX || evs[nev - 1].value >= 4090);   // clamped
    assert(tdk_input_analog(&st, 0) >= 4090);
    // noise of +-1 count never produces events
    setup(); cfg[1].role = TDK_ROLE_ANALOG; tdk_input_init(&st, cfg);
    adc_raw[1] = 1000; atick(1); int base = nev;
    for (int i = 0; i < 200; i++) { adc_raw[1] = (uint16_t)(1000 + (i & 1)); atick(1); }
    assert(nev == base);
    // invert
    setup(); cfg[2].role = TDK_ROLE_ANALOG; cfg[2].invert = 1; tdk_input_init(&st, cfg);
    adc_raw[2] = 1000; atick(1); assert(evs[0].value == TDK_ANALOG_MAX - 1000);
}
static void t_validate(void)
{
    char err[64];
    setup(); assert(tdk_cfg_validate(cfg, err, sizeof err) == 0);
    cfg[7].role = TDK_ROLE_ANALOG; assert(tdk_cfg_validate(cfg, err, sizeof err) == -1 && strstr(err, "pin 7"));   // GPIO7 has no ADC
    setup(); cfg[3].role = TDK_ROLE_ANALOG; assert(tdk_cfg_validate(cfg, err, sizeof err) == 0);
    setup(); cfg[5].role = TDK_ROLE_ENC_A; cfg[5].peer = 6; cfg[5].detent = 4; assert(tdk_cfg_validate(cfg, err, sizeof err) == -1);   // no B
    cfg[6].role = TDK_ROLE_ENC_B; cfg[6].peer = 5; assert(tdk_cfg_validate(cfg, err, sizeof err) == 0);
    cfg[5].detent = 3; assert(tdk_cfg_validate(cfg, err, sizeof err) == -1); cfg[5].detent = 4;
    cfg[6].peer = 7; assert(tdk_cfg_validate(cfg, err, sizeof err) == -1); cfg[6].peer = 5;
    setup(); cfg[0].role = TDK_ROLE_COUNT; assert(tdk_cfg_validate(cfg, err, sizeof err) == -1);
    setup(); cfg[0].debounce_ms = 51; assert(tdk_cfg_validate(cfg, err, sizeof err) == -1);
    setup(); memset(cfg[0].name, 'a', TDK_NAME_LEN + 1); assert(tdk_cfg_validate(cfg, err, sizeof err) == -1);
    setup(); cfg[0].name[0] = 0x07; cfg[0].name[1] = 0; assert(tdk_cfg_validate(cfg, err, sizeof err) == -1);
}

int main(void)
{
    t_button_debounce(); t_button_invert_zero_debounce(); t_unused_ignored(); t_encoder(); t_analog(); t_validate();
    puts("input_core: all tests passed");
    return 0;
}
