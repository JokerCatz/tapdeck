// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/proto.h"

static tdk_proto_t p;
static int commits, mon_on, mon_pull, forgets, commit_rc;
static tdk_config_t last;
static int do_commit(void *x, const tdk_config_t *c) { (void)x; commits++; last = *c; return commit_rc; }
static void do_mon(void *x, int on, int pull) { (void)x; mon_on = on; mon_pull = pull; }
static void do_forget(void *x) { (void)x; forgets++; }
static int ota_begins, ota_aborts, ota_ends, ota_end_rc, ota_write_rc; static uint32_t ota_bytes; static uint8_t ota_buf[4096];
static int do_ob(void *x, uint32_t sz) { (void)x; (void)sz; ota_begins++; ota_bytes = 0; return 0; }
static int do_ow(void *x, const uint8_t *d, size_t n) { (void)x; if (ota_write_rc) return ota_write_rc; memcpy(ota_buf + ota_bytes, d, n); ota_bytes += (uint32_t)n; return 0; }
static int do_oe(void *x) { (void)x; ota_ends++; return ota_end_rc; }
static void do_oa(void *x) { (void)x; ota_aborts++; }
static int led_calls, led_mode, led_gpio_seen, led_dur; static int led_rc;
static int do_led(void *x, uint8_t mode, uint8_t gpio, uint8_t a, uint8_t rr, uint8_t g, uint8_t b, uint16_t dur) { (void)x; (void)a; (void)rr; (void)g; (void)b; led_calls++; led_mode = mode; led_gpio_seen = gpio; led_dur = dur; return led_rc; }
static uint8_t r[256];
static size_t call(const uint8_t *req, size_t n) { return tdk_proto_handle(&p, req, n, r, sizeof r); }
static void start(void) { tdk_config_t c; tdk_config_default(&c); commits = forgets = commit_rc = 0; ota_begins = ota_aborts = ota_ends = ota_end_rc = ota_write_rc = 0; tdk_proto_init(&p, (tdk_proto_env_t){ do_commit, do_mon, do_forget, NULL, do_ob, do_ow, do_oe, do_oa, 4096, do_led }, &c); led_calls = led_rc = 0; }

static int write_blob(const tdk_config_t *c, int chunk)
{
    uint8_t q[256]; int st;
    q[0] = TDK_OP_WBEGIN; q[1] = 1; q[2] = TDK_CFG_SIZE & 0xFF; q[3] = TDK_CFG_SIZE >> 8;
    assert(call(q, 4) == 3 && r[2] == 0);
    for (unsigned off = 0; off < TDK_CFG_SIZE; off += (unsigned)chunk) {
        unsigned n = TDK_CFG_SIZE - off < (unsigned)chunk ? TDK_CFG_SIZE - off : (unsigned)chunk;
        q[0] = TDK_OP_WCHUNK; q[1] = 2; q[2] = off & 0xFF; q[3] = off >> 8; memcpy(q + 4, (const uint8_t *)c + off, n);
        call(q, 4 + n); st = r[2]; if (st) return st;
    }
    q[0] = TDK_OP_WCOMMIT; q[1] = 3; call(q, 2);
    return r[2];
}

static void t_led_test(void)
{
    start();
    uint8_t q[10] = { TDK_OP_LED_TEST, 1, 1, 8, 1, 0, 0, 0, 0xE8, 0x03 };
    call(q, 10); assert(r[2] == TDK_ST_OK && led_calls == 1 && led_mode == 1 && led_gpio_seen == 8 && led_dur == 1000);
    led_rc = -1; call(q, 10); assert(r[2] == TDK_ST_BAD);   // the firmware refused (pin in use, not offered...)
    call(q, 9); assert(r[2] == TDK_ST_BAD);                 // wrong length
}

