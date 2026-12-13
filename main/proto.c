// SPDX-License-Identifier: MIT
#include "proto.h"
#include <string.h>

void tdk_proto_init(tdk_proto_t *p, tdk_proto_env_t env, const tdk_config_t *cur)
{
    memset(p, 0, sizeof *p);
    p->env = env;
    p->cur = *cur;
    p->mtu = 23;
}

static size_t reply(uint8_t *resp, size_t cap, uint8_t op, uint8_t seq, int status, const void *data, size_t n)
{
    if (cap < 3 + n) return 0;
    resp[0] = (uint8_t)(op | 0x80);
    resp[1] = seq;
    resp[2] = (uint8_t)status;
    if (n) memcpy(resp + 3, data, n);
    return 3 + n;
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static int ir_slot_ok(uint8_t slot, int allow_draft) { return slot < TDK_NIR || (allow_draft && slot == TDK_IR_DRAFT); }
static int ir_name_ok(const uint8_t *nm)   // printable ASCII, NUL terminated within 16 bytes, padding after the NUL is zero
{
    int k = 0;
    while (k < TDK_IR_NAMELEN && nm[k]) { if (nm[k] < 0x20 || nm[k] > 0x7e) return 0; k++; }
    if (k == TDK_IR_NAMELEN) return 0;
    for (int j = k; j < TDK_IR_NAMELEN; j++) if (nm[j]) return 0;
    return 1;
}

static void ota_drop(tdk_proto_t *p)
{
    if (p->ota_active && p->env.ota_abort) p->env.ota_abort(p->env.ctx);
    p->ota_active = 0;
}
void tdk_proto_session_end(tdk_proto_t *p) { ota_drop(p); p->staging = 0; p->ir_staging = 0; if (p->env.ir_learn) p->env.ir_learn(p->env.ctx, 0); }

size_t tdk_proto_handle(tdk_proto_t *p, const uint8_t *req, size_t n, uint8_t *resp, size_t cap)
{
    if (n < 2) return 0;
    uint8_t op = req[0], seq = req[1];
    const uint8_t *a = req + 2;
    size_t an = n - 2;
    p->post = TDK_POST_NONE;
    switch (op) {
    case TDK_OP_INFO: {
        uint8_t d[8 + sizeof TDK_FW_VERSION + 3 * TDK_NPINS + 4 + 3 + 3];
        size_t k = 0;
        d[k++] = TDK_PROTO_VERSION;
        d[k++] = TDK_CFG_SIZE & 0xFF; d[k++] = TDK_CFG_SIZE >> 8;
        d[k++] = TDK_NPINS; d[k++] = TDK_NLAYERS; d[k++] = TDK_NSRC;
        d[k++] = (uint8_t)(p->mtu & 0xFF); d[k++] = (uint8_t)(p->mtu >> 8);
        d[k++] = sizeof TDK_FW_VERSION - 1; memcpy(d + k, TDK_FW_VERSION, sizeof TDK_FW_VERSION - 1); k += sizeof TDK_FW_VERSION - 1;
        for (int i = 0; i < TDK_NPINS; i++) { d[k++] = tdk_pin_info[i].gpio; d[k++] = (uint8_t)tdk_pin_info[i].adc_ch; d[k++] = tdk_pin_info[i].flags; }
        wr32(d + k, p->env.ota_max); k += 4;   // after the pins, so older pages simply ignore it
        d[k++] = TDK_CHIP & 0xFF; d[k++] = TDK_CHIP >> 8; d[k++] = TDK_NADC;
        d[k++] = p->env.ir_meta ? TDK_NIR : 0; d[k++] = TDK_IR_MAXRAW & 0xFF; d[k++] = TDK_IR_MAXRAW >> 8;   // infrared: number of slots (0 = not supported), longest signal   // chip id (= the image header chip_id), number of ADC1 channels in the live frame
        return reply(resp, cap, op, seq, TDK_ST_OK, d, k);
    }
    case TDK_OP_READ: {
        if (an != 3) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        unsigned off = rd16(a), len = a[2];
        if (len == 0 || len > 200 || off + len > TDK_CFG_SIZE || cap < 3 + len) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        return reply(resp, cap, op, seq, TDK_ST_OK, (const uint8_t *)&p->cur + off, len);
    }
    case TDK_OP_WBEGIN:
        if (an != 2 || rd16(a) != TDK_CFG_SIZE) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        memset(p->stage, 0, sizeof p->stage);
        p->stage_next = 0; p->staging = 1;
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    case TDK_OP_WCHUNK: {
        if (!p->staging) return reply(resp, cap, op, seq, TDK_ST_STATE, NULL, 0);
        if (an < 3 || rd16(a) != p->stage_next || p->stage_next + (an - 2) > TDK_CFG_SIZE) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        memcpy(p->stage + p->stage_next, a + 2, an - 2);
        p->stage_next = (uint16_t)(p->stage_next + (an - 2));
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    }
    case TDK_OP_WCOMMIT: {
        if (!p->staging || p->stage_next != TDK_CFG_SIZE) return reply(resp, cap, op, seq, TDK_ST_STATE, NULL, 0);
        p->staging = 0;
        tdk_config_t *cp = &p->scratch;   // not on the stack: the config is several KB
        char err[80];
        if (tdk_config_check(p->stage, TDK_CFG_SIZE, cp, err, sizeof err) != 0) return reply(resp, cap, op, seq, TDK_ST_INVALID, err, strlen(err));
        if (p->env.commit && p->env.commit(p->env.ctx, cp) != 0) return reply(resp, cap, op, seq, TDK_ST_STORAGE, NULL, 0);
        p->cur = *cp;
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    }
    case TDK_OP_MONITOR:
        if (an != 2 || a[0] > 1 || a[1] >= TDK_PULL_COUNT) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        if (p->env.monitor) p->env.monitor(p->env.ctx, a[0], a[1]);
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    case TDK_OP_FACTORY: p->post = TDK_POST_FACTORY; return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    case TDK_OP_REBOOT: p->post = TDK_POST_REBOOT; return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    case TDK_OP_FORGET:
        if (p->env.forget_hosts) p->env.forget_hosts(p->env.ctx);
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    case TDK_OP_LED_TEST: {
        if (an != 8 || !p->env.led_test) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        int rc = p->env.led_test(p->env.ctx, a[0], a[1], a[2], a[3], a[4], a[5], rd16(a + 6));
        return reply(resp, cap, op, seq, rc == 0 ? TDK_ST_OK : TDK_ST_BAD, NULL, 0);
    }
    case TDK_OP_IR_META: {
        uint16_t nn = 0; uint8_t car = 0; char name[TDK_IR_NAMELEN] = { 0 };
        if (an != 1 || !p->env.ir_meta || !ir_slot_ok(a[0], 1)) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        if (p->env.ir_meta(p->env.ctx, a[0], &nn, &car, name) != 0) return reply(resp, cap, op, seq, TDK_ST_STORAGE, NULL, 0);
        uint8_t d[3 + TDK_IR_NAMELEN];
        d[0] = (uint8_t)nn; d[1] = (uint8_t)(nn >> 8); d[2] = car; memcpy(d + 3, name, TDK_IR_NAMELEN);
        return reply(resp, cap, op, seq, TDK_ST_OK, d, sizeof d);
    }
    case TDK_OP_IR_READ: {
        uint16_t buf[100]; uint8_t out[200];
        if (an != 4 || !p->env.ir_read || !ir_slot_ok(a[0], 1) || a[3] == 0 || a[3] > 100 || cap < 3u + 2u * a[3]) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        if (p->env.ir_read(p->env.ctx, a[0], rd16(a + 1), a[3], buf) != 0) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        for (int i = 0; i < a[3]; i++) { out[2 * i] = (uint8_t)buf[i]; out[2 * i + 1] = (uint8_t)(buf[i] >> 8); }
        return reply(resp, cap, op, seq, TDK_ST_OK, out, 2u * a[3]);
    }
    case TDK_OP_IR_WBEGIN: {   // slot u8, n u16, carrier u8 (kHz, 0 = none), name[16]
        p->ir_staging = 0;
        if (an != 4 + TDK_IR_NAMELEN || !p->env.ir_write || !ir_slot_ok(a[0], 0)) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        uint16_t nn = rd16(a + 1); uint8_t car = a[3];
        if (nn == 0 || nn > TDK_IR_MAXRAW || (car && (car < 20 || car > 60)) || !ir_name_ok(a + 4)) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        p->ir_slot = a[0]; p->ir_n = nn; p->ir_carrier = car; p->ir_next = 0; p->ir_staging = 1;
        memcpy(p->ir_name, a + 4, TDK_IR_NAMELEN);
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    }
    case TDK_OP_IR_WCHUNK: {   // offset u16 (entries), values u16...
        if (!p->ir_staging) return reply(resp, cap, op, seq, TDK_ST_STATE, NULL, 0);
        if (an < 4 || (an & 1) || rd16(a) != p->ir_next || p->ir_next + (an - 2) / 2 > p->ir_n) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        for (size_t i = 0; i < (an - 2) / 2; i++) p->ir_raw[p->ir_next + i] = rd16(a + 2 + 2 * i);
        p->ir_next = (uint16_t)(p->ir_next + (an - 2) / 2);
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    }
    case TDK_OP_IR_WCOMMIT: {
        if (!p->ir_staging || p->ir_next != p->ir_n) return reply(resp, cap, op, seq, TDK_ST_STATE, NULL, 0);
        p->ir_staging = 0;
        int rc = p->env.ir_write(p->env.ctx, p->ir_slot, p->ir_name, p->ir_carrier, p->ir_n, p->ir_raw);
        return reply(resp, cap, op, seq, rc == 0 ? TDK_ST_OK : rc == -1 ? TDK_ST_BAD : TDK_ST_STORAGE, NULL, 0);
    }
    case TDK_OP_IR_DELETE: {
        if (an != 1 || !p->env.ir_delete || !ir_slot_ok(a[0], 0)) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        return reply(resp, cap, op, seq, p->env.ir_delete(p->env.ctx, a[0]) == 0 ? TDK_ST_OK : TDK_ST_STORAGE, NULL, 0);
    }
    case TDK_OP_IR_SEND: {
        if (an != 1 || !p->env.ir_send || !ir_slot_ok(a[0], 1)) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        return reply(resp, cap, op, seq, p->env.ir_send(p->env.ctx, a[0]) == 0 ? TDK_ST_OK : TDK_ST_STATE, NULL, 0);
    }
    case TDK_OP_IR_LEARN: {   // on u8 (1 = listen up to 20 s, 0 = stop); status 4 if the config has no receiver pin
        if (an != 1 || a[0] > 1 || !p->env.ir_learn) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        return reply(resp, cap, op, seq, p->env.ir_learn(p->env.ctx, a[0]) == 0 ? TDK_ST_OK : TDK_ST_STATE, NULL, 0);
    }
    case TDK_OP_IR_POLL: {   // -> state u8 (0 idle, 1 listening, 2 got a signal, 3 gave up), n u16, carrier u8
        uint16_t nn = 0; uint8_t car = 0;
        if (an != 0 || !p->env.ir_learn_state) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        int st = p->env.ir_learn_state(p->env.ctx, &nn, &car);
        uint8_t d[4] = { (uint8_t)st, (uint8_t)nn, (uint8_t)(nn >> 8), car };
        return reply(resp, cap, op, seq, TDK_ST_OK, d, sizeof d);
    }
    case TDK_OP_IR_SAVE: {   // the draft -> slot u8, name[16]
        if (an != 1 + TDK_IR_NAMELEN || !p->env.ir_save || !ir_slot_ok(a[0], 0) || !ir_name_ok(a + 1)) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        return reply(resp, cap, op, seq, p->env.ir_save(p->env.ctx, a[0], (const char *)a + 1) == 0 ? TDK_ST_OK : TDK_ST_STATE, NULL, 0);
    }
    case TDK_OP_OTA_BEGIN: {
        uint32_t size = an == 4 ? rd32(a) : 0;
        ota_drop(p);
        if (!p->env.ota_begin || size == 0 || size > p->env.ota_max) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        if (p->env.ota_begin(p->env.ctx, size) != 0) return reply(resp, cap, op, seq, TDK_ST_STORAGE, NULL, 0);
        p->ota_active = 1; p->ota_size = size; p->ota_next = 0;
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    }
    case TDK_OP_OTA_CHUNK: {
        uint8_t nx[4];
        if (!p->ota_active) return reply(resp, cap, op, seq, TDK_ST_STATE, NULL, 0);
        if (an < 5) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        uint32_t off = rd32(a), len = (uint32_t)(an - 4);
        wr32(nx, p->ota_next);
        // a chunk that is not the next expected one is refused and the answer says where to continue (the page may send several in a row)
        if (off != p->ota_next) return reply(resp, cap, op, seq, TDK_ST_STATE, nx, 4);
        if (len > p->ota_size - off) return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
        if (p->env.ota_write(p->env.ctx, a + 4, len) != 0) { ota_drop(p); return reply(resp, cap, op, seq, TDK_ST_STORAGE, NULL, 0); }
        p->ota_next += len;
        wr32(nx, p->ota_next);
        return reply(resp, cap, op, seq, TDK_ST_OK, nx, 4);
    }
    case TDK_OP_OTA_END: {
        uint8_t nx[4];
        if (!p->ota_active) return reply(resp, cap, op, seq, TDK_ST_STATE, NULL, 0);
        wr32(nx, p->ota_next);
        if (p->ota_next != p->ota_size) return reply(resp, cap, op, seq, TDK_ST_STATE, nx, 4);
        p->ota_active = 0;
        if (p->env.ota_end(p->env.ctx) != 0) return reply(resp, cap, op, seq, TDK_ST_INVALID, "image rejected", 14);
        p->post = TDK_POST_REBOOT;
        return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    }
    case TDK_OP_OTA_ABORT: ota_drop(p); return reply(resp, cap, op, seq, TDK_ST_OK, NULL, 0);
    default: return reply(resp, cap, op, seq, TDK_ST_BAD, NULL, 0);
    }
}

size_t tdk_proto_live(uint8_t *out, uint32_t levels, uint32_t pressed, uint8_t layers, const uint16_t adc[TDK_NADC], uint64_t mx)
{
    size_t k = 0;
    out[k++] = TDK_OP_LIVE; out[k++] = 0;
    wr32(out + k, levels); k += 4;
    wr32(out + k, pressed); k += 4;
    out[k++] = layers;
    for (int i = 0; i < TDK_NADC; i++) { out[k++] = (uint8_t)(adc[i] & 0xFF); out[k++] = (uint8_t)(adc[i] >> 8); }
    wr32(out + k, (uint32_t)mx); k += 4; wr32(out + k, (uint32_t)(mx >> 32)); k += 4;   // matrix keys pressed, bit row * 8 + column
    return k;
}
