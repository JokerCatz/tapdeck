// SPDX-License-Identifier: MIT
#include "hid_ble.h"
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "hid_desc.h"
#include "cfg_ble.h"
#include "proto.h"
#ifdef TDK_LOWPOWER
#include "esp_bt.h"
#endif

void ble_store_config_init(void);

static const char *TAG = "ble";
#define MAX_CONN 2
#define NRPT 4

typedef struct { uint8_t idx, len, data[TDK_RPT_MAXLEN]; } rpt_t;
static struct { uint16_t h; bool used; bool sub[NRPT]; } s_conn[MAX_CONN];
static uint16_t s_val_handle[NRPT];
static uint8_t s_last[NRPT][TDK_RPT_MAXLEN];
static const uint8_t s_len_gen[NRPT] = { 8, 5, 2, 17 };
static uint8_t s_len[NRPT];   // report lengths of the active mode
static bool s_xb;             // XInput mode
static QueueHandle_t s_q;
static uint8_t s_own_addr_type;
static char s_base_name[20];
static uint8_t s_slot;   // host slot 0..2: each slot has its own address, so each computer keeps its own pairing
void tdk_ble_set_slot(int slot) { s_slot = (uint8_t)slot; }
static volatile bool s_resync, s_log;

enum { K_INFO, K_MAP, K_CTRL, K_PROTO, K_MFR, K_MODEL, K_FW, K_PNP };

static int chr_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn; (void)attr;
    static const uint8_t info[4] = { 0x11, 0x01, 0x00, 0x02 };       // HID 1.11, no country, normally connectable
    static const uint8_t proto = 1;                                  // report protocol
    static const uint8_t pnp[7] = { 0x02, 0x3A, 0x30, 0x01, 0x4D, 0x00, 0x01 };   // USB-IF source, VID 0x303A, PID 0x4D01, v1.0 (hobby use)
    static const uint8_t pnp_xb[7] = { 0x02, 0x5E, 0x04, 0x13, 0x0B, 0x09, 0x05 };   // XInput mode: the ids hosts look for (see docs/tradeoffs.md)
    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR) return 0;           // writes to the control point / protocol mode are accepted and ignored
    const void *p = NULL; size_t n = 0;
    switch ((intptr_t)arg) {
    case K_INFO: p = info; n = sizeof info; break;
    case K_MAP: if (s_xb) { p = tdk_report_map_xbox; n = sizeof tdk_report_map_xbox; } else { p = tdk_report_map; n = sizeof tdk_report_map; } break;
    case K_PROTO: p = &proto; n = 1; break;
    case K_MFR: p = "tapdeck"; n = 7; break;
    case K_MODEL: p = "C3 Super Mini"; n = 13; break;
    case K_FW: p = TDK_FW_VERSION; n = sizeof TDK_FW_VERSION - 1; break;
    case K_PNP: p = s_xb ? pnp_xb : pnp; n = sizeof pnp; break;
    default: return 0;
    }
    return os_mbuf_append(ctxt->om, p, n) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int rpt_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn; (void)attr;
    int i = (int)(intptr_t)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR) return 0;   // writes (the rumble output report) are accepted and ignored
    if (s_xb && i == 3) { static const uint8_t zero[8]; return os_mbuf_append(ctxt->om, zero, sizeof zero) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES; }
    return os_mbuf_append(ctxt->om, s_last[i], s_len[i]) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int rptref_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn; (void)attr;
    uint8_t ref[2] = { (uint8_t)((intptr_t)arg + 1), 1 };            // report id, input report
    if ((intptr_t)arg == 100) { ref[0] = 3; ref[1] = 2; }            // XInput mode: the rumble output report
    return os_mbuf_append(ctxt->om, ref, 2) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

#define RPT_CHR(i) { \
    .uuid = BLE_UUID16_DECLARE(0x2A4D), .access_cb = rpt_access, .arg = (void *)(intptr_t)(i), \
    .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_NOTIFY, .val_handle = &s_val_handle[i], \
    .descriptors = (struct ble_gatt_dsc_def[]){ { .uuid = BLE_UUID16_DECLARE(0x2908), .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC, \
                                                 .access_cb = rptref_access, .arg = (void *)(intptr_t)(i) }, { 0 } } }
#define RD_CHR(uuid16, k) { .uuid = BLE_UUID16_DECLARE(uuid16), .access_cb = chr_access, .arg = (void *)(intptr_t)(k), .flags = BLE_GATT_CHR_F_READ }

