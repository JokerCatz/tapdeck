// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/config.h"
#include "../main/mapper.h"
#include "../main/typer.h"
#include "../main/analog_out.h"
#include "../main/led_pattern.h"

static char err[96];
static tdk_config_t c, out;

static void t_default_and_roundtrip(void)
{
    tdk_config_default(&c);
    assert(sizeof c == TDK_CFG_SIZE && c.size == TDK_CFG_SIZE && c.magic == TDK_CFG_MAGIC && c.chip == TDK_CHIP);
    assert(tdk_config_check(&c, sizeof c, &out, err, sizeof err) == 0);
    assert(memcmp(&c, &out, sizeof c) == 0);
    // a fresh board does nothing: no key is assigned, BOOT is not a key, the LED comes from the chip defaults
    for (int l = 0; l < TDK_NPLANES; l++) for (int k = 0; k < TDK_NSRC; k++) assert(out.keymap[l][k].type == TDK_ACT_NONE);
    for (int i = 0; i < TDK_NPINS; i++) assert(out.pins[i].role == TDK_ROLE_UNUSED);
    assert(out.boot_gpio == tdk_chip_defaults.boot_gpio && out.led_type == tdk_chip_defaults.led_type && out.led_gpio == tdk_chip_defaults.led_gpio);
    assert(strcmp(out.text[0], TDK_DEFAULT_TEXT) == 0);
    // known CRC32 check value
    assert(tdk_crc32("123456789", 9) == 0xCBF43926u);
}
static void t_rejects(void)
{
    tdk_config_default(&c);
    assert(tdk_config_check(&c, sizeof c - 1, &out, err, sizeof err) == -1);
    tdk_config_t b = c; b.device_name[0] = 'X';
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "crc"));      // content changed, crc stale
    b = c; b.magic = 0; assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "magic"));
    b = c; b.version = 9; assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "version"));
    // corrupted but re-signed content must still fail validation
    b = c; b.keymap[0][0] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 0xF0 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "bad action"));
    b = c; b.keymap[1][3] = (tdk_action_t){ .type = TDK_ACT_LAYER_GO, .param = 4 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.keymap[1][3] = (tdk_action_t){ .type = TDK_ACT_RESERVED }; tdk_config_finalize(&b);       // transparent is gone
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.keymap[TDK_PLANE_FN][3] = (tdk_action_t){ .type = TDK_ACT_FN }; tdk_config_finalize(&b);   // no Fn inside the Fn plane
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.keymap[TDK_PLANE_FN][3] = (tdk_action_t){ .type = TDK_ACT_LAYER_STEP, .param = 1 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b = c; b.keymap[0][3] = (tdk_action_t){ .type = TDK_ACT_LAYER_STEP, .param = 2 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.keymap[TDK_PLANE_FN][3] = (tdk_action_t){ .type = TDK_ACT_TYPE_TEXT, .param = 1 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b = c; b.keymap[TDK_PLANE_FN][3] = (tdk_action_t){ .type = TDK_ACT_TYPE_TEXT, .param = TDK_NTEXT }; tdk_config_finalize(&b);   // no such slot
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.keymap[1][3] = (tdk_action_t){ .type = TDK_ACT_TYPE_TEXT, .param = 0 }; tdk_config_finalize(&b);   // only in the Fn plane
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.text[1][0] = 0x01; tdk_config_finalize(&b);   // not printable
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; memset(b.text[1], 'a', TDK_TEXT_LEN); tdk_config_finalize(&b);   // no NUL
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.text[1][5] = 'x'; tdk_config_finalize(&b);   // data after the end
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    assert(strcmp(c.text[0], TDK_DEFAULT_TEXT) == 0 && c.text[1][0] == 0);
    b = c; b.keymap[1][3] = (tdk_action_t){ .type = TDK_ACT_COUNT }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; memset(b.device_name, 0, sizeof b.device_name); tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.pins[7].role = TDK_ROLE_ANALOG; tdk_config_finalize(&b);   // GPIO7 has no ADC
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "pin 7"));
    b = c; b.analog[0].target = TDK_TARGET_GP_AXIS; tdk_config_finalize(&b);   // binding on a pin that is not analog
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.pins[0].role = TDK_ROLE_ANALOG; b.analog[0].target = TDK_TARGET_GP_AXIS; b.analog[0].in_min = 100; b.analog[0].in_max = 3000; b.analog[0].in_center = 1500;
    tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b.analog[0].in_center = 3500; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
}
static void t_layout(void)
{
    tdk_config_default(&c); tdk_config_t b = c;
    b.layout.cols = 3; b.layout.rows = 12; b.layout.pos[9].col = 1; b.layout.pos[9].row = 0; b.layout.pos[3].col = 0; b.layout.pos[3].row = 11;
    tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b.layout.pos[5].col = 1; b.layout.pos[5].row = 0; tdk_config_finalize(&b);                      // same cell as pin 9
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "already taken"));
    b.layout.pos[5].col = 3; b.layout.pos[5].row = 0; tdk_config_finalize(&b);                      // column outside the grid
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "outside"));
    b.layout.pos[5].col = TDK_UNPLACED; b.layout.pos[5].row = TDK_UNPLACED; b.layout.cols = 17; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    tdk_config_default(&b); b.layout.pos[2].col = 0; tdk_config_finalize(&b);                       // half-placed (col set, row unplaced) on an empty grid
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
}
static void t_analog_map(void)
{
    tdk_analog_cfg_t a = { .target = TDK_TARGET_GP_AXIS, .axis = 0, .in_min = 0, .in_max = 4095, .in_center = 2048, .deadzone = 64 };
    assert(tdk_analog_map(&a, 2048) == 0 && tdk_analog_map(&a, 2048 + 64) == 0 && tdk_analog_map(&a, 2048 - 64) == 0);
    assert(tdk_analog_map(&a, 4095) == 32767 && tdk_analog_map(&a, 0) == -32768);
    assert(tdk_analog_map(&a, 3000) > 0 && tdk_analog_map(&a, 3000) < 32767 && tdk_analog_map(&a, 1000) < 0);
    int16_t prev = -32768; for (int v = 0; v <= 4095; v++) { int16_t o = tdk_analog_map(&a, (uint16_t)v); assert(o >= prev); prev = o; }   // monotonic
    a.axis = 4;   // trigger
    assert(tdk_analog_map(&a, 0) == 0 && tdk_analog_map(&a, 64) == 0 && tdk_analog_map(&a, 4095) == 32767 && tdk_analog_map(&a, 2000) > 0);
    a.in_min = 500; a.in_max = 3500; assert(tdk_analog_map(&a, 400) == 0 && tdk_analog_map(&a, 3600) == 32767);   // calibrated range clamps
}

