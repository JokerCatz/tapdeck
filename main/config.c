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
    c->boot_gpio = tdk_chip_defaults.boot_gpio; c->led_type = tdk_chip_defaults.led_type; c->led_gpio = tdk_chip_defaults.led_gpio; c->led_flags = tdk_chip_defaults.led_flags | TDK_LEDF_LAYER | TDK_LEDF_TRIGGER | TDK_LEDF_NOIDLE;
    c->ir_tx_gpio = c->ir_rx_gpio = 0xFF;
    strcpy(c->text[0], TDK_DEFAULT_TEXT);
    c->mx_debounce = 5;
    for (int i = 0; i < TDK_NBTN; i++) c->hold_ms10[i] = TDK_HOLD_DEFAULT;
    for (int i = 0; i < TDK_NPINS; i++) c->analog2[i].rate = 600;
    for (int i = 0; i < TDK_NBTN; i++) c->layout.pos[i].col = c->layout.pos[i].row = TDK_UNPLACED;
    for (int i = 0; i < TDK_NPINS; i++) {
        c->analog[i].in_max = TDK_ANALOG_MAX;
        c->analog[i].in_center = 2048;
        c->analog[i].deadzone = 64;
    }
    tdk_config_finalize(c);
}

void tdk_config_finalize(tdk_config_t *c)
{
    c->magic = TDK_CFG_MAGIC;
    c->version = TDK_CFG_VERSION;
    c->chip = (uint8_t)TDK_CHIP;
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
    case TDK_ACT_NONE: break;
    case TDK_ACT_KEY: ok = ((p & 0xFF) <= 0xE7) && ((p & 0xFF) != 0 || (p >> 8) != 0); break;
    case TDK_ACT_MOUSE_BTN: ok = p >= 1 && p <= 0x1F; break;
    case TDK_ACT_WHEEL: case TDK_ACT_HWHEEL: ok = (int16_t)p != 0 && (int16_t)p >= -127 && (int16_t)p <= 127; break;
    case TDK_ACT_CONSUMER: ok = p >= 1 && p <= 0x3FF; break;
    case TDK_ACT_GP_BTN: ok = p >= 1 && p <= 32; break;
    case TDK_ACT_GP_HAT: ok = p >= 1 && p <= 0xF; break;
    case TDK_ACT_GP_AXIS: ok = (p >> 8) < TDK_NAXES && lo != 0 && lo != -128; break;
    case TDK_ACT_FN: ok = p == 0 && layer < TDK_NLAYERS; break;
    case TDK_ACT_LAYER_GO: ok = p < TDK_NLAYERS; break;
    case TDK_ACT_LAYER_STEP: ok = p < 2; break;
    case TDK_ACT_TYPE_TEXT: ok = p < TDK_NTEXT && layer == TDK_PLANE_FN; break;
    case TDK_ACT_HOST: ok = p < TDK_NHOSTS && layer == TDK_PLANE_FN; break;
    case TDK_ACT_IR: ok = (p & 0xFF) < TDK_NIR && ((p >> 8) == 0 || ((p >> 8) >= 5 && (p >> 8) <= 100)); break;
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
    if (c.chip != (uint8_t)TDK_CHIP) return fail(err, errlen, "config is for another chip (%d)", c.chip, 0);
    if (c.crc != tdk_crc32((const uint8_t *)&c + 10, sizeof c - 10)) return fail(err, errlen, "crc mismatch", 0, 0);
    int n = 0;
    while (n <= TDK_DEVNAME_LEN && c.device_name[n]) { if ((unsigned char)c.device_name[n] < 0x20 || (unsigned char)c.device_name[n] > 0x7e) return fail(err, errlen, "bad device name", 0, 0); n++; }
    if (n == 0 || n > TDK_DEVNAME_LEN) return fail(err, errlen, "device name length", 0, 0);
    if (c.gamepad_mode > 1) return fail(err, errlen, "bad gamepad mode", 0, 0);
    if (c.led_type > TDK_LED_WS2812 || ((c.led_flags >> 1) & 7) > 5 || (c.led_flags & 0x80)) return fail(err, errlen, "bad LED settings", 0, 0);
    if (c.led_type != TDK_LED_NONE && (c.led_gpio == 0xFF || c.led_gpio > 48)) return fail(err, errlen, "LED needs a GPIO", 0, 0);
    if (c.boot_gpio != 0xFF && c.boot_gpio > 48) return fail(err, errlen, "bad BOOT GPIO", 0, 0);
    for (int k = 0; k < 2; k++) {   // the infrared pins: transmit (drives an LED or transistor) and receive (learning only)
        int g = k ? c.ir_rx_gpio : c.ir_tx_gpio;
        if (g == 0xFF) continue;
        int ix = tdk_pin_index(g);
        if (ix < 0) return fail(err, errlen, "infrared GPIO %d is not offered by this chip", g, 0);
        if (g == c.boot_gpio || (c.led_type != TDK_LED_NONE && g == c.led_gpio)) return fail(err, errlen, "infrared GPIO %d is the BOOT or LED pin", g, 0);
        if (k == 0 && (tdk_pin_info[ix].flags & TDK_PINF_INPUT_ONLY)) return fail(err, errlen, "infrared transmit on an input-only pin", 0, 0);
        if (c.pins[ix].role != TDK_ROLE_UNUSED) return fail(err, errlen, "infrared GPIO %d is used as a key", g, 0);
    }
    if (c.ir_tx_gpio != 0xFF && c.ir_tx_gpio == c.ir_rx_gpio) return fail(err, errlen, "infrared transmit and receive on one pin", 0, 0);
    for (int i = 0; i < TDK_NPINS; i++) {   // the BOOT and LED pins are not keys; input-only pins have no pull resistors
        int g = tdk_pin_info[i].gpio;
        if (c.pins[i].role != TDK_ROLE_UNUSED && (g == c.boot_gpio || (c.led_type != TDK_LED_NONE && g == c.led_gpio))) return fail(err, errlen, "pin %d is the BOOT or LED pin", i, 0);
        if (c.pins[i].role != TDK_ROLE_UNUSED && (tdk_pin_info[i].flags & TDK_PINF_INPUT_ONLY) && c.pins[i].pull != TDK_PULL_NONE) return fail(err, errlen, "pin %d has no internal pull", i, 0);
    }
    if (c.led_type != TDK_LED_NONE) { int li = tdk_pin_index(c.led_gpio); if (li >= 0 && (tdk_pin_info[li].flags & TDK_PINF_INPUT_ONLY)) return fail(err, errlen, "LED on an input-only pin", 0, 0); }
    if (tdk_cfg_validate(c.pins, err, errlen) != 0) return -1;
    if (tdk_cfg_validate_matrix(c.pins, c.mx_mode, err, errlen) != 0) return -1;
    if (c.mx_debounce < 1 || c.mx_debounce > TDK_DEBOUNCE_MAX) return fail(err, errlen, "bad matrix debounce", 0, 0);
    if (c.input_flags & ~TDK_INF_MASK) return fail(err, errlen, "bad input flags", 0, 0);
    tdk_mx_geom_t mg; tdk_mx_geom(c.pins, c.mx_mode, &mg);
    for (int l = 0; l < TDK_NPLANES; l++)
        for (int s = 0; s < TDK_NSRC; s++) {
            if (check_action(c.keymap[l][s], err, errlen, l, s) != 0) return -1;
            if (c.keymap[l][s].type == TDK_ACT_FN && (c.input_flags & TDK_INF_ONE_KEY)) return fail(err, errlen, "layer %d source %d: Fn key with one-key-at-a-time", l, s);
            if (c.keymap[l][s].type == TDK_ACT_IR && c.ir_tx_gpio == 0xFF) return fail(err, errlen, "layer %d source %d: infrared send without a transmit pin", l, s);
        }
    for (int i = 0; i < TDK_NPINS; i++) {
        const tdk_analog_cfg_t *a = &c.analog[i];
        if (a->target >= TDK_TARGET_COUNT) return fail(err, errlen, "pin %d: bad analog target", i, 0);
        if (a->target == TDK_TARGET_NONE) continue;
        if (c.pins[i].role != TDK_ROLE_ANALOG) return fail(err, errlen, "pin %d: analog binding on a non-analog pin", i, 0);
        if (a->axis >= TDK_NAXES || a->in_min >= a->in_max || a->in_max > TDK_ANALOG_MAX || a->in_center < a->in_min || a->in_center > a->in_max || a->deadzone > 1000)
            return fail(err, errlen, "pin %d: bad analog calibration", i, 0);
    }
    for (int l = 0; l < TDK_NPLANES; l++)
        for (int i = 0; i < TDK_NBTN; i++) {
            tdk_action_t a = c.hold[l][i];
            if (a.type == TDK_ACT_NONE) { if (a.param) return fail(err, errlen, "button %d: stray long-press data", i, 0); continue; }
            int exists = i < TDK_NPINS ? c.pins[i].role == TDK_ROLE_BUTTON : ((i - TDK_NPINS) >> 3) < mg.nr && ((i - TDK_NPINS) & 7) < mg.nc;
            if (!exists) return fail(err, errlen, "button %d: long press on something that is not a button", i, 0);
            if (check_action(a, err, errlen, l, i) != 0) return -1;
            if (a.type == TDK_ACT_IR && c.ir_tx_gpio == 0xFF) return fail(err, errlen, "button %d: infrared send without a transmit pin", i, 0);
            if (a.type == TDK_ACT_FN && (c.input_flags & TDK_INF_ONE_KEY)) return fail(err, errlen, "button %d: Fn key with one-key-at-a-time", i, 0);
        }
    for (int i = 0; i < TDK_NBTN; i++) if (c.hold_ms10[i] < 5) return fail(err, errlen, "button %d: bad long-press time", i, 0);
    for (int i = 0; i < TDK_NPINS; i++) {
        const tdk_analog2_t *b = &c.analog2[i];
        if (b->curve > 1 || b->rate > 2000) return fail(err, errlen, "pin %d: bad analog speed or curve", i, 0);
        if (c.analog[i].target >= TDK_TARGET_MOUSE_X && c.analog[i].target <= TDK_TARGET_HWHEEL && b->rate == 0) return fail(err, errlen, "pin %d: analog speed is 0", i, 0);
        for (int k = 0; k < 2; k++) {
            tdk_action_t a = k ? b->pos : b->neg;
            int okk = a.type == TDK_ACT_NONE || a.type == TDK_ACT_KEY || a.type == TDK_ACT_MOUSE_BTN || a.type == TDK_ACT_CONSUMER || a.type == TDK_ACT_GP_BTN || a.type == TDK_ACT_GP_HAT;
            if (!okk || check_action(a, err, errlen, 0, i) != 0) return fail(err, errlen, "pin %d: bad analog key action", i, 0);
        }
    }
    const tdk_layout_t *L = &c.layout;
    if (L->cols > TDK_LAYOUT_MAXCOLS || L->rows > TDK_LAYOUT_MAXROWS) return fail(err, errlen, "layout too large%d%d", 0, 0);
    for (int i = 0; i < TDK_NBTN; i++) {
        if (L->pos[i].col == TDK_UNPLACED && L->pos[i].row == TDK_UNPLACED) continue;
        if (L->pos[i].col >= L->cols || L->pos[i].row >= L->rows) return fail(err, errlen, "pin %d: layout cell outside the grid%d", i, 0);
        for (int j = 0; j < i; j++)
            if (L->pos[j].col == L->pos[i].col && L->pos[j].row == L->pos[i].row) return fail(err, errlen, "pin %d: layout cell already taken by pin %d", i, j);
    }
    for (int i = 0; i < TDK_NTEXT; i++) {
        int k = 0;
        while (k < TDK_TEXT_LEN && c.text[i][k]) { if ((unsigned char)c.text[i][k] < 0x20 || (unsigned char)c.text[i][k] > 0x7e) return fail(err, errlen, "text %d: only printable ASCII", i, 0); k++; }
        if (k == TDK_TEXT_LEN) return fail(err, errlen, "text %d: not terminated", i, 0);
        for (int j = k; j < TDK_TEXT_LEN; j++) if (c.text[i][j]) return fail(err, errlen, "text %d: data after the end", i, 0);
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