// XInput mode: the same service with a single input report (ID 1) and the rumble output report (ID 3, written by the host, ignored).
#define OUT_CHR { \
    .uuid = BLE_UUID16_DECLARE(0x2A4D), .access_cb = rpt_access, .arg = (void *)(intptr_t)3, \
    .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC, \
    .descriptors = (struct ble_gatt_dsc_def[]){ { .uuid = BLE_UUID16_DECLARE(0x2908), .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC, \
                                                 .access_cb = rptref_access, .arg = (void *)(intptr_t)100 }, { 0 } } }
static const struct ble_gatt_svc_def s_svcs_xb[] = {
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = BLE_UUID16_DECLARE(0x1812),
      .characteristics = (struct ble_gatt_chr_def[]){
          { .uuid = BLE_UUID16_DECLARE(0x2A4A), .access_cb = chr_access, .arg = (void *)K_INFO, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC },
          { .uuid = BLE_UUID16_DECLARE(0x2A4B), .access_cb = chr_access, .arg = (void *)K_MAP, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC },
          { .uuid = BLE_UUID16_DECLARE(0x2A4C), .access_cb = chr_access, .arg = (void *)K_CTRL, .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC },
          { .uuid = BLE_UUID16_DECLARE(0x2A4E), .access_cb = chr_access, .arg = (void *)K_PROTO, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP },
          RPT_CHR(0), OUT_CHR,
          { 0 } } },
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = BLE_UUID16_DECLARE(0x180A),
      .characteristics = (struct ble_gatt_chr_def[]){
          RD_CHR(0x2A29, K_MFR), RD_CHR(0x2A24, K_MODEL), RD_CHR(0x2A26, K_FW), RD_CHR(0x2A50, K_PNP),
          { 0 } } },
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &tdk_cfg_svc_uuid.u, .characteristics = tdk_cfg_chrs },
    { 0 },
};

static const struct ble_gatt_svc_def s_svcs[] = {
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = BLE_UUID16_DECLARE(0x1812),
      .characteristics = (struct ble_gatt_chr_def[]){
          { .uuid = BLE_UUID16_DECLARE(0x2A4A), .access_cb = chr_access, .arg = (void *)K_INFO, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC },
          { .uuid = BLE_UUID16_DECLARE(0x2A4B), .access_cb = chr_access, .arg = (void *)K_MAP, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC },
          { .uuid = BLE_UUID16_DECLARE(0x2A4C), .access_cb = chr_access, .arg = (void *)K_CTRL, .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC },
          { .uuid = BLE_UUID16_DECLARE(0x2A4E), .access_cb = chr_access, .arg = (void *)K_PROTO, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP },
          RPT_CHR(0), RPT_CHR(1), RPT_CHR(2), RPT_CHR(3),
          { 0 } } },
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = BLE_UUID16_DECLARE(0x180A),
      .characteristics = (struct ble_gatt_chr_def[]){
          RD_CHR(0x2A29, K_MFR), RD_CHR(0x2A24, K_MODEL), RD_CHR(0x2A26, K_FW), RD_CHR(0x2A50, K_PNP),
          { 0 } } },
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &tdk_cfg_svc_uuid.u, .characteristics = tdk_cfg_chrs },
    { 0 },
};

static int nconn(void) { int n = 0; for (int i = 0; i < MAX_CONN; i++) n += s_conn[i].used; return n; }
static int conn_idx(uint16_t h) { for (int i = 0; i < MAX_CONN; i++) if (s_conn[i].used && s_conn[i].h == h) return i; return -1; }

static int gap_event(struct ble_gap_event *ev, void *arg);