// ---- mapper -----------------------------------------------------------------------------------------------------------
static char log_[512];
static void lp(void *x, tdk_action_t a) { (void)x; char t[24]; snprintf(t, sizeof t, "+%d:%x ", a.type, a.param); strcat(log_, t); }
static void lr(void *x, tdk_action_t a) { (void)x; char t[24]; snprintf(t, sizeof t, "-%d:%x ", a.type, a.param); strcat(log_, t); }
static tdk_map_t m;
static void mk(void) { tdk_config_default(&c); c.keymap[0][TDK_SRC_BTN(9)] = (tdk_action_t){ 0 }; log_[0] = 0; }
static void start(void) { tdk_map_init(&m, &c, (tdk_sink_t){ lp, lr, NULL }); }
static uint32_t tnow;
static void ev(int type, int pin) { tdk_map_event(&m, (tdk_ev_t){ .type = (uint8_t)type, .pin = (uint8_t)pin }, tnow); }
static void wait(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10) { tnow += 10; tdk_map_tick(&m, tnow); } }
static void sethold(int layer, int pin, int type, int param) { c.hold[layer][pin] = (tdk_action_t){ .type = (uint8_t)type, .param = (uint16_t)param }; }
static void set(int layer, int src, int type, int param) { c.keymap[layer][src] = (tdk_action_t){ .type = (uint8_t)type, .param = (uint16_t)param }; }
#define EXPECT(s) do { if (strcmp(log_, s)) { printf("got [%s] want [%s]\n", log_, s); assert(0); } log_[0] = 0; } while (0)

