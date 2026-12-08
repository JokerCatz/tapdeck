// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/hid_state.h"

typedef struct { uint8_t id, len, d[17]; } rpt_t;
static rpt_t out[64]; static int n;
static void emit(void *x, uint8_t id, const uint8_t *d, uint8_t len) { (void)x; assert(n < 64 && len <= 17); out[n].id = id; out[n].len = len; memcpy(out[n].d, d, len); n++; }
static tdk_hid_t h;
static void start(void) { n = 0; tdk_hid_init(&h, emit, NULL); }
static tdk_action_t A(int type, int param) { return (tdk_action_t){ .type = (uint8_t)type, .param = (uint16_t)param }; }

static void t_keyboard(void)
{
    start();
    tdk_hid_press(&h, A(TDK_ACT_KEY, 0x04));
    assert(n == 1 && out[0].id == TDK_RPT_KB && out[0].len == 8 && out[0].d[0] == 0 && out[0].d[2] == 0x04 && out[0].d[3] == 0);
    tdk_hid_press(&h, A(TDK_ACT_KEY, 0x0205));   // shift + b
    assert(out[1].d[0] == 0x02 && out[1].d[2] == 0x04 && out[1].d[3] == 0x05);
    tdk_hid_release(&h, A(TDK_ACT_KEY, 0x04));   // key list compacts, order kept
    assert(out[2].d[2] == 0x05 && out[2].d[3] == 0 && out[2].d[0] == 0x02);
    tdk_hid_release(&h, A(TDK_ACT_KEY, 0x0205));
    assert(out[3].d[0] == 0 && out[3].d[2] == 0);
    // modifier only, two sources on the same key (refcount), 7th key ignored
    start();
    tdk_hid_press(&h, A(TDK_ACT_KEY, 0x0100)); assert(out[0].d[0] == 0x01 && out[0].d[2] == 0);
    tdk_hid_press(&h, A(TDK_ACT_KEY, 0x04)); tdk_hid_press(&h, A(TDK_ACT_KEY, 0x04)); tdk_hid_release(&h, A(TDK_ACT_KEY, 0x04));
    assert(out[n - 1].d[2] == 0x04);   // still held by the second source
    tdk_hid_release(&h, A(TDK_ACT_KEY, 0x04)); assert(out[n - 1].d[2] == 0);
    for (int k = 0; k < 7; k++) tdk_hid_press(&h, A(TDK_ACT_KEY, 0x10 + k));
    assert(out[n - 1].d[7] == 0x15 && out[n - 1].d[1] == 0);   // keys 0x10..0x15 reported, 0x16 dropped
    tdk_hid_release(&h, A(TDK_ACT_KEY, 0x16));                  // releasing a dropped key must not disturb the list
    assert(out[n - 1].d[2] == 0x10 && out[n - 1].d[7] == 0x15);
    // right-hand modifier bit
    start(); tdk_hid_press(&h, A(TDK_ACT_KEY, 0x8000)); assert(out[0].d[0] == 0x80);
}
static void t_mouse_consumer(void)
{
    start();
    tdk_hid_press(&h, A(TDK_ACT_MOUSE_BTN, 0x03));
    assert(out[0].id == TDK_RPT_MOUSE && out[0].len == 5 && out[0].d[0] == 0x03);
    tdk_hid_press(&h, A(TDK_ACT_WHEEL, (uint16_t)-1)); assert(out[1].d[0] == 0x03 && out[1].d[3] == 0xFF);   // buttons stay down while wheeling
    tdk_hid_release(&h, A(TDK_ACT_WHEEL, (uint16_t)-1)); assert(n == 2);                                       // no report on wheel release
    tdk_hid_press(&h, A(TDK_ACT_HWHEEL, 2)); assert(out[2].d[3] == 0 && out[2].d[4] == 2);
    tdk_hid_release(&h, A(TDK_ACT_MOUSE_BTN, 0x03)); assert(out[3].d[0] == 0 && out[3].d[3] == 0 && out[3].d[4] == 0);
    tdk_hid_press(&h, A(TDK_ACT_CONSUMER, 0xE9)); assert(out[4].id == TDK_RPT_CONSUMER && out[4].d[0] == 0xE9 && out[4].d[1] == 0);
    tdk_hid_press(&h, A(TDK_ACT_CONSUMER, 0x1CD));
    tdk_hid_release(&h, A(TDK_ACT_CONSUMER, 0xE9)); assert(n == 6);          // not the current one: nothing sent
    tdk_hid_release(&h, A(TDK_ACT_CONSUMER, 0x1CD)); assert(out[n - 1].d[0] == 0 && out[n - 1].d[1] == 0);
}
static void t_mouse_move(void)
{
    start();
    tdk_hid_mouse_move(&h, 5, -3, 0, 0); assert(n == 1 && out[0].id == TDK_RPT_MOUSE && out[0].d[1] == 5 && out[0].d[2] == 0xFD && out[0].d[3] == 0);
    tdk_hid_press(&h, A(TDK_ACT_MOUSE_BTN, 1)); tdk_hid_mouse_move(&h, 0, 0, 2, 1); assert(out[n - 1].d[0] == 1 && out[n - 1].d[3] == 2 && out[n - 1].d[4] == 1);   // buttons stay down
    n = 0; tdk_hid_mouse_move(&h, 300, 0, 0, 0); assert(n == 3 && out[0].d[1] == 127 && out[1].d[1] == 127 && out[2].d[1] == 46);   // big steps are split
    n = 0; tdk_hid_mouse_move(&h, 0, 0, 0, 0); assert(n == 0);
    start(); tdk_hid_set_mode(&h, 1); tdk_hid_mouse_move(&h, 5, 5, 0, 0); assert(n == 0);   // not in XInput mode
}
static int16_t ax(const rpt_t *r, int k) { return (int16_t)(r->d[5 + 2 * k] | (r->d[6 + 2 * k] << 8)); }
static void t_gamepad(void)
{
    start();
    tdk_hid_press(&h, A(TDK_ACT_GP_BTN, 1)); tdk_hid_press(&h, A(TDK_ACT_GP_BTN, 32));
    assert(out[1].id == TDK_RPT_GAMEPAD && out[1].len == 17 && out[1].d[0] == 0x01 && out[1].d[3] == 0x80);
    tdk_hid_release(&h, A(TDK_ACT_GP_BTN, 1)); assert(out[2].d[0] == 0 && out[2].d[3] == 0x80);
    // hat: up, up+right, cancel of opposites, back to neutral
    start();
    tdk_hid_press(&h, A(TDK_ACT_GP_HAT, 1)); assert(out[0].d[4] == 1);
    tdk_hid_press(&h, A(TDK_ACT_GP_HAT, 2)); assert(out[1].d[4] == 2);
    tdk_hid_press(&h, A(TDK_ACT_GP_HAT, 4)); assert(out[2].d[4] == 3);   // up cancels down: right only
    tdk_hid_release(&h, A(TDK_ACT_GP_HAT, 4)); tdk_hid_release(&h, A(TDK_ACT_GP_HAT, 1)); assert(out[n - 1].d[4] == 3);
    tdk_hid_release(&h, A(TDK_ACT_GP_HAT, 2)); assert(out[n - 1].d[4] == 0);
    // digital axis, analog axis, clamping, triggers never negative
    start();
    tdk_hid_press(&h, A(TDK_ACT_GP_AXIS, (0 << 8) | 0x7F)); assert(ax(&out[0], 0) == 127 * 258);
    tdk_hid_press(&h, A(TDK_ACT_GP_AXIS, (1 << 8) | 0x81)); assert(ax(&out[1], 1) == -127 * 258);
    tdk_hid_release(&h, A(TDK_ACT_GP_AXIS, (0 << 8) | 0x7F)); assert(ax(&out[2], 0) == 0 && ax(&out[2], 1) == -127 * 258);
    tdk_hid_set_axis(&h, 2, 20000); assert(n == 3);          // analog is deferred until flush
    tdk_hid_set_axis(&h, 2, 30000); tdk_hid_flush(&h); assert(n == 4 && ax(&out[3], 2) == 30000);
    tdk_hid_flush(&h); assert(n == 4);                       // nothing changed
    tdk_hid_set_axis(&h, 2, 30000); tdk_hid_flush(&h); assert(n == 4);   // same value
    tdk_hid_press(&h, A(TDK_ACT_GP_AXIS, (2 << 8) | 0x7F)); assert(ax(&out[n - 1], 2) == 32767);   // 30000 + 32766 clamps
    tdk_hid_press(&h, A(TDK_ACT_GP_AXIS, (4 << 8) | 0x81)); assert(ax(&out[n - 1], 4) == 0);       // negative on a trigger is 0
    tdk_hid_set_axis(&h, 5, 32767); tdk_hid_flush(&h); assert(ax(&out[n - 1], 5) == 32767);
    tdk_hid_set_axis(&h, 9, 1); tdk_hid_set_axis(&h, -1, 1);   // out of range ignored
}
static void t_resend_reset(void)
{
    start(); tdk_hid_press(&h, A(TDK_ACT_KEY, 0x04)); n = 0;
    tdk_hid_resend_all(&h);
    assert(n == 4 && out[0].id == TDK_RPT_KB && out[0].d[2] == 0x04 && out[1].id == TDK_RPT_MOUSE && out[2].id == TDK_RPT_CONSUMER && out[3].id == TDK_RPT_GAMEPAD);
    n = 0; tdk_hid_reset(&h);
    assert(n == 4 && out[0].d[2] == 0);
}
static void t_descriptor(void)
{
    // structural sanity of the report map: balanced collections and the four report ids in order
    int depth = 0, ids[8], nid = 0;
    for (size_t i = 0; i < sizeof tdk_report_map;) {
        uint8_t b = tdk_report_map[i]; int sz = b & 3; if (sz == 3) sz = 4;
        if (b == 0xA1) depth++;
        if (b == 0xC0) depth--;
        if (b == 0x85) ids[nid++] = tdk_report_map[i + 1];
        assert(depth >= 0);
        i += 1 + (size_t)sz;
    }
    assert(depth == 0 && nid == 4 && ids[0] == 1 && ids[1] == 2 && ids[2] == 3 && ids[3] == 4);
}

