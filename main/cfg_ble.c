// SPDX-License-Identifier: MIT
#include "cfg_ble.h"
#include <string.h>
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "led.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hid_ble.h"
#include "input_hw.h"
#include "ir.h"
#include "ota_hw.h"
#include "proto.h"
#include "store.h"

static const char *TAG = "cfg";

// 7e4f0001-9b2a-4c3d-8e1f-746170646563 (little endian bytes); the characteristics differ in bytes 12..13
#define U128(n) BLE_UUID128_DECLARE(0x63, 0x65, 0x64, 0x70, 0x61, 0x74, 0x1f, 0x8e, 0x3d, 0x4c, 0x2a, 0x9b, (n), 0x00, 0x4f, 0x7e)
const ble_uuid128_t tdk_cfg_svc_uuid = BLE_UUID128_INIT(0x63, 0x65, 0x64, 0x70, 0x61, 0x74, 0x1f, 0x8e, 0x3d, 0x4c, 0x2a, 0x9b, 0x01, 0x00, 0x4f, 0x7e);

typedef struct { uint8_t n; uint8_t d[TDK_PROTO_MAXFRAME]; } frame_t;
#define FRAME_SESSION_END 0xFF   // n value of an internal frame: the session ended
static tdk_proto_t s_p;
static QueueHandle_t s_rq;
static uint16_t s_evt_handle;
static volatile uint16_t s_conn = 0xFFFF;
static volatile bool s_session, s_mon;
static tdk_config_t s_pending;
static volatile bool s_has_pending;

static int cmd_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn; (void)attr; (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return 0;
    frame_t f;
    int len = OS_MBUF_PKTLEN(ctxt->om);
    if (len < 2 || len > (int)sizeof f.d) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;   // (a real frame is never 255 bytes: see FRAME_SESSION_END)
    f.n = (uint8_t)len;
    os_mbuf_copydata(ctxt->om, 0, len, f.d);
    xQueueSend(s_rq, &f, 0);   // handled in cfg_task: NVS writes must not block the BLE host task
    return 0;
}
static int evt_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg) { (void)conn; (void)attr; (void)ctxt; (void)arg; return 0; }

const struct ble_gatt_chr_def tdk_cfg_chrs[] = {
    // writing needs an encrypted (paired) link: the page triggers pairing, and a stranger cannot change the config or the firmware
    { .uuid = U128(0x02), .access_cb = cmd_access, .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC },
    { .uuid = U128(0x03), .access_cb = evt_access, .flags = BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_evt_handle },
    { 0 },
};

static void end_session(void)
{
    s_session = false;
    if (s_mon) { s_mon = false; tdk_hw_monitor(false, TDK_PULL_UP); }
    s_conn = 0xFFFF;
    frame_t f = { .n = FRAME_SESSION_END };
    xQueueSend(s_rq, &f, 0);   // lets cfg_task drop a half-finished firmware transfer
}

void tdk_cfg_on_subscribe(uint16_t conn, uint16_t attr, bool notify)
{
    if (attr != s_evt_handle) return;
    if (notify) { s_conn = conn; s_p.mtu = ble_att_mtu(conn); s_session = true; ESP_LOGI(TAG, "config session started (mtu %d)", s_p.mtu); }
    else if (conn == s_conn) { end_session(); ESP_LOGI(TAG, "config session ended"); }
}

void tdk_cfg_on_disconnect(uint16_t conn)
{
    if (conn == s_conn) { end_session(); ESP_LOGI(TAG, "config session ended (disconnect)"); }
}

bool tdk_cfg_session_active(void) { return s_session; }
bool tdk_cfg_monitor_active(void) { return s_mon; }
bool tdk_cfg_take_pending(tdk_config_t *out)
{
    if (!s_has_pending) return false;
    *out = s_pending;
    s_has_pending = false;
    return true;
}