static void t_mapper(void)
{
    // basic press / release
    mk(); set(0, TDK_SRC_BTN(3), TDK_ACT_KEY, 0x0405); start();   // ctrl? mods=0x04(alt) usage 5
    ev(TDK_EV_BTN_DOWN, 3); EXPECT("+2:405 "); ev(TDK_EV_BTN_UP, 3); EXPECT("-2:405 ");
    ev(TDK_EV_BTN_DOWN, 4); ev(TDK_EV_BTN_UP, 4); EXPECT("");   // unbound
    // Fn plane: while the Fn key is held, other keys use plane 4; release uses the action resolved at press time
    mk(); set(0, TDK_SRC_BTN(3), TDK_ACT_KEY, 0x04); set(0, TDK_SRC_BTN(4), TDK_ACT_KEY, 0x05); set(0, TDK_SRC_BTN(5), TDK_ACT_FN, 0);
    set(4, TDK_SRC_BTN(3), TDK_ACT_KEY, 0x14); start();
    ev(TDK_EV_BTN_DOWN, 3); ev(TDK_EV_BTN_DOWN, 5); assert(tdk_map_active_layers(&m) == 0x11);
    ev(TDK_EV_BTN_DOWN, 4);                                               // empty in the Fn plane: nothing, no fall-through
    EXPECT("+2:4 ");
    ev(TDK_EV_BTN_UP, 5); assert(tdk_map_active_layers(&m) == 1);
    ev(TDK_EV_BTN_UP, 3); ev(TDK_EV_BTN_UP, 4); EXPECT("-2:4 ");              // key 3 was pressed as the plain key and released as such
    ev(TDK_EV_BTN_DOWN, 5); ev(TDK_EV_BTN_DOWN, 3); EXPECT("+2:14 ");         // now the Fn hotkey
    ev(TDK_EV_BTN_UP, 5); ev(TDK_EV_BTN_UP, 3); EXPECT("-2:14 ");            // Fn let go first, still releases the Fn action
    ev(TDK_EV_BTN_DOWN, 5); ev(TDK_EV_BTN_UP, 5); EXPECT("");                // Fn alone does nothing
    // only one Fn at a time: a second Fn key pressed while Fn is held is just an (empty) Fn-plane key
    mk(); set(0, 1, TDK_ACT_FN, 0); set(0, 2, TDK_ACT_FN, 0); start();
    ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_DOWN, 2); ev(TDK_EV_BTN_UP, 1); assert(tdk_map_active_layers(&m) == 1); ev(TDK_EV_BTN_UP, 2); assert(tdk_map_active_layers(&m) == 1);
    // layers stand alone; GO and STEP (wrapping) change the layer; Fn plane can switch layers
    mk(); set(0, 1, TDK_ACT_LAYER_GO, 2); set(0, 3, TDK_ACT_KEY, 0x04); set(2, 3, TDK_ACT_KEY, 0x24); set(1, 3, TDK_ACT_KEY, 0x14);
    set(0, 2, TDK_ACT_FN, 0); set(4, 1, TDK_ACT_LAYER_STEP, 1); set(4, 2, TDK_ACT_LAYER_STEP, 0); set(2, 2, TDK_ACT_FN, 0); set(3, 2, TDK_ACT_FN, 0); start();
    ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_UP, 1); assert(tdk_map_active_layers(&m) == 4);
    ev(TDK_EV_BTN_DOWN, 3); ev(TDK_EV_BTN_UP, 3); EXPECT("+2:24 -2:24 ");
    ev(TDK_EV_BTN_DOWN, 4); ev(TDK_EV_BTN_UP, 4); EXPECT("");               // layer 2 has nothing on pin 4's key: empty means empty
    ev(TDK_EV_BTN_DOWN, 2); ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_UP, 1); ev(TDK_EV_BTN_UP, 2); assert(tdk_map_active_layers(&m) == 8);   // Fn + next: layer 3
    ev(TDK_EV_BTN_DOWN, 2); ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_UP, 1); ev(TDK_EV_BTN_UP, 2); assert(tdk_map_active_layers(&m) == 1);   // wraps to 0
    ev(TDK_EV_BTN_DOWN, 2); ev(TDK_EV_BTN_DOWN, 2); ev(TDK_EV_BTN_UP, 2); assert(tdk_map_active_layers(&m) == 1);   // a duplicate Fn down does not leak a count
    // an encoder is a tap: press then release; an Fn on a tap does nothing
    mk(); set(0, TDK_SRC_CW(5), TDK_ACT_WHEEL, 1); set(0, TDK_SRC_CCW(5), TDK_ACT_WHEEL, (uint16_t)-1); set(0, TDK_SRC_CW(6), TDK_ACT_FN, 0); start();
    ev(TDK_EV_ENC_CW, 5); ev(TDK_EV_ENC_CCW, 5); EXPECT("+4:1 -4:1 +4:ffff -4:ffff ");
    ev(TDK_EV_ENC_CW, 6); assert(tdk_map_active_layers(&m) == 1);
    // release_all lets go of everything held
    mk(); set(0, 1, TDK_ACT_KEY, 4); set(0, 2, TDK_ACT_MOUSE_BTN, 1); start();
    ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_DOWN, 2); EXPECT("+2:4 +3:1 "); tdk_map_release_all(&m); EXPECT("-2:4 -3:1 ");
    ev(TDK_EV_BTN_UP, 1); EXPECT("");   // nothing left to release
    // a duplicate down releases the old one first
    ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_DOWN, 1); EXPECT("+2:4 -2:4 +2:4 ");
    // analog events and bad pins are ignored
    ev(TDK_EV_ANALOG, 1); tdk_map_event(&m, (tdk_ev_t){ .type = TDK_EV_BTN_DOWN, .pin = 99 }, tnow); EXPECT("");
}