static void adv_start(void)
{
    if (nconn() >= MAX_CONN) return;
    struct ble_gap_adv_params p = { .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN,
                                    .itvl_min = BLE_GAP_ADV_ITVL_MS(30), .itvl_max = BLE_GAP_ADV_ITVL_MS(50) };
    int rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "adv start failed: %d", rc);
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        ESP_LOGI(TAG, "connect status=%d handle=%d", ev->connect.status, ev->connect.conn_handle);
        if (ev->connect.status == 0) {
            for (int i = 0; i < MAX_CONN; i++)
                if (!s_conn[i].used) { memset(&s_conn[i], 0, sizeof s_conn[i]); s_conn[i].used = true; s_conn[i].h = ev->connect.conn_handle; break; }
        }
        adv_start();   // keep advertising while a slot is free (a second client, e.g. the config page, can connect)
        break;
    case BLE_GAP_EVENT_DISCONNECT: {
        ESP_LOGI(TAG, "disconnect reason=%d", ev->disconnect.reason);
        tdk_cfg_on_disconnect(ev->disconnect.conn.conn_handle);
        int i = conn_idx(ev->disconnect.conn.conn_handle);
        if (i >= 0) memset(&s_conn[i], 0, sizeof s_conn[i]);
        adv_start();
        break;
    }
    case BLE_GAP_EVENT_ADV_COMPLETE: adv_start(); break;
    case BLE_GAP_EVENT_SUBSCRIBE: {
        tdk_cfg_on_subscribe(ev->subscribe.conn_handle, ev->subscribe.attr_handle, ev->subscribe.cur_notify);
        int i = conn_idx(ev->subscribe.conn_handle);
        if (i < 0) break;
        for (int k = 0; k < (s_xb ? 1 : NRPT); k++)
            if (ev->subscribe.attr_handle == s_val_handle[k]) { s_conn[i].sub[k] = ev->subscribe.cur_notify; if (ev->subscribe.cur_notify) s_resync = true; }
        ESP_LOGI(TAG, "subscribe attr=%d notify=%d", ev->subscribe.attr_handle, ev->subscribe.cur_notify);
        break;
    }
    case BLE_GAP_EVENT_ENC_CHANGE: {
        ESP_LOGI(TAG, "encryption change status=%d", ev->enc_change.status);
        if (ev->enc_change.status == 0) {   // ask for a short connection interval: the HID latency is the interval
            struct ble_gap_upd_params u = { .itvl_min = 6, .itvl_max = 12, .latency = 0, .supervision_timeout = 400 };
            ble_gap_update_params(ev->enc_change.conn_handle, &u);
        }
        break;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING: {   // the host forgot us and pairs again: drop the old bond
        struct ble_gap_conn_desc d;
        if (ble_gap_conn_find(ev->repeat_pairing.conn_handle, &d) == 0) ble_store_util_delete_peer(&d.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_MTU: ESP_LOGI(TAG, "mtu=%d", ev->mtu.value); break;
    case BLE_GAP_EVENT_CONN_UPDATE: ESP_LOGI(TAG, "conn params updated status=%d", ev->conn_update.status); break;
    default: break;
    }
    return 0;
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    const uint8_t tweak = (uint8_t)((s_xb ? 0x5A : 0) ^ (s_slot * 0x31));
    if (tweak) {
        // XInput mode is a different device to the hosts (other identity and descriptor), and so is every host slot above the first: each
        // gets its own address, so a host that knows one does not mix it up with another, and each keeps its own pairing.
        // Static random address derived from the public one.
        uint8_t a[6] = { 0 };
        ble_hs_id_copy_addr(BLE_ADDR_PUBLIC, a, NULL);
        a[0] ^= tweak; a[5] |= 0xC0;
        if (ble_hs_id_set_rnd(a) == 0) s_own_addr_type = BLE_OWN_ADDR_RANDOM;
    }
    struct ble_hs_adv_fields f = { 0 };
    static const ble_uuid16_t hid_uuid = BLE_UUID16_INIT(0x1812);
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.uuids16 = &hid_uuid; f.num_uuids16 = 1; f.uuids16_is_complete = 1;
    f.appearance = s_xb ? 0x03C4 : 0x03C0; f.appearance_is_present = 1;   // generic HID / gamepad
    f.uuids128 = &tdk_cfg_svc_uuid; f.num_uuids128 = 1; f.uuids128_is_complete = 1;   // lets the config page filter the device chooser
    ble_gap_adv_set_fields(&f);
    struct ble_hs_adv_fields r = { 0 };
    // The default name "tapdeck" is advertised with the last two MAC bytes ("tapdeck-2A32") so several fresh boards look different;
    // a name the user typed is advertised exactly as typed.
    uint8_t mac[6] = { 0 };
    ble_hs_id_copy_addr(BLE_ADDR_PUBLIC, mac, NULL);
    static char full[32];
    if (strcmp(s_base_name, "tapdeck") == 0) snprintf(full, sizeof full, "tapdeck-%02X%02X", mac[1], mac[0]);
    else snprintf(full, sizeof full, "%s", s_base_name);
    if (s_slot) { size_t l = strlen(full); snprintf(full + l, sizeof full - l, " %d", s_slot + 1); }   // slots 2 and 3 are told apart by name too
    ble_svc_gap_device_name_set(full);
    const char *name = full;
    r.name = (const uint8_t *)name; r.name_len = (uint8_t)strlen(name); r.name_is_complete = 1;
    ble_gap_adv_rsp_set_fields(&r);
    adv_start();
    uint8_t a[6] = { 0 };
    ble_hs_id_copy_addr(s_own_addr_type, a, NULL);
    ESP_LOGI(TAG, "advertising as \"%s\", address %02x:%02x:%02x:%02x:%02x:%02x", name, a[5], a[4], a[3], a[2], a[1], a[0]);
}

static void on_reset(int reason) { ESP_LOGW(TAG, "host reset: %d", reason); }
static void host_task(void *p) { (void)p; nimble_port_run(); nimble_port_freertos_deinit(); }

static void send_task(void *p)
{
    (void)p;
    rpt_t r;
    for (;;) {
        xQueueReceive(s_q, &r, portMAX_DELAY);
        memcpy(s_last[r.idx], r.data, r.len);
        if (s_log) { char hex[2 * TDK_RPT_MAXLEN + 1]; for (int i = 0; i < r.len; i++) sprintf(hex + 2 * i, "%02x", r.data[i]); printf("HIDRPT %d %s\n", r.idx + 1, hex); }
        for (int i = 0; i < MAX_CONN; i++) {
            if (!s_conn[i].used || !s_conn[i].sub[r.idx]) continue;
            for (int tries = 0; tries < 20; tries++) {
                struct os_mbuf *om = ble_hs_mbuf_from_flat(r.data, r.len);
                if (!om) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
                int rc = ble_gatts_notify_custom(s_conn[i].h, s_val_handle[r.idx], om);   // consumes om
                if (rc == 0 || (rc != BLE_HS_ENOMEM && rc != BLE_HS_EBUSY)) break;
                vTaskDelay(pdMS_TO_TICKS(5));   // controller buffers full: wait and retry, in order
            }
        }
    }
}

int tdk_ble_start(const char *name, int xinput)
{
    s_xb = xinput != 0;
    if (s_xb) { memset(s_len, 0, sizeof s_len); s_len[0] = TDK_XB_RPT_LEN; } else memcpy(s_len, s_len_gen, sizeof s_len);
    s_q = xQueueCreate(64, sizeof(rpt_t));
    if (nimble_port_init() != ESP_OK) return -1;
#ifdef TDK_LOWPOWER
    // Bench builds only: two boards a few cm apart saturate each other's receiver at the default power.
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_N24);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, ESP_PWR_LVL_N24);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_SCAN, ESP_PWR_LVL_N24);
    for (int i = 0; i < 3; i++) esp_ble_tx_power_set((esp_ble_power_type_t)(ESP_BLE_PWR_TYPE_CONN_HDL0 + i), ESP_PWR_LVL_N24);