static void notify(const uint8_t *d, size_t n)
{
    uint16_t c = s_conn;
    if (c == 0xFFFF) return;
    for (int tries = 0; tries < 20; tries++) {
        struct os_mbuf *om = ble_hs_mbuf_from_flat(d, (uint16_t)n);
        if (!om) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
        int rc = ble_gatts_notify_custom(c, s_evt_handle, om);
        if (rc != BLE_HS_ENOMEM && rc != BLE_HS_EBUSY) return;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void tdk_cfg_send_live(uint32_t levels, uint32_t pressed, uint8_t layers, const uint16_t adc[TDK_NADC], uint64_t mx)
{
    uint8_t f[19 + 2 * TDK_NADC];
    notify(f, tdk_proto_live(f, levels, pressed, layers, adc, mx));
}

static int env_commit(void *ctx, const tdk_config_t *c)
{
    (void)ctx;
    if (tdk_store_save(c) != 0) return -1;
    s_pending = *c;
    s_has_pending = true;
    return 0;
}
static void env_monitor(void *ctx, int on, int pull) { (void)ctx; s_mon = on; tdk_hw_monitor(on, (uint8_t)pull); }
static void env_forget(void *ctx) { (void)ctx; tdk_ble_clear_bonds(); }
static int env_led_test(void *ctx, uint8_t mode, uint8_t gpio, uint8_t a, uint8_t r, uint8_t g, uint8_t b, uint16_t dur)
{
    (void)ctx;
    if (mode == 0) return tdk_led_test(0, 0, 0, 0, 0, 0, 0, esp_timer_get_time() / 1000);
    int ix = tdk_pin_index(gpio);
    if (ix < 0 || s_p.cur.pins[ix].role != TDK_ROLE_UNUSED) return -1;   // only a pin that is free (not a key) and that the chip offers
    if (mode == 1 && (tdk_pin_info[ix].flags & TDK_PINF_INPUT_ONLY)) return -1;
    return tdk_led_test(mode, gpio, a, r, g, b, dur, esp_timer_get_time() / 1000);
}

static int env_ir_meta(void *ctx, uint8_t slot, uint16_t *n, uint8_t *carrier, char name[TDK_IR_NAMELEN])
{
    (void)ctx;
    tdk_ir_meta_t m;
    int rc = tdk_ir_meta(slot, &m);
    if (rc == 0) { *n = m.n; *carrier = m.carrier_khz; memcpy(name, m.name, TDK_IR_NAMELEN); }
    return rc;
}
static int env_ir_read(void *ctx, uint8_t slot, uint16_t first, uint8_t count, uint16_t *out) { (void)ctx; return tdk_ir_read(slot, first, count, out); }
static int env_ir_write(void *ctx, uint8_t slot, const char *name, uint8_t carrier, uint16_t n, const uint16_t *raw) { (void)ctx; return tdk_ir_write(slot, name, carrier, n, raw); }
static int env_ir_delete(void *ctx, uint8_t slot) { (void)ctx; return tdk_ir_delete(slot); }
static int env_ir_send(void *ctx, uint8_t slot) { (void)ctx; return tdk_ir_send_now(slot); }
static int env_ir_learn(void *ctx, int on) { (void)ctx; return tdk_ir_learn(on); }
static int env_ir_state(void *ctx, uint16_t *n, uint8_t *carrier) { (void)ctx; return tdk_ir_learn_state(n, carrier); }
static int env_ir_save(void *ctx, uint8_t slot, const char *name) { (void)ctx; return tdk_ir_save_draft(slot, name); }

static void cfg_task(void *arg)
{
    (void)arg;
    frame_t f;
    static uint8_t resp[TDK_PROTO_MAXFRAME];
    for (;;) {
        xQueueReceive(s_rq, &f, portMAX_DELAY);
        if (f.n == FRAME_SESSION_END) { tdk_proto_session_end(&s_p); continue; }
        if (s_conn != 0xFFFF) s_p.mtu = ble_att_mtu(s_conn);   // the exchange may have finished after the subscription
        size_t n = tdk_proto_handle(&s_p, f.d, f.n, resp, sizeof resp);
        if (n == 0) continue;
        if (n > (size_t)(s_p.mtu > 3 ? s_p.mtu - 3 : 0)) { resp[2] = TDK_ST_STATE; n = 3; }   // the link's MTU cannot carry this response
        notify(resp, n);
        if (s_p.post) {
            vTaskDelay(pdMS_TO_TICKS(300));   // let the response leave first
            if (s_p.post == TDK_POST_FACTORY) { tdk_store_reset(); tdk_ir_erase_all(); tdk_ble_clear_bonds(); }
            esp_restart();
        }
    }
}

void tdk_cfg_init(const tdk_config_t *cur)
{
    tdk_proto_init(&s_p, (tdk_proto_env_t){ env_commit, env_monitor, env_forget, NULL, tdk_ota_begin, tdk_ota_write, tdk_ota_end, tdk_ota_abort, tdk_ota_max(), env_led_test,
                                       env_ir_meta, env_ir_read, env_ir_write, env_ir_delete, env_ir_send, env_ir_learn, env_ir_state, env_ir_save }, cur);
    s_rq = xQueueCreate(24, sizeof(frame_t));   // the page may stream several firmware chunks without waiting for each answer
    xTaskCreate(cfg_task, "cfg", 12288, NULL, 4, NULL);
}