static void t_hold(void)
{
    // tap = key 4, long press = key 5 (threshold 250 ms)
    mk(); set(0, 1, TDK_ACT_KEY, 4); sethold(0, 1, TDK_ACT_KEY, 5); start();
    ev(TDK_EV_BTN_DOWN, 1); wait(100); EXPECT("");                         // still waiting
    ev(TDK_EV_BTN_UP, 1); EXPECT("+2:4 -2:4 ");                            // released early: a tap
    ev(TDK_EV_BTN_DOWN, 1); wait(260); EXPECT("+2:5 ");                    // held long enough: the long-press action, held
    ev(TDK_EV_BTN_UP, 1); EXPECT("-2:5 ");
    // another key while waiting: a plain action settles as a tap first, then the other key goes on
    set(0, 2, TDK_ACT_KEY, 6); ev(TDK_EV_BTN_DOWN, 1); wait(50); ev(TDK_EV_BTN_DOWN, 2); EXPECT("+2:4 +2:6 ");
    ev(TDK_EV_BTN_UP, 1); ev(TDK_EV_BTN_UP, 2); EXPECT("-2:4 -2:6 ");
    // Fn as the long press: tap = key, hold = Fn; another key pressed while waiting settles as Fn at once and uses the Fn plane
    mk(); set(0, 1, TDK_ACT_KEY, 4); sethold(0, 1, TDK_ACT_FN, 0); set(0, 2, TDK_ACT_KEY, 6); set(4, 2, TDK_ACT_KEY, 0x16); start();
    ev(TDK_EV_BTN_DOWN, 1); wait(30); ev(TDK_EV_BTN_DOWN, 2); EXPECT("+2:16 "); assert(tdk_map_active_layers(&m) == 0x11);
    ev(TDK_EV_BTN_UP, 2); ev(TDK_EV_BTN_UP, 1); EXPECT("-2:16 "); assert(tdk_map_active_layers(&m) == 1);
    ev(TDK_EV_BTN_DOWN, 1); wait(300); assert(tdk_map_active_layers(&m) == 0x11); ev(TDK_EV_BTN_UP, 1); assert(tdk_map_active_layers(&m) == 1); EXPECT("");   // timed out: Fn
    ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_UP, 1); EXPECT("+2:4 -2:4 ");
    // modifier-only long press (ctrl) settles at once on another key: a home-row style modifier
    mk(); set(0, 1, TDK_ACT_KEY, 4); sethold(0, 1, TDK_ACT_KEY, 0x0100); set(0, 2, TDK_ACT_KEY, 6); start();
    ev(TDK_EV_BTN_DOWN, 1); ev(TDK_EV_BTN_DOWN, 2); EXPECT("+2:100 +2:6 ");
    // a long press that is a layer jump, and release_all drops a waiting button
    mk(); sethold(0, 1, TDK_ACT_LAYER_GO, 2); start();
    ev(TDK_EV_BTN_DOWN, 1); wait(300); assert(tdk_map_active_layers(&m) == 4); EXPECT("");
    mk(); set(0, 1, TDK_ACT_KEY, 4); sethold(0, 1, TDK_ACT_KEY, 5); start();
    ev(TDK_EV_BTN_DOWN, 1); tdk_map_release_all(&m); wait(400); EXPECT("");
    // the threshold comes from the pin
    mk(); set(0, 1, TDK_ACT_KEY, 4); sethold(0, 1, TDK_ACT_KEY, 5); c.hold_ms10[1] = 60; start();
    ev(TDK_EV_BTN_DOWN, 1); wait(500); EXPECT(""); wait(120); EXPECT("+2:5 ");
    ev(TDK_EV_BTN_UP, 1); log_[0] = 0;
    // an encoder turn never waits
    mk(); set(0, TDK_SRC_CW(5), TDK_ACT_WHEEL, 1); start(); ev(TDK_EV_ENC_CW, 5); EXPECT("+4:1 -4:1 ");
}