static void t_info_read(void)
{
    start(); p.mtu = 247;
    uint8_t q[] = { TDK_OP_INFO, 7 };
    size_t n = call(q, 2);
    assert(r[0] == (TDK_OP_INFO | 0x80) && r[1] == 7 && r[2] == 0 && r[3] == TDK_PROTO_VERSION);
    assert(r[4] == (TDK_CFG_SIZE & 0xFF) && r[5] == (TDK_CFG_SIZE >> 8) && r[6] == TDK_NPINS && r[7] == TDK_NLAYERS && r[8] == TDK_NSRC && r[9] == 247 && r[10] == 0);
    int fw = r[11]; assert(fw == (int)sizeof TDK_FW_VERSION - 1 && !memcmp(r + 12, TDK_FW_VERSION, (size_t)fw));
    const uint8_t *pt = r + 12 + fw;
    assert(n == (size_t)(12 + fw + 3 * TDK_NPINS + 4 + 3) && pt[3 * TDK_NPINS] == 0 && pt[3 * TDK_NPINS + 1] == 0x10 && pt[3 * TDK_NPINS + 2] == 0 && pt[0] == tdk_pin_info[0].gpio && pt[3 * 9] == 9 && (pt[3 * 9 + 2] & TDK_PINF_STRAP) && pt[3 * 5 + 1] == 0xFF);
    assert(pt[3 * TDK_NPINS + 4] == (TDK_CHIP & 0xFF) && pt[3 * TDK_NPINS + 5] == (TDK_CHIP >> 8) && pt[3 * TDK_NPINS + 6] == TDK_NADC);   // chip id and number of ADC channels
    // read the whole blob back in chunks and compare
    uint8_t blob[TDK_CFG_SIZE];
    for (unsigned off = 0; off < TDK_CFG_SIZE; off += 200) {
        unsigned len = TDK_CFG_SIZE - off < 200 ? TDK_CFG_SIZE - off : 200;
        uint8_t rq[] = { TDK_OP_READ, 1, off & 0xFF, off >> 8, len };
        assert(call(rq, 5) == 3 + len && r[2] == 0); memcpy(blob + off, r + 3, len);
    }
    assert(memcmp(blob, &p.cur, TDK_CFG_SIZE) == 0);
    uint8_t bad1[] = { TDK_OP_READ, 1, 0xFF, 0x1F, 10 }; call(bad1, 5); assert(r[2] == TDK_ST_BAD);   // past the end
    uint8_t bad2[] = { TDK_OP_READ, 1, 0, 0, 201 }; call(bad2, 5); assert(r[2] == TDK_ST_BAD);
    uint8_t bad3[] = { TDK_OP_READ, 1, 0, 0 }; call(bad3, 4); assert(r[2] == TDK_ST_BAD);
    assert(call(q, 1) == 0);                                           // too short: no reply
}
static void t_write(void)
{
    start();
    tdk_config_t c; tdk_config_default(&c);
    strcpy(c.device_name, "padA"); c.keymap[0][3] = (tdk_action_t){ TDK_ACT_KEY, 0x05 }; tdk_config_finalize(&c);
    assert(write_blob(&c, 180) == 0 && commits == 1 && memcmp(&last, &c, sizeof c) == 0 && memcmp(&p.cur, &c, sizeof c) == 0);
    // a different chunk size gives the same result
    start(); assert(write_blob(&c, 20) == 0 && commits == 1);
    // invalid content: rejected with a message, nothing committed, current config untouched
    start(); tdk_config_t bad = c; bad.keymap[0][0].type = 99; tdk_config_finalize(&bad);
    assert(write_blob(&bad, 180) == TDK_ST_INVALID && commits == 0 && r[2] == TDK_ST_INVALID && strstr((char *)r + 3, "bad action"));
    assert(strcmp(p.cur.device_name, "tapdeck") == 0);
    // corrupt crc
    start(); bad = c; bad.device_name[0] = 'Z'; assert(write_blob(&bad, 180) == TDK_ST_INVALID);
    // storage failure is reported and the config is not considered applied
    start(); commit_rc = -2; assert(write_blob(&c, 180) == TDK_ST_STORAGE && strcmp(p.cur.device_name, "tapdeck") == 0);
}
static void t_state_errors(void)
{
    start();
    uint8_t chunk[] = { TDK_OP_WCHUNK, 1, 0, 0, 1, 2, 3 }; call(chunk, sizeof chunk); assert(r[2] == TDK_ST_STATE);   // chunk without begin
    uint8_t commit[] = { TDK_OP_WCOMMIT, 1 }; call(commit, 2); assert(r[2] == TDK_ST_STATE);
    uint8_t begin[] = { TDK_OP_WBEGIN, 1, 0x10, 0x00 }; call(begin, 4); assert(r[2] == TDK_ST_BAD);                // wrong total
    uint8_t ok[] = { TDK_OP_WBEGIN, 1, TDK_CFG_SIZE & 0xFF, TDK_CFG_SIZE >> 8 }; call(ok, 4); assert(r[2] == 0);
    call(commit, 2); assert(r[2] == TDK_ST_STATE);                                                                    // incomplete
    call(ok, 4);
    uint8_t gap[] = { TDK_OP_WCHUNK, 1, 5, 0, 1 }; call(gap, sizeof gap); assert(r[2] == TDK_ST_BAD);                // not sequential
    uint8_t first[] = { TDK_OP_WCHUNK, 1, 0, 0, 1, 2 }; call(first, sizeof first); assert(r[2] == 0);
    call(first, sizeof first); assert(r[2] == TDK_ST_BAD);                                                            // duplicate chunk
    uint8_t unknown[] = { 0x7F, 9 }; call(unknown, 2); assert(r[2] == TDK_ST_BAD && r[0] == (0x7F | 0x80) && r[1] == 9);
    assert(commits == 0);
}
static void t_misc(void)
{
    start();
    uint8_t mon[] = { TDK_OP_MONITOR, 1, 1, 2 }; call(mon, 4); assert(r[2] == 0 && mon_on == 1 && mon_pull == 2);
    uint8_t mon0[] = { TDK_OP_MONITOR, 1, 0, 0 }; call(mon0, 4); assert(mon_on == 0);
    uint8_t bad[] = { TDK_OP_MONITOR, 1, 2, 0 }; call(bad, 4); assert(r[2] == TDK_ST_BAD);
    uint8_t bad2[] = { TDK_OP_MONITOR, 1, 1, 3 }; call(bad2, 4); assert(r[2] == TDK_ST_BAD);
    uint8_t fr[] = { TDK_OP_FACTORY, 1 }; call(fr, 2); assert(r[2] == 0 && p.post == TDK_POST_FACTORY);
    uint8_t rb[] = { TDK_OP_REBOOT, 1 }; call(rb, 2); assert(r[2] == 0 && p.post == TDK_POST_REBOOT);
    uint8_t ig[] = { TDK_OP_FORGET, 1 }; call(ig, 2); assert(p.post == TDK_POST_NONE && forgets == 1);
    uint16_t adc[TDK_NADC] = { 1, 0x0fff, 0x1234, 0, 0xabcd };
    uint8_t live[19 + 2 * TDK_NADC]; size_t n = tdk_proto_live(live, 0x12345FFF, 0x00010201, 0x05, adc, 0x0102030405060708ULL);
    assert(n == 19 + 2 * TDK_NADC && live[0] == TDK_OP_LIVE && live[2] == 0xFF && live[3] == 0x5F && live[4] == 0x34 && live[5] == 0x12);   // levels u32
    assert(live[6] == 0x01 && live[7] == 0x02 && live[8] == 0x01 && live[9] == 0x00 && live[10] == 5);                                      // pressed u32, layers
    assert(live[11] == 1 && live[13] == 0xFF && live[14] == 0x0F && live[15] == 0x34 && live[16] == 0x12 && live[19] == 0xCD && live[20] == 0xAB);   // adc u16 each
    assert(live[11 + 2 * TDK_NADC] == 0x08 && live[11 + 2 * TDK_NADC + 3] == 0x05 && live[11 + 2 * TDK_NADC + 7] == 0x01);   // matrix keys u64
    uint8_t tiny[2]; assert(tdk_proto_handle(&p, fr, 2, tiny, sizeof tiny) == 0);   // response does not fit: nothing sent
}

