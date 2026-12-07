// SPDX-License-Identifier: MIT
// Test rig for tapdeck: a BLE HID *host* on a second C3. It connects to the device under test (TC_TARGET = its BLE address,
// "aa:bb:cc:dd:ee:ff"), pairs, reads the report map, subscribes to every HID report and prints what it receives, one line each:
//   TC map len=<n> crc=<hex>   TC rptref id=<n> handle=<h>   TC subscribed id=<n>   TC READY   TC RX id=<n> len=<n> hex=<...>
// Lines starting with "TC " are parsed by tools/bt_check.py. It forgets its bonds on every boot so each run pairs from scratch.
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "esp_bt.h"
#include "nvs_flash.h"

void ble_store_config_init(void);

#ifndef TC_TARGET
#error "set TC_TARGET=aa:bb:cc:dd:ee:ff (the BLE address the DUT logs)"
#endif

typedef struct { uint16_t uuid, def, val; } chr_t;
static chr_t s_chr[24]; static int s_nchr;
static int s_i;
static uint16_t s_conn = 0xFFFF;
static uint16_t s_ref_h, s_ccc_h, s_rpt_val_h;
static struct { uint16_t handle; uint8_t id; } s_rpt[4]; static int s_nrpt;
static uint8_t s_map[512]; static int s_maplen;
static uint8_t s_own;
static ble_addr_t s_target;

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}

static void scan(void);
static void step(void);

static int on_write_ccc(uint16_t ch, const struct ble_gatt_error *e, struct ble_gatt_attr *a, void *arg)
{
    (void)ch; (void)a; (void)arg;
    if (e->status != 0) { printf("TC ERROR ccc write status=%d\n", e->status); return 0; }
    printf("TC subscribed id=%d\n", s_rpt[s_nrpt - 1].id);
    s_i++; step();
    return 0;
}

static int on_read_ref(uint16_t ch, const struct ble_gatt_error *e, struct ble_gatt_attr *a, void *arg)
{
    (void)ch; (void)arg;
    if (e->status != 0 || !a) { printf("TC ERROR rptref read status=%d\n", e->status); return 0; }
    uint8_t ref[2] = { 0 };
    os_mbuf_copydata(a->om, 0, 2, ref);
    s_rpt[s_nrpt].handle = s_rpt_val_h; s_rpt[s_nrpt].id = ref[0]; s_nrpt++;
    printf("TC rptref id=%d type=%d handle=%d\n", ref[0], ref[1], s_rpt_val_h);
    static const uint8_t on[2] = { 1, 0 };
    ble_gattc_write_flat(s_conn, s_ccc_h, on, 2, on_write_ccc, NULL);
    return 0;
}

static int on_dsc(uint16_t ch, const struct ble_gatt_error *e, uint16_t chr_val, const struct ble_gatt_dsc *d, void *arg)
{
    (void)ch; (void)chr_val; (void)arg;
    if (e->status == 0) {
        uint16_t u = ble_uuid_u16(&d->uuid.u);
        printf("TC dsc uuid=0x%04x handle=%d (chr val %d)\n", u, d->handle, chr_val);
        if (u == 0x2908) s_ref_h = d->handle;
        if (u == 0x2902) s_ccc_h = d->handle;
        return 0;
    }
    if (!s_ref_h) { printf("TC ERROR report reference descriptor missing\n"); return 0; }
    if (!s_ccc_h) { printf("TC skip report without notifications (output/feature report) val=%d\n", s_rpt_val_h); s_i++; step(); return 0; }
    ble_gattc_read(s_conn, s_ref_h, on_read_ref, NULL);
    return 0;
}

static int on_map(uint16_t ch, const struct ble_gatt_error *e, struct ble_gatt_attr *a, void *arg)
{
    (void)ch; (void)arg;
    if (e->status == 0 && a) {
        int n = OS_MBUF_PKTLEN(a->om);
        if (s_maplen + n <= (int)sizeof s_map) { os_mbuf_copydata(a->om, 0, n, s_map + s_maplen); s_maplen += n; }
        return 0;
    }
    printf("TC map len=%d crc=%08lx\n", s_maplen, (unsigned long)crc32(s_map, s_maplen));
    s_i++; step();
    return 0;
}

static void step(void)
{
    while (s_i < s_nchr && s_chr[s_i].uuid != 0x2A4B && s_chr[s_i].uuid != 0x2A4D) s_i++;
    if (s_i >= s_nchr) { printf("TC READY subs=%d\n", s_nrpt); return; }
    chr_t *c = &s_chr[s_i];
    if (c->uuid == 0x2A4B) { s_maplen = 0; ble_gattc_read_long(s_conn, c->val, 0, on_map, NULL); return; }
    s_ref_h = s_ccc_h = 0; s_rpt_val_h = c->val;
    uint16_t end = (s_i + 1 < s_nchr) ? (uint16_t)(s_chr[s_i + 1].def - 1) : 0xFFFF;
    ble_gattc_disc_all_dscs(s_conn, c->val, end, on_dsc, NULL);   // start = the value handle: NimBLE begins at the next attribute
}