static void t_validate_new(void)
{
    tdk_config_t b, out;
    tdk_config_default(&c);
    c.pins[5] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 }; tdk_config_finalize(&c);
    b = c; b.hold[0][5] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 5 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);                 // pin 5 is a button
    b = c; b.hold[0][3] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 5 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);                // pin 3 is unused
    b = c; b.hold[0][5] = (tdk_action_t){ .type = TDK_ACT_FN }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b = c; b.hold[TDK_PLANE_FN][5] = (tdk_action_t){ .type = TDK_ACT_FN }; tdk_config_finalize(&b);   // Fn inside the Fn plane
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.hold[TDK_PLANE_FN][5] = (tdk_action_t){ .type = TDK_ACT_TYPE_TEXT }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b = c; b.hold_ms10[2] = 4; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.keymap[TDK_PLANE_FN][3] = (tdk_action_t){ .type = TDK_ACT_HOST, .param = 2 }; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b = c; b.keymap[TDK_PLANE_FN][3] = (tdk_action_t){ .type = TDK_ACT_HOST, .param = 3 }; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b = c; b.keymap[1][3] = (tdk_action_t){ .type = TDK_ACT_HOST, .param = 0 }; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    // analog: mouse needs a speed, keys need press-type actions
    b = c; b.pins[4].role = TDK_ROLE_ANALOG; b.analog[4] = (tdk_analog_cfg_t){ .target = TDK_TARGET_MOUSE_X, .in_max = 4095, .in_center = 2048 }; b.analog2[4].rate = 600; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b.analog2[4].rate = 0; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b.analog2[4].rate = 2001; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b.analog2[4].rate = 600; b.analog2[4].curve = 2; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b.analog2[4].curve = 1; b.analog[4].target = TDK_TARGET_KEYS; b.analog2[4].neg = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 4 }; b.analog2[4].pos = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 7 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b.analog2[4].pos = (tdk_action_t){ .type = TDK_ACT_FN }; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
}

static void t_aout(void)
{
    tdk_analog2_t cfg = { .rate = 600 };
    tdk_aout_t st = { 0 };
    int tot = 0;
    for (int i = 0; i < 100; i++) tot += tdk_aout_rate(&cfg, &st, 32767, 10);   // 1 s at full deflection = 600 counts
    assert(tot == 600);
    memset(&st, 0, sizeof st); tot = 0;
    for (int i = 0; i < 100; i++) tot += tdk_aout_rate(&cfg, &st, -16384, 10);   // half deflection, negative: -300 in a second
    assert(tot <= -299 && tot >= -300);
    memset(&st, 0, sizeof st); tot = 0;
    for (int i = 0; i < 1000; i++) tot += tdk_aout_rate(&cfg, &st, 330, 10);     // a feather touch (1%) still moves: ~60 in 10 s
    assert(tot >= 58 && tot <= 61);
    cfg.curve = 1; memset(&st, 0, sizeof st); tot = 0;
    for (int i = 0; i < 100; i++) tot += tdk_aout_rate(&cfg, &st, 16384, 10);    // soft curve: half deflection = a quarter of the speed
    assert(tot >= 149 && tot <= 150);
    assert(tdk_aout_rate(&cfg, &st, 0, 10) == 0);
    tdk_aout_t k = { 0 };
    assert(tdk_aout_keys(&k, 10000) == 0);          // 30%: nothing
    assert(tdk_aout_keys(&k, 20000) == 2);          // 61%: positive
    assert(tdk_aout_keys(&k, 15000) == 2);          // 46%: still pressed (hysteresis)
    assert(tdk_aout_keys(&k, 12000) == 0);          // 37%: let go
    assert(tdk_aout_keys(&k, -25000) == 1);
    assert(tdk_aout_keys(&k, 25000) == 2);          // flipped side in one step
}

static void t_typer(void)
{
    uint16_t p;
    assert(tdk_ascii_key('a', &p) == 0 && p == 0x04);
    assert(tdk_ascii_key('Z', &p) == 0 && p == 0x021D);
    assert(tdk_ascii_key('0', &p) == 0 && p == 0x27 && tdk_ascii_key('1', &p) == 0 && p == 0x1E);
    assert(tdk_ascii_key(':', &p) == 0 && p == 0x0233 && tdk_ascii_key('/', &p) == 0 && p == 0x38 && tdk_ascii_key('.', &p) == 0 && p == 0x37);
    assert(tdk_ascii_key('(', &p) == 0 && p == 0x0226 && tdk_ascii_key(')', &p) == 0 && p == 0x0227 && tdk_ascii_key('_', &p) == 0 && p == 0x022D);
    assert(tdk_ascii_key(' ', &p) == 0 && p == 0x2C && tdk_ascii_key('\n', &p) == -1 && tdk_ascii_key(0, &p) == -1);
    for (int ch = 0x20; ch < 0x7f; ch++) assert(tdk_ascii_key((char)ch, &p) == 0);
    tdk_typer_t t; tdk_action_t a; int pr;
    tdk_typer_start(&t, "aab");   // press a, release a, press a (repeat needs the release between), release, press b, release
    int seq[6] = { 0x04, 0x04, 0x04, 0x04, 0x05, 0x05 }, k = 0;
    while (tdk_typer_step(&t, &a, &pr)) { assert(k < 6 && a.type == TDK_ACT_KEY && a.param == seq[k] && pr == (k % 2 == 0)); k++; }
    assert(k == 6 && !tdk_typer_active(&t));
    tdk_typer_start(&t, ""); assert(!tdk_typer_active(&t));
    tdk_typer_start(&t, "xy"); tdk_typer_step(&t, &a, &pr); tdk_typer_stop(&t); assert(!tdk_typer_step(&t, &a, &pr));
}

