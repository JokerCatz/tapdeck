// SPDX-License-Identifier: MIT
#include "ir.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "driver/gpio.h"
#include "driver/rmt_rx.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"

static const char *TAG = "ir";
#define NS "tapdeck"
#define RMT_RES_HZ 1000000
#define RMT_PIECE 32000                 // RMT durations are 15 bits: a longer mark or space is split into same-level pieces
#define RX_SYMBOLS 640                  // 1280 entries: long air-conditioner frames fit
#define RX_IDLE_NS 30000000             // a frame ends after 30 ms of silence
#define RX_GLITCH_NS 3000
#define LEARN_MS 20000
#define MIN_ENTRIES 6                   // shorter captures are noise

enum { C_SEND, C_STOP, C_LEARN, C_LEARN_STOP, C_CONFIG };
typedef struct { uint8_t cmd, slot, rep, tx, rx; } cmd_t;

static QueueHandle_t s_q;
static rmt_channel_handle_t s_tx;
static rmt_encoder_handle_t s_copy;
static uint8_t s_tx_gpio = 0xFF, s_rx_gpio = 0xFF;
static uint16_t s_draft[TDK_IR_MAXRAW];
static tdk_ir_meta_t s_dmeta;
static volatile uint8_t s_lstate;       // tdk_ir_learn_state()

// ---- storage: NVS blob "irN" = n u16, carrier u8, reserved u8, name[16], then n x u16 ---------------------------------------------------------------
#define HDR 20
static void key(uint8_t slot, char *k) { snprintf(k, 8, "ir%u", slot); }

static int load(uint8_t slot, tdk_ir_meta_t *m, uint16_t *raw, size_t cap)   // raw may be NULL
{
    if (slot == TDK_IR_DRAFT) {
        if (m) *m = s_dmeta;
        if (raw) memcpy(raw, s_draft, (s_dmeta.n < cap ? s_dmeta.n : cap) * 2);
        return 0;
    }
    if (slot >= TDK_NIR) return -1;
    nvs_handle_t h; char k[8]; key(slot, k);
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) { if (m) memset(m, 0, sizeof *m); return 0; }
    size_t len = 0;
    esp_err_t e = nvs_get_blob(h, k, NULL, &len);
    if (e != ESP_OK || len < HDR || len > HDR + 2 * TDK_IR_MAXRAW) { nvs_close(h); if (m) memset(m, 0, sizeof *m); return 0; }
    uint8_t *buf = malloc(len);
    if (!buf) { nvs_close(h); return -2; }
    e = nvs_get_blob(h, k, buf, &len);
    nvs_close(h);
    if (e != ESP_OK) { free(buf); if (m) memset(m, 0, sizeof *m); return 0; }
    uint16_t n = (uint16_t)(buf[0] | (buf[1] << 8));
    if (n == 0 || n > TDK_IR_MAXRAW || len != (size_t)HDR + 2u * n) { free(buf); if (m) memset(m, 0, sizeof *m); return 0; }
    if (m) { m->n = n; m->carrier_khz = buf[2]; memcpy(m->name, buf + 4, TDK_IR_NAMELEN); m->name[TDK_IR_NAMELEN - 1] = 0; }
    if (raw) for (size_t i = 0; i < n && i < cap; i++) raw[i] = (uint16_t)(buf[HDR + 2 * i] | (buf[HDR + 2 * i + 1] << 8));
    free(buf);
    return 0;
}

int tdk_ir_meta(uint8_t slot, tdk_ir_meta_t *m) { return load(slot, m, NULL, 0); }

int tdk_ir_read(uint8_t slot, uint16_t first, uint8_t count, uint16_t *out)
{
    tdk_ir_meta_t m;
    uint16_t *all = malloc(TDK_IR_MAXRAW * 2);
    if (!all) return -2;
    int rc = load(slot, &m, all, TDK_IR_MAXRAW);
    if (rc == 0 && ((unsigned)first + count > m.n)) rc = -1;
    if (rc == 0) memcpy(out, all + first, (size_t)count * 2);
    free(all);
    return rc;
}