static uint16_t u16(const uint8_t *d, int o) { return (uint16_t)(d[o] | (d[o + 1] << 8)); }
static void t_xbox(void)
{
    start(); tdk_hid_set_mode(&h, 1);
    // non-gamepad actions do nothing in XInput mode
    tdk_hid_press(&h, A(TDK_ACT_KEY, 0x04)); tdk_hid_press(&h, A(TDK_ACT_MOUSE_BTN, 1)); tdk_hid_press(&h, A(TDK_ACT_CONSUMER, 0xE9)); tdk_hid_press(&h, A(TDK_ACT_WHEEL, 1));
    assert(n == 0);
    tdk_hid_press(&h, A(TDK_ACT_GP_BTN, 1));                       // A
    assert(n == 1 && out[0].id == TDK_XB_RPT_ID && out[0].len == TDK_XB_RPT_LEN && u16(out[0].d, 13) == 0x0001);
    assert(u16(out[0].d, 0) == 32768 && u16(out[0].d, 2) == 32768 && u16(out[0].d, 4) == 32768 && u16(out[0].d, 6) == 32768 && u16(out[0].d, 8) == 0 && u16(out[0].d, 10) == 0 && out[0].d[12] == 0);
    tdk_hid_press(&h, A(TDK_ACT_GP_BTN, 3)); assert(u16(out[1].d, 13) == 0x0009);   // + X (bit 3)
    tdk_hid_press(&h, A(TDK_ACT_GP_BTN, 11)); assert(u16(out[2].d, 13) == (0x0009 | 0x4000));   // + right stick click
    tdk_hid_press(&h, A(TDK_ACT_GP_BTN, 20)); assert(u16(out[3].d, 13) == (0x0009 | 0x4000));   // no place for button 20
    tdk_hid_press(&h, A(TDK_ACT_GP_HAT, 3)); assert(out[4].d[12] == 2);                          // up + right
    tdk_hid_press(&h, A(TDK_ACT_GP_AXIS, (0 << 8) | 0x7F));       // left stick X full right
    assert(u16(out[5].d, 0) == 32768 + 127 * 258);
    tdk_hid_press(&h, A(TDK_ACT_GP_AXIS, (1 << 8) | 0x81));       // left stick Y full up (negative)
    assert(u16(out[6].d, 2) == 32768 - 127 * 258);
    tdk_hid_set_axis(&h, 4, 32767); tdk_hid_set_axis(&h, 5, 16384); tdk_hid_flush(&h);
    assert(u16(out[n - 1].d, 8) == 1023 && u16(out[n - 1].d, 10) == 16384 * 1023 / 32767);
    tdk_hid_set_axis(&h, 2, 32767); tdk_hid_set_axis(&h, 3, -32767); tdk_hid_flush(&h);
    assert(u16(out[n - 1].d, 4) == 65535 && u16(out[n - 1].d, 6) == 1);
    tdk_hid_release(&h, A(TDK_ACT_GP_BTN, 1)); assert((u16(out[n - 1].d, 13) & 1) == 0);
    n = 0; tdk_hid_resend_all(&h); assert(n == 1 && out[0].id == TDK_XB_RPT_ID);          // a host subscribed: just the one report
    n = 0; tdk_hid_reset(&h); assert(n == 1 && u16(out[0].d, 13) == 0 && h.xbox == 1);   // reset keeps the mode
    // descriptor sanity: balanced, report ids 1 (input) and 3 (output)
    int depth = 0, ids[4], nid = 0;
    for (size_t i = 0; i < sizeof tdk_report_map_xbox;) {
        uint8_t b = tdk_report_map_xbox[i]; int sz = b & 3; if (sz == 3) sz = 4;
        if (b == 0xA1) depth++;
        if (b == 0xC0) depth--;
        if (b == 0x85) ids[nid++] = tdk_report_map_xbox[i + 1];
        assert(depth >= 0);
        i += 1 + (size_t)sz;
    }
    assert(depth == 0 && nid == 2 && ids[0] == 1 && ids[1] == 3);
}

int main(void)
{
    t_xbox();
    t_keyboard(); t_mouse_consumer(); t_mouse_move(); t_gamepad(); t_resend_reset(); t_descriptor();
    puts("hid_state: all tests passed");
    return 0;
}