static void mxrow(tdk_config_t *x, int pin, int role, int pos) { x->pins[pin] = (tdk_pin_cfg_t){ .role = (uint8_t)role, .peer = (uint8_t)pos, .debounce_ms = 5 }; }
static void t_matrix_cfg(void)
{
    tdk_config_default(&c);
    mxrow(&c, 0, TDK_ROLE_MROW, 0); mxrow(&c, 1, TDK_ROLE_MROW, 1); mxrow(&c, 2, TDK_ROLE_MCOL, 0); mxrow(&c, 3, TDK_ROLE_MCOL, 1); mxrow(&c, 4, TDK_ROLE_MCOL, 2);
    c.pins[0].pull = c.pins[1].pull = c.pins[2].pull = c.pins[3].pull = c.pins[4].pull = TDK_PULL_NONE;
    tdk_config_finalize(&c);
    tdk_config_t out; char err[96];
    // the matrix keys are sources too: key row 1 column 2 = button index NPINS + 10, source 3N + 10
    int b = TDK_NPINS + 10; assert(TDK_SRC_BTN(b) == 3 * TDK_NPINS + 10 && TDK_SRC_BTN(5) == 5);
    c.keymap[0][TDK_SRC_BTN(b)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 0x0B };
    c.hold[0][b] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 0x0C }; c.hold_ms10[b] = 20;
    c.layout.cols = 3; c.layout.rows = 2; c.layout.pos[b].col = 2; c.layout.pos[b].row = 1;
    tdk_config_finalize(&c);
    assert(tdk_config_check(&c, sizeof c, &out, err, sizeof err) == 0);
    assert(out.pins[0].role == TDK_ROLE_MROW && out.hold[0][b].param == 0x0C && out.layout.pos[b].row == 1);
    // long press on a crossing that does not exist (the matrix is 2 x 3) is refused
    tdk_config_t x = c; x.hold[0][TDK_NPINS + 3 * 8 + 1] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 4 }; tdk_config_finalize(&x);
    assert(tdk_config_check(&x, sizeof x, &out, err, sizeof err) == -1);
    x = c; x.hold[0][TDK_NPINS + 5] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 4 }; tdk_config_finalize(&x);   // row 0, column 5: no such column
    assert(tdk_config_check(&x, sizeof x, &out, err, sizeof err) == -1);
    x = c; x.mx_mode = 9; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out, err, sizeof err) == -1);
    x = c; x.mx_debounce = 0; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out, err, sizeof err) == -1);
    x = c; x.pins[4].role = TDK_ROLE_UNUSED; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out, err, sizeof err) == -1);   // gap in the column numbers
    // through the mapper: a tap, a long press, and a layer change from a matrix key
    start(); log_[0] = 0; tnow = 1000;
    ev(TDK_EV_BTN_DOWN, b); wait(100); ev(TDK_EV_BTN_UP, b); EXPECT("+2:b -2:b ");              // short: the tap action (press and release)
    ev(TDK_EV_BTN_DOWN, b); wait(300); EXPECT("+2:c "); ev(TDK_EV_BTN_UP, b); EXPECT("-2:c ");  // held 200 ms+: the long-press action
    c.keymap[0][TDK_SRC_BTN(TDK_NPINS + 0)] = (tdk_action_t){ .type = TDK_ACT_LAYER_GO, .param = 2 };
    c.keymap[2][TDK_SRC_BTN(TDK_NPINS + 1)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 0x14 };
    start(); ev(TDK_EV_BTN_DOWN, TDK_NPINS + 0); ev(TDK_EV_BTN_UP, TDK_NPINS + 0); ev(TDK_EV_BTN_DOWN, TDK_NPINS + 1); EXPECT("+2:14 "); ev(TDK_EV_BTN_UP, TDK_NPINS + 1); EXPECT("-2:14 ");
    ev(TDK_EV_BTN_DOWN, TDK_NBTN); EXPECT("");   // outside the button space
}

// two pins that are neither BOOT nor the LED, so a test can use them as keys, switch positions or infrared pins
static int free_pin(int k)
{
    for (int i = 0, seen = 0; i < TDK_NPINS; i++) {
        int g = tdk_pin_info[i].gpio;
        if (g == tdk_chip_defaults.boot_gpio || g == tdk_chip_defaults.led_gpio || (tdk_pin_info[i].flags & TDK_PINF_INPUT_ONLY)) continue;
        if (seen++ == k) return i;
    }
    return -1;
}