static int on_chr(uint16_t ch, const struct ble_gatt_error *e, const struct ble_gatt_chr *c, void *arg)
{
    (void)ch; (void)arg;
    if (e->status == 0) {
        if (s_nchr < 24) s_chr[s_nchr++] = (chr_t){ ble_uuid_u16(&c->uuid.u), c->def_handle, c->val_handle };
        return 0;
    }
    printf("TC discovered %d characteristics\n", s_nchr);
    s_i = 0; s_nrpt = 0; step();
    return 0;
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
        static uint8_t known[40][6]; static int nk; static int total;
        total++;
        int dup = 0; for (int i = 0; i < nk; i++) if (!memcmp(known[i], ev->disc.addr.val, 6)) dup = 1;
        if (!dup && nk < 40) {   // the first 12 distinct advertisers: proves the scanner hears something
            memcpy(known[nk++], ev->disc.addr.val, 6);
            printf("TC seen %02x:%02x:%02x:%02x:%02x:%02x type=%d evtype=%d rssi=%d total=%d\n", ev->disc.addr.val[5], ev->disc.addr.val[4], ev->disc.addr.val[3], ev->disc.addr.val[2], ev->disc.addr.val[1], ev->disc.addr.val[0], ev->disc.addr.type, ev->disc.event_type, ev->disc.rssi, total);
        }
        if (memcmp(ev->disc.addr.val, s_target.val, 6) == 0) { static int tn; if (tn++ < 5) printf("TC target report type=%d evtype=%d rssi=%d\n", ev->disc.addr.type, ev->disc.event_type, ev->disc.rssi); }
        if (ev->disc.addr.type == s_target.type && memcmp(ev->disc.addr.val, s_target.val, 6) == 0 &&
            (ev->disc.event_type == BLE_HCI_ADV_RPT_EVTYPE_ADV_IND || ev->disc.event_type == BLE_HCI_ADV_RPT_EVTYPE_DIR_IND)) {
            printf("TC found target rssi=%d\n", ev->disc.rssi);
            ble_gap_disc_cancel();
            int rc = ble_gap_connect(s_own, &ev->disc.addr, 5000, NULL, gap_event, NULL);
            if (rc != 0) { printf("TC ERROR connect rc=%d\n", rc); scan(); }
        }
        break;
    }
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status != 0) { printf("TC connect failed status=%d\n", ev->connect.status); scan(); break; }
        s_conn = ev->connect.conn_handle; s_nchr = 0;
        printf("TC connected handle=%d\n", s_conn);
        ble_gap_security_initiate(s_conn);
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        printf("TC enc status=%d\n", ev->enc_change.status);
        if (ev->enc_change.status == 0) ble_gattc_disc_all_chrs(s_conn, 1, 0xFFFF, on_chr, NULL);
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        struct ble_gap_conn_desc d;
        if (ble_gap_conn_find(ev->repeat_pairing.conn_handle, &d) == 0) ble_store_util_delete_peer(&d.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_NOTIFY_RX: {
        int id = 0; for (int i = 0; i < s_nrpt; i++) if (s_rpt[i].handle == ev->notify_rx.attr_handle) id = s_rpt[i].id;
        uint8_t b[32]; int n = OS_MBUF_PKTLEN(ev->notify_rx.om); if (n > (int)sizeof b) n = sizeof b;
        os_mbuf_copydata(ev->notify_rx.om, 0, n, b);
        char hex[65]; for (int i = 0; i < n; i++) sprintf(hex + 2 * i, "%02x", b[i]);
        printf("TC RX id=%d len=%d hex=%s\n", id, n, hex);
        break;
    }
    case BLE_GAP_EVENT_DISCONNECT:
        printf("TC disconnected reason=%d\n", ev->disconnect.reason);
        s_conn = 0xFFFF; s_nrpt = 0; scan();
        break;
    default: break;
    }
    return 0;
}

static void scan(void)
{
    struct ble_gap_disc_params p = { .itvl = 0x30, .window = 0x30, .filter_duplicates = 0, .passive = 1 };   // active scan, 60 ms interval, 30 ms window
    int rc = ble_gap_disc(s_own, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) printf("TC ERROR scan rc=%d\n", rc);
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own);
    ble_store_clear();   // always pair from scratch
    unsigned a[6];
    sscanf(TC_TARGET, "%x:%x:%x:%x:%x:%x", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]);
    for (int i = 0; i < 6; i++) s_target.val[5 - i] = (uint8_t)a[i];
#ifdef TC_TARGET_RANDOM
    s_target.type = BLE_ADDR_RANDOM;   // the DUT in XInput mode advertises with a static random address
#else
    s_target.type = BLE_ADDR_PUBLIC;
#endif
    printf("TC scanning for %s\n", TC_TARGET);
    scan();
}

static void host_task(void *p) { (void)p; nimble_port_run(); nimble_port_freertos_deinit(); }

void app_main(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { nvs_flash_erase(); nvs_flash_init(); }
    nimble_port_init();
    // two boards a few cm apart saturate each other's receiver at the default power
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_N24);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_SCAN, ESP_PWR_LVL_N24);
    for (int i = 0; i < 3; i++) esp_ble_tx_power_set((esp_ble_power_type_t)(ESP_BLE_PWR_TYPE_CONN_HDL0 + i), ESP_PWR_LVL_N24);
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
}
