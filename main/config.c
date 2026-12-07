// SPDX-License-Identifier: MIT
#include "config.h"
#include <stdio.h>
#include <string.h>

uint32_t tdk_crc32(const void *buf, size_t len)
{
    const uint8_t *p = buf;
    uint32_t crc = 0xFFFFFFFFu;
    while (len--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void tdk_config_default(tdk_config_t *c)
{
    memset(c, 0, sizeof *c);
    strcpy(c->device_name, "tapdeck");
    for (int l = 1; l < TDK_NLAYERS; l++)
        for (int s = 0; s < TDK_NSRC; s++) c->keymap[l][s].type = TDK_ACT_TRANSPARENT;
    for (int i = 0; i < TDK_NPINS; i++) c->layout.pos[i].col = c->layout.pos[i].row = TDK_UNPLACED;
    for (int i = 0; i < TDK_NPINS; i++) {
        c->analog[i].in_max = TDK_ANALOG_MAX;
        c->analog[i].in_center = 2048;
        c->analog[i].deadzone = 64;
        if (tdk_pin_info[i].flags & TDK_PINF_BOOT) {   // a fresh board must do something visible: BOOT types "a"
            c->pins[i] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5, .name = "BOOT" };
            c->keymap[0][TDK_SRC_BTN(i)] = (tdk_action_t){ .type = TDK_ACT_KEY, .param = 0x04 };
        }
    }
    tdk_config_finalize(c);
}

void tdk_config_finalize(tdk_config_t *c)
{
    c->magic = TDK_CFG_MAGIC;
    c->version = TDK_CFG_VERSION;
    c->size = TDK_CFG_SIZE;
    c->crc = tdk_crc32((const uint8_t *)c + 10, sizeof *c - 10);
}

static int fail(char *err, size_t n, const char *fmt, int a, int b)
{
    if (err && n) snprintf(err, n, fmt, a, b);
    return -1;
}

static int check_action(tdk_action_t a, char *err, size_t n, int layer, int src)
{
    uint16_t p = a.param;
    int8_t lo = (int8_t)(p & 0xFF);
    int ok = 1;
    switch (a.type) {
    case TDK_ACT_NONE: case TDK_ACT_TRANSPARENT: break;
    case TDK_ACT_KEY: ok = ((p & 0xFF) <= 0xE7) && ((p & 0xFF) != 0 || (p >> 8) != 0); break;
    case TDK_ACT_MOUSE_BTN: ok = p >= 1 && p <= 0x1F; break;
    case TDK_ACT_WHEEL: case TDK_ACT_HWHEEL: ok = (int16_t)p != 0 && (int16_t)p >= -127 && (int16_t)p <= 127; break;
    case TDK_ACT_CONSUMER: ok = p >= 1 && p <= 0x3FF; break;
    case TDK_ACT_GP_BTN: ok = p >= 1 && p <= 32; break;
    case TDK_ACT_GP_HAT: ok = p >= 1 && p <= 0xF; break;
    case TDK_ACT_GP_AXIS: ok = (p >> 8) < TDK_NAXES && lo != 0 && lo != -128; break;
    case TDK_ACT_LAYER_MO: case TDK_ACT_LAYER_TG: case TDK_ACT_LAYER_TO: ok = p < TDK_NLAYERS; break;
    default: ok = 0; break;
    }
    if (!ok) return fail(err, n, "layer %d source %d: bad action", layer, src);
    return 0;
}

int tdk_config_check(const void *buf, size_t len, tdk_config_t *out, char *err, size_t errlen)
{
    tdk_config_t c;
    if (len != sizeof c) return fail(err, errlen, "size %d, expected %d", (int)len, (int)sizeof c);
    memcpy(&c, buf, sizeof c);
    if (c.magic != TDK_CFG_MAGIC) return fail(err, errlen, "bad magic %d", c.magic, 0);
    if (c.version != TDK_CFG_VERSION) return fail(err, errlen, "unsupported version %d", c.version, 0);
    if (c.size != TDK_CFG_SIZE) return fail(err, errlen, "bad size field %d", c.size, 0);
    if (c.crc != tdk_crc32((const uint8_t *)&c + 10, sizeof c - 10)) return fail(err, errlen, "crc mismatch", 0, 0);
    int n = 0;
    while (n <= TDK_DEVNAME_LEN && c.device_name[n]) { if ((unsigned char)c.device_name[n] < 0x20 || (unsigned char)c.device_name[n] > 0x7e) return fail(err, errlen, "bad device name", 0, 0); n++; }
    if (n == 0 || n > TDK_DEVNAME_LEN) return fail(err, errlen, "device name length", 0, 0);
    if (c.gamepad_mode > 1) return fail(err, errlen, "bad gamepad mode", 0, 0);
    if (tdk_cfg_validate(c.pins, err, errlen) != 0) return -1;
    for (int l = 0; l < TDK_NLAYERS; l++)
        for (int s = 0; s < TDK_NSRC; s++)
            if (check_action(c.keymap[l][s], err, errlen, l, s) != 0) return -1;
    for (int i = 0; i < TDK_NPINS; i++) {
        const tdk_analog_cfg_t *a = &c.analog[i];
        if (a->target >= TDK_TARGET_COUNT) return fail(err, errlen, "pin %d: bad analog target", i, 0);
        if (a->target == TDK_TARGET_NONE) continue;
        if (c.pins[i].role != TDK_ROLE_ANALOG) return fail(err, errlen, "pin %d: analog binding on a non-analog pin", i, 0);
        if (a->axis >= TDK_NAXES || a->in_min >= a->in_max || a->in_max > TDK_ANALOG_MAX || a->in_center < a->in_min || a->in_center > a->in_max || a->deadzone > 1000)
            return fail(err, errlen, "pin %d: bad analog calibration", i, 0);
    }
    const tdk_layout_t *L = &c.layout;
    if (L->cols > TDK_LAYOUT_MAXCOLS || L->rows > TDK_LAYOUT_MAXROWS) return fail(err, errlen, "layout too large%d%d", 0, 0);
    for (int i = 0; i < TDK_NPINS; i++) {
        if (L->pos[i].col == TDK_UNPLACED && L->pos[i].row == TDK_UNPLACED) continue;
        if (L->pos[i].col >= L->cols || L->pos[i].row >= L->rows) return fail(err, errlen, "pin %d: layout cell outside the grid%d", i, 0);
        for (int j = 0; j < i; j++)
            if (L->pos[j].col == L->pos[i].col && L->pos[j].row == L->pos[i].row) return fail(err, errlen, "pin %d: layout cell already taken by pin %d", i, j);
    }
    if (out) memcpy(out, &c, sizeof c);
    return 0;
}

int16_t tdk_analog_map(const tdk_analog_cfg_t *a, uint16_t raw)
{
    int v = raw, dz = a->deadzone;
    if (a->axis >= 4) {   // trigger: min..max -> 0..32767
        int den = (int)a->in_max - (int)a->in_min - dz;
        int num = v - (int)a->in_min - dz;
        if (num <= 0 || den <= 0) return 0;
        if (num >= den) return 32767;
        return (int16_t)((long)num * 32767 / den);
    }
    int d = v - (int)a->in_center;
    if (d >= -dz && d <= dz) return 0;
    if (d > 0) {
        int den = (int)a->in_max - (int)a->in_center - dz, num = d - dz;
        if (den <= 0 || num >= den) return 32767;
        return (int16_t)((long)num * 32767 / den);
    }
    int den = (int)a->in_center - (int)a->in_min - dz, num = -d - dz;
    if (den <= 0 || num >= den) return -32768;
    return (int16_t)(-(long)num * 32768 / den);
}