static void t_v7(void)
{
    char err[96]; tdk_config_t x, out2;
    tdk_config_default(&c);
    assert(c.ir_tx_gpio == 0xFF && c.ir_rx_gpio == 0xFF && (c.led_flags & (TDK_LEDF_LAYER | TDK_LEDF_TRIGGER | TDK_LEDF_NOIDLE)) == (TDK_LEDF_LAYER | TDK_LEDF_TRIGGER | TDK_LEDF_NOIDLE));
    int a = free_pin(0), b = free_pin(1), d = free_pin(2);
    // an IR key needs a transmit pin, a valid slot and a valid repeat time
    x = c; x.keymap[0][TDK_SRC_BTN(a)] = (tdk_action_t){ .type = TDK_ACT_IR, .param = 3 }; tdk_config_finalize(&x);
    assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1 && strstr(err, "transmit"));
    x.pins[a] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 };
    x.ir_tx_gpio = (uint8_t)tdk_pin_info[b].gpio; tdk_config_finalize(&x);
    assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == 0);
    x.keymap[0][TDK_SRC_BTN(a)].param = TDK_NIR; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);       // no such slot
    x.keymap[0][TDK_SRC_BTN(a)].param = (uint16_t)((12 << 8) | 2); tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == 0);   // repeat every 120 ms
    x.keymap[0][TDK_SRC_BTN(a)].param = (uint16_t)((3 << 8) | 2); tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);    // 30 ms is too fast
    x.keymap[0][TDK_SRC_BTN(a)].param = (uint16_t)((101 << 8) | 2); tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    // the long-press action may be an IR signal too, but needs the pin as well
    x = c; x.pins[a] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 }; x.hold[0][a] = (tdk_action_t){ .type = TDK_ACT_IR, .param = 1 }; tdk_config_finalize(&x);
    assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    // the infrared pins: not a key, not the LED or BOOT, not both the same, not an unknown GPIO; the receiver may sit on an input-only pin, the transmitter may not
    x = c; x.ir_tx_gpio = (uint8_t)tdk_pin_info[a].gpio; x.ir_rx_gpio = (uint8_t)tdk_pin_info[b].gpio; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == 0);
    x.ir_rx_gpio = x.ir_tx_gpio; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    x.ir_rx_gpio = 0xFF; x.pins[a] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 }; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    x = c; x.ir_tx_gpio = tdk_chip_defaults.boot_gpio; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    x = c; x.ir_tx_gpio = 49; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    // LED flags: bit 7 is not defined
    x = c; x.led_flags |= 0x80; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    // selector switch: layers 2..4 (peer 1..3), each once; it is not a key
    x = c;
    x.pins[a] = (tdk_pin_cfg_t){ .role = TDK_ROLE_SWITCH, .pull = TDK_PULL_UP, .debounce_ms = 5, .peer = 1 };
    x.pins[b] = (tdk_pin_cfg_t){ .role = TDK_ROLE_SWITCH, .pull = TDK_PULL_UP, .debounce_ms = 5, .peer = 2 };
    tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == 0);
    x.pins[b].peer = 1; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1 && strstr(err, "same layer"));
    x.pins[b].peer = 0; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    x.pins[b].peer = 4; tdk_config_finalize(&x); assert(tdk_config_check(&x, sizeof x, &out2, err, sizeof err) == -1);
    // the mapper: positions set the layer; the highest active one wins; none = layer 0; a switch makes no output
    tdk_config_default(&c);
    c.pins[a] = (tdk_pin_cfg_t){ .role = TDK_ROLE_SWITCH, .pull = TDK_PULL_UP, .debounce_ms = 5, .peer = 1 };
    c.pins[b] = (tdk_pin_cfg_t){ .role = TDK_ROLE_SWITCH, .pull = TDK_PULL_UP, .debounce_ms = 5, .peer = 2 };
    c.pins[d] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 };
    c.keymap[0][TDK_SRC_BTN(d)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 4 };
    c.keymap[1][TDK_SRC_BTN(d)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 5 };
    c.keymap[2][TDK_SRC_BTN(d)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 6 };
    tdk_config_finalize(&c);
    start(); log_[0] = 0;
    ev(TDK_EV_BTN_DOWN, a); assert(m.layer == 1); EXPECT("");
    ev(TDK_EV_BTN_DOWN, d); ev(TDK_EV_BTN_UP, d); EXPECT("+2:5 -2:5 ");
    ev(TDK_EV_BTN_DOWN, b); assert(m.layer == 2);
    ev(TDK_EV_BTN_UP, b); assert(m.layer == 1);
    ev(TDK_EV_BTN_UP, a); assert(m.layer == 0);
    ev(TDK_EV_BTN_DOWN, d); ev(TDK_EV_BTN_UP, d); EXPECT("+2:4 -2:4 ");
    ev(TDK_EV_BTN_DOWN, a); ev(TDK_EV_BTN_DOWN, b); ev(TDK_EV_BTN_UP, b); ev(TDK_EV_BTN_UP, a); assert(m.layer == 0);
    // a key can still change the layer afterwards: the last change wins
    ev(TDK_EV_BTN_DOWN, a); assert(m.layer == 1);
}