static int valid_name(const char *name)
{
    int k = 0;
    while (k < TDK_IR_NAMELEN && name[k]) { if ((unsigned char)name[k] < 0x20 || (unsigned char)name[k] > 0x7e) return 0; k++; }
    return k < TDK_IR_NAMELEN;
}

int tdk_ir_write(uint8_t slot, const char *name, uint8_t carrier_khz, uint16_t n, const uint16_t *raw)
{
    if (slot >= TDK_NIR || n == 0 || n > TDK_IR_MAXRAW || !valid_name(name) || (carrier_khz && (carrier_khz < 20 || carrier_khz > 60))) return -1;
    size_t len = (size_t)HDR + 2u * n;
    uint8_t *buf = calloc(1, len);
    if (!buf) return -2;
    buf[0] = (uint8_t)n; buf[1] = (uint8_t)(n >> 8); buf[2] = carrier_khz;
    strncpy((char *)buf + 4, name, TDK_IR_NAMELEN - 1);
    for (size_t i = 0; i < n; i++) { buf[HDR + 2 * i] = (uint8_t)raw[i]; buf[HDR + 2 * i + 1] = (uint8_t)(raw[i] >> 8); }
    nvs_handle_t h; char k[8]; key(slot, k);
    int rc = -2;
    if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
        esp_err_t e = nvs_set_blob(h, k, buf, len);
        if (e == ESP_OK) e = nvs_commit(h);
        nvs_close(h);
        rc = e == ESP_OK ? 0 : -2;
    }
    free(buf);
    return rc;
}