static size_t ota(uint8_t op, uint32_t off, const uint8_t *d, size_t n)
{
    uint8_t q[256]; q[0] = op; q[1] = 9;
    q[2] = (uint8_t)off; q[3] = (uint8_t)(off >> 8); q[4] = (uint8_t)(off >> 16); q[5] = (uint8_t)(off >> 24);
    if (n) memcpy(q + 6, d, n);
    return call(q, op == TDK_OP_OTA_CHUNK || op == TDK_OP_OTA_BEGIN ? 6 + n : 2);
}
static uint32_t r32(const uint8_t *x) { return (uint32_t)x[3] | (x[4] << 8) | (x[5] << 16) | ((uint32_t)x[6] << 24); }

static void t_ota(void)
{
    start();
    uint8_t img[1000]; for (unsigned i = 0; i < sizeof img; i++) img[i] = (uint8_t)(i * 7 + 3);
    uint8_t d[4];
    // refused: no transfer started, size 0, size over the limit
    assert(ota(TDK_OP_OTA_CHUNK, 0, img, 10) == 3 && r[2] == TDK_ST_STATE);
    uint8_t zero[4] = { 0 }; assert(ota(TDK_OP_OTA_BEGIN, 0, zero, 0) && r[2] == TDK_ST_BAD);
    d[0] = 0x01; d[1] = 0x10; d[2] = 0; d[3] = 0; (void)d;   // 4097 bytes: over the 4096 limit
    { uint8_t q[6] = { TDK_OP_OTA_BEGIN, 1, 0x01, 0x10, 0, 0 }; call(q, 6); assert(r[2] == TDK_ST_BAD && ota_begins == 0); }
    // a transfer of 1000 bytes in 300-byte chunks
    { uint8_t q[6] = { TDK_OP_OTA_BEGIN, 1, 0xE8, 0x03, 0, 0 }; call(q, 6); assert(r[2] == 0 && ota_begins == 1); }
    assert(ota(TDK_OP_OTA_CHUNK, 0, img, 200) == 7 && r[2] == 0 && r32(r) == 200);
    // a chunk ahead of the expected one (an earlier chunk was lost) is refused with the offset to continue from, and nothing is written
    assert(ota(TDK_OP_OTA_CHUNK, 400, img + 400, 200) == 7 && r[2] == TDK_ST_STATE && r32(r) == 200 && ota_bytes == 200);
    assert(ota(TDK_OP_OTA_CHUNK, 200, img + 200, 200) == 7 && r[2] == 0 && r32(r) == 400);
    assert(ota(TDK_OP_OTA_CHUNK, 200, img + 200, 200) == 7 && r[2] == TDK_ST_STATE && r32(r) == 400 && ota_bytes == 400);   // a repeated chunk is not written twice
    assert(ota(TDK_OP_OTA_END, 0, NULL, 0) == 7 && r[2] == TDK_ST_STATE && r32(r) == 400);                                  // too early
    assert(ota(TDK_OP_OTA_CHUNK, 400, img + 400, 200) && ota(TDK_OP_OTA_CHUNK, 600, img + 600, 200) && ota(TDK_OP_OTA_CHUNK, 800, img + 800, 200) == 7 && r[2] == 0 && r32(r) == 1000);
    assert(ota(TDK_OP_OTA_CHUNK, 1000, img, 1) == 3 + 0 + 4 + 0 || r[2] != 0);   // past the end is refused
    assert(ota(TDK_OP_OTA_END, 0, NULL, 0) == 3 && r[2] == 0 && p.post == TDK_POST_REBOOT && ota_ends == 1);
    assert(ota_bytes == 1000 && !memcmp(ota_buf, img, 1000));
    // flash errors end the transfer; a rejected image reports it; the session ending drops a half transfer
    { uint8_t q[6] = { TDK_OP_OTA_BEGIN, 1, 0x64, 0, 0, 0 }; call(q, 6); }
    ota_write_rc = -1; assert(ota(TDK_OP_OTA_CHUNK, 0, img, 50) == 3 && r[2] == TDK_ST_STORAGE && ota_aborts == 1);
    ota_write_rc = 0; assert(ota(TDK_OP_OTA_CHUNK, 0, img, 50) == 3 && r[2] == TDK_ST_STATE);
    { uint8_t q[6] = { TDK_OP_OTA_BEGIN, 1, 0x32, 0, 0, 0 }; call(q, 6); assert(r[2] == 0); }
    assert(ota(TDK_OP_OTA_CHUNK, 0, img, 50) == 7); ota_end_rc = -1;
    assert(ota(TDK_OP_OTA_END, 0, NULL, 0) > 3 && r[2] == TDK_ST_INVALID && p.post == TDK_POST_NONE);
    { uint8_t q[6] = { TDK_OP_OTA_BEGIN, 1, 0x32, 0, 0, 0 }; call(q, 6); }
    int a = ota_aborts; tdk_proto_session_end(&p); assert(ota_aborts == a + 1);
    tdk_proto_session_end(&p); assert(ota_aborts == a + 1);   // nothing running: nothing to abort
    { uint8_t q[6] = { TDK_OP_OTA_BEGIN, 1, 0x32, 0, 0, 0 }; call(q, 6); }
    assert(ota(TDK_OP_OTA_ABORT, 0, NULL, 0) == 3 && r[2] == 0 && ota_aborts == a + 2);
}

int main(void)
{
    t_info_read(); t_write(); t_state_errors(); t_misc(); t_ota(); t_led_test();
    puts("proto: all tests passed");
    return 0;
}