static void t_one_key(void)
{
    tdk_config_t out; char err[96];
    int a = free_pin(0), b = free_pin(1);
    tdk_config_default(&c);
    c.pins[a] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 };
    c.pins[b] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 };
    c.keymap[0][TDK_SRC_BTN(a)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 4 };
    c.keymap[0][TDK_SRC_BTN(b)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 5 };
    c.input_flags = TDK_INF_ONE_KEY; tdk_config_finalize(&c);
    assert(tdk_config_check(&c, sizeof c, &out, err, sizeof err) == 0);
    start(); log_[0] = 0;
    ev(TDK_EV_BTN_DOWN, a); ev(TDK_EV_BTN_DOWN, b); EXPECT("+2:4 ");                 // the first wins, the second does nothing
    ev(TDK_EV_BTN_UP, b); EXPECT("");                                                  // its release does nothing either
    ev(TDK_EV_BTN_DOWN, b); EXPECT("");
    ev(TDK_EV_BTN_UP, a); EXPECT("-2:4 ");
    ev(TDK_EV_BTN_UP, b); EXPECT("");
    ev(TDK_EV_BTN_DOWN, b); ev(TDK_EV_BTN_UP, b); EXPECT("+2:5 -2:5 ");                // free again: any key works
    c.input_flags = 0; tdk_config_finalize(&c); start(); log_[0] = 0;                   // off: both at once
    ev(TDK_EV_BTN_DOWN, a); ev(TDK_EV_BTN_DOWN, b); EXPECT("+2:4 +2:5 ");
    // Fn needs a second key, so it is refused; so is an unknown flag
    c.input_flags = TDK_INF_ONE_KEY; c.keymap[0][TDK_SRC_BTN(a)] = (tdk_action_t){ .type = TDK_ACT_FN }; tdk_config_finalize(&c);
    assert(tdk_config_check(&c, sizeof c, &out, err, sizeof err) == -1 && strstr(err, "Fn"));
    c.keymap[0][TDK_SRC_BTN(a)] = (tdk_action_t){ 0 }; c.input_flags = 2; tdk_config_finalize(&c);
    assert(tdk_config_check(&c, sizeof c, &out, err, sizeof err) == -1 && strstr(err, "input flags"));
}

static void t_led_pattern(void)
{
    tdk_lp_t p; memset(&p, 0, sizeof p);
    assert(tdk_lp_state(&p, 0) == -1);                                 // idle
    tdk_lp_layer(&p, 1000, 1);                                          // 1 long + 2 short
    assert(tdk_lp_state(&p, 1000) == 1 && tdk_lp_state(&p, 1399) == 1);  // long on 400 ms
    assert(tdk_lp_state(&p, 1400) == 0 && tdk_lp_state(&p, 1649) == 0);  // off 250 ms
    assert(tdk_lp_state(&p, 1650) == 1 && tdk_lp_state(&p, 1749) == 1);  // first short on 100 ms
    assert(tdk_lp_state(&p, 1750) == 0 && tdk_lp_state(&p, 1929) == 0);
    assert(tdk_lp_state(&p, 1930) == 1);                                // second short
    tdk_lp_flash(&p, 1940); assert(tdk_lp_state(&p, 1940) == 1);          // a flash does not cut the layer pattern: still the second short
    assert(tdk_lp_state(&p, 2030) == 0);
    assert(tdk_lp_state(&p, 5000) == -1);                              // finished
    tdk_lp_flash(&p, 6000); assert(tdk_lp_state(&p, 6000) == 1 && tdk_lp_state(&p, 6079) == 1 && tdk_lp_state(&p, 6080) == 0 && tdk_lp_state(&p, 6200) == -1);
    tdk_lp_layer(&p, 0, 9); assert(p.n == 5);                           // clamped: 1 long + 4 short
    tdk_lp_layer(&p, 0, -1); assert(p.n == 2);
}

int main(void)
{
    t_v7(); t_one_key(); t_led_pattern();
    t_matrix_cfg();
    t_default_and_roundtrip(); t_rejects(); t_layout(); t_analog_map(); t_mapper(); t_hold(); t_validate_new(); t_aout(); t_typer();
    puts("config + mapper: all tests passed");
    return 0;
}
