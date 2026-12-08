// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/config.h"
#include "../main/mapper.h"

static char err[96];
static tdk_config_t c, out;

static void t_default_and_roundtrip(void)
{
    tdk_config_default(&c);
    assert(sizeof c == 972 && c.size == 972 && c.magic == TDK_CFG_MAGIC);
    assert(tdk_config_check(&c, sizeof c, &out, err, sizeof err) == 0);
    assert(memcmp(&c, &out, sizeof c) == 0);
    // layer 0 BOOT -> 'a'; upper layers transparent; everything else unused
    int boot = 9;
    assert(tdk_pin_info[boot].flags & TDK_PINF_BOOT);
    assert(out.keymap[0][TDK_SRC_BTN(boot)].type == TDK_ACT_KEY && out.keymap[0][TDK_SRC_BTN(boot)].param == 0x04);
    assert(out.keymap[2][5].type == TDK_ACT_NONE && out.keymap[4][5].type == TDK_ACT_NONE);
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
    b = c; b.version = 3; assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "version"));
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
static void ev(int type, int pin) { tdk_map_event(&m, (tdk_ev_t){ .type = (uint8_t)type, .pin = (uint8_t)pin }); }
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
    ev(TDK_EV_ANALOG, 1); tdk_map_event(&m, (tdk_ev_t){ .type = TDK_EV_BTN_DOWN, .pin = 99 }); EXPECT("");
}

int main(void)
{
    t_default_and_roundtrip(); t_rejects(); t_layout(); t_analog_map(); t_mapper();
    puts("config + mapper: all tests passed");
    return 0;
}