#endif
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;    // "just works" pairing with bonding
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    const struct ble_gatt_svc_def *svcs = s_xb ? s_svcs_xb : s_svcs;
    if (ble_gatts_count_cfg(svcs) != 0 || ble_gatts_add_svcs(svcs) != 0) return -2;
    strlcpy(s_base_name, name, sizeof s_base_name);
    ble_svc_gap_device_name_set(name);
    ble_svc_gap_device_appearance_set(s_xb ? 0x03C4 : 0x03C0);
    ble_store_config_init();
    xTaskCreate(send_task, "hidsend", 3072, NULL, 6, NULL);
    nimble_port_freertos_init(host_task);
    return 0;
}

void tdk_ble_send(uint8_t id, const uint8_t *data, uint8_t len)
{
    if (id < 1 || id > (s_xb ? 1 : NRPT) || len != s_len[id - 1] || !s_q) return;
    rpt_t r = { .idx = (uint8_t)(id - 1), .len = len };
    memcpy(r.data, data, len);
    xQueueSend(s_q, &r, 0);
}

int tdk_ble_subscribers(void)
{
    int n = 0;
    for (int i = 0; i < MAX_CONN; i++) if (s_conn[i].used) for (int k = 0; k < NRPT; k++) n += s_conn[i].sub[k];
    return n;
}
bool tdk_ble_take_resync(void) { bool r = s_resync; s_resync = false; return r; }
void tdk_ble_clear_bonds(void) { ble_store_clear(); }
void tdk_ble_log_reports(bool on) { s_log = on; }