int tdk_ir_delete(uint8_t slot)
{
    if (slot >= TDK_NIR) return -1;
    nvs_handle_t h; char k[8]; key(slot, k);
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return -2;
    esp_err_t e = nvs_erase_key(h, k);
    if (e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -2;
}

void tdk_ir_erase_all(void) { for (uint8_t s = 0; s < TDK_NIR; s++) tdk_ir_delete(s); }

int tdk_ir_save_draft(uint8_t slot, const char *name)
{
    if (s_dmeta.n == 0) return -1;
    return tdk_ir_write(slot, name, s_dmeta.carrier_khz, s_dmeta.n, s_draft);
}

// ---- transmit -------------------------------------------------------------------------------------------------------------------------------------
static void tx_close(void)
{
    if (s_tx) { rmt_disable(s_tx); rmt_del_channel(s_tx); s_tx = NULL; }
    if (s_copy) { rmt_del_encoder(s_copy); s_copy = NULL; }
}

static void tx_open(void)
{
    tx_close();
    if (s_tx_gpio == 0xFF) return;
    rmt_tx_channel_config_t tc = { .gpio_num = s_tx_gpio, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = RMT_RES_HZ, .mem_block_symbols = 48, .trans_queue_depth = 2 };
    rmt_copy_encoder_config_t cc = {};
    if (rmt_new_tx_channel(&tc, &s_tx) != ESP_OK || rmt_new_copy_encoder(&cc, &s_copy) != ESP_OK || rmt_enable(s_tx) != ESP_OK) { ESP_LOGW(TAG, "transmit channel failed"); tx_close(); }
}

static int send_raw(const uint16_t *us, size_t n, uint32_t carrier_khz)
{
    if (!s_tx || !n) return -1;
    size_t cap = n * 3 + 2, np = 0;
    uint16_t *dur = malloc(cap * 2);
    uint8_t *lvl = malloc(cap);
    if (!dur || !lvl) { free(dur); free(lvl); return -2; }
    for (size_t i = 0; i < n; i++) {
        uint32_t left = us[i];
        while (left) { uint32_t piece = left > RMT_PIECE ? RMT_PIECE : left; dur[np] = (uint16_t)piece; lvl[np] = (i % 2 == 0); np++; left -= piece; }
    }
    size_t ns = (np + 1) / 2;
    rmt_symbol_word_t *sym = calloc(ns ? ns : 1, sizeof *sym);
    if (!sym) { free(dur); free(lvl); return -2; }
    for (size_t i = 0; i < ns; i++) {
        sym[i].level0 = lvl[2 * i]; sym[i].duration0 = dur[2 * i];
        if (2 * i + 1 < np) { sym[i].level1 = lvl[2 * i + 1]; sym[i].duration1 = dur[2 * i + 1]; }
    }
    free(dur); free(lvl);
    rmt_carrier_config_t car = { .frequency_hz = carrier_khz * 1000, .duty_cycle = 0.33f };
    int rc = rmt_apply_carrier(s_tx, carrier_khz ? &car : NULL) == ESP_OK ? 0 : -3;
    if (rc == 0) {
        rmt_transmit_config_t t = { .loop_count = 0 };
        if (rmt_transmit(s_tx, s_copy, sym, ns * sizeof *sym, &t) != ESP_OK || rmt_tx_wait_all_done(s_tx, 2000) != ESP_OK) rc = -3;
    }
    free(sym);
    return rc;
}

static int send_slot(uint8_t slot)
{
    tdk_ir_meta_t m;
    uint16_t *raw = malloc(TDK_IR_MAXRAW * 2);
    if (!raw) return -2;
    int rc = load(slot, &m, raw, TDK_IR_MAXRAW);
    if (rc == 0) rc = m.n ? send_raw(raw, m.n, m.carrier_khz) : -1;
    free(raw);
    return rc;
}

// ---- receive (learning): the channel exists only while a signal is awaited ------------------------------------------------------------------------
static QueueHandle_t s_rxq;
static bool IRAM_ATTR rx_done(rmt_channel_handle_t ch, const rmt_rx_done_event_data_t *d, void *ud)
{
    (void)ch; (void)ud;
    BaseType_t woken = pdFALSE;
    uint32_t n = (uint32_t)d->num_symbols;
    xQueueSendFromISR(s_rxq, &n, &woken);
    return woken == pdTRUE;
}

static void learn_run(void)
{
    if (s_lstate != 1) return;   // cancelled before it began
    if (s_rx_gpio == 0xFF) { s_lstate = 3; return; }
    rmt_symbol_word_t *buf = malloc(RX_SYMBOLS * sizeof *buf);
    rmt_channel_handle_t rx = NULL;
    s_rxq = xQueueCreate(2, sizeof(uint32_t));
    rmt_rx_channel_config_t rc = { .gpio_num = s_rx_gpio, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = RMT_RES_HZ, .mem_block_symbols = 48 };
    rmt_rx_event_callbacks_t cb = { .on_recv_done = rx_done };
    if (!buf || !s_rxq || rmt_new_rx_channel(&rc, &rx) != ESP_OK) { ESP_LOGW(TAG, "receive channel failed"); s_lstate = 3; goto out; }
    rmt_rx_register_event_callbacks(rx, &cb, NULL);
    rmt_enable(rx);
    int64_t until = esp_timer_get_time() / 1000 + LEARN_MS;
    rmt_receive_config_t rcfg = { .signal_range_min_ns = RX_GLITCH_NS, .signal_range_max_ns = RX_IDLE_NS };
    s_lstate = 1;
    while (s_lstate == 1 && esp_timer_get_time() / 1000 < until) {
        if (rmt_receive(rx, buf, RX_SYMBOLS * sizeof *buf, &rcfg) != ESP_OK) { s_lstate = 3; break; }
        uint32_t ns = 0;
        for (;;) {   // wait for the frame, but notice a cancel and the deadline
            if (xQueueReceive(s_rxq, &ns, pdMS_TO_TICKS(50)) == pdTRUE) break;
            if (s_lstate != 1 || esp_timer_get_time() / 1000 >= until) break;
        }
        if (s_lstate != 1) break;
        if (!ns) continue;
        size_t k = 0; int started = 0;
        for (uint32_t i = 0; i < ns; i++) {
            int lv[2] = { buf[i].level0, buf[i].level1 };
            uint16_t du[2] = { buf[i].duration0, buf[i].duration1 };
            for (int j = 0; j < 2; j++) {
                if (du[j] == 0) continue;
                if (!started) { if (lv[j] != 0) continue; started = 1; }   // the receiver pulls its output low while it sees infrared: the first low is the first mark
                if (k < TDK_IR_MAXRAW) s_draft[k++] = du[j];
            }
        }
        if (k >= MIN_ENTRIES) {
            memset(&s_dmeta, 0, sizeof s_dmeta);
            s_dmeta.n = (uint16_t)k; s_dmeta.carrier_khz = 38;
            s_lstate = 2;
        }   // else: noise, listen again
    }
    if (s_lstate == 1) s_lstate = 3;   // deadline
    rmt_disable(rx); rmt_del_channel(rx);
out:
    free(buf);
    if (s_rxq) { vQueueDelete(s_rxq); s_rxq = NULL; }
}

// ---- the task -------------------------------------------------------------------------------------------------------------------------------------
static void ir_task(void *arg)
{
    (void)arg;
    cmd_t c;
    int held = -1, rep = 0;   // the slot being repeated and its interval in ms
    for (;;) {
        TickType_t wait = held >= 0 && rep > 0 ? pdMS_TO_TICKS(rep) : portMAX_DELAY;
        if (xQueueReceive(s_q, &c, wait) != pdTRUE) {   // the repeat interval passed with the key still down
            if (held >= 0) send_slot((uint8_t)held);
            continue;
        }
        switch (c.cmd) {
        case C_SEND:
            if (s_lstate == 1) break;   // never send while a receiver is listening
            if (send_slot(c.slot) != 0) ESP_LOGW(TAG, "send slot %u failed", c.slot);
            held = c.rep ? c.slot : -1; rep = c.rep * 10;
            break;
        case C_STOP: held = -1; break;
        case C_CONFIG: held = -1; s_tx_gpio = c.tx; s_rx_gpio = c.rx; tx_open(); break;
        case C_LEARN: {
            held = -1; learn_run();
            cmd_t d;   // keys pressed while the receiver listened are stale now: drop them, but obey a new pin configuration
            while (xQueueReceive(s_q, &d, 0) == pdTRUE) if (d.cmd == C_CONFIG) { s_tx_gpio = d.tx; s_rx_gpio = d.rx; tx_open(); }
            break;
        }
        default: break;
        }
    }
}

void tdk_ir_init(void)
{
    if (s_q) return;
    s_q = xQueueCreate(8, sizeof(cmd_t));
    xTaskCreate(ir_task, "ir", 4096, NULL, 4, NULL);
}

static void post(cmd_t c) { if (s_q) xQueueSend(s_q, &c, 0); }
void tdk_ir_config(uint8_t tx, uint8_t rx) { post((cmd_t){ .cmd = C_CONFIG, .tx = tx, .rx = rx }); }
void tdk_ir_press(uint8_t slot, uint8_t rep) { post((cmd_t){ .cmd = C_SEND, .slot = slot, .rep = rep }); }
void tdk_ir_release(void) { post((cmd_t){ .cmd = C_STOP }); }
int tdk_ir_send_now(uint8_t slot) { if (slot >= TDK_NIR && slot != TDK_IR_DRAFT) return -1; post((cmd_t){ .cmd = C_SEND, .slot = slot }); return 0; }

int tdk_ir_learn(int on)
{
    if (!on) { if (s_lstate == 1) s_lstate = 0; return 0; }
    if (s_rx_gpio == 0xFF) return -1;
    if (s_lstate == 1) return 0;
    s_lstate = 1;   // set now so the page's next poll already says "waiting"
    post((cmd_t){ .cmd = C_LEARN });
    return 0;
}

int tdk_ir_learn_state(uint16_t *n, uint8_t *carrier)
{
    if (n) *n = s_dmeta.n;
    if (carrier) *carrier = s_dmeta.carrier_khz;
    return s_lstate;
}
