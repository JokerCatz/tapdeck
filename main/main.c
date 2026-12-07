// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "input_hw.h"
#include "mapper.h"
#include "hid_state.h"
#include "hid_ble.h"
#include "store.h"
#include "cfg_ble.h"
#include "ota_hw.h"

#define LED_GPIO 8          /* blue LED, active low */
#define BOOT_GPIO 9
#define FACTORY_RESET_MS 10000
static const char *TAG = "tapdeck";

// Two config buffers: a committed config is built in the idle one and swapped in, so the scan task never reads a half-written config.
static tdk_config_t s_cfgbuf[2];
static int s_curcfg;
#define g_cfg (s_cfgbuf[s_curcfg])
static tdk_map_t g_map;
static tdk_hid_t g_hid;

static int idx_of(int gpio) { for (int i = 0; i < TDK_NPINS; i++) if (tdk_pin_info[i].gpio == gpio) return i; return -1; }

// mapper -> HID state -> report snapshots -> BLE notifications
static void sink_press(void *ctx, tdk_action_t a) { (void)ctx; tdk_hid_press(&g_hid, a); }
static void sink_release(void *ctx, tdk_action_t a) { (void)ctx; tdk_hid_release(&g_hid, a); }
static void hid_emit(void *ctx, uint8_t id, const uint8_t *d, uint8_t len) { (void)ctx; tdk_ble_send(id, d, len); }

// Hold BOOT (GPIO9) for 10 s after boot: erase the stored config and restart with defaults.
static void factory_reset_task(void *arg)
{
    (void)arg;
    gpio_config_t gc = { .pin_bit_mask = 1ULL << BOOT_GPIO, .mode = GPIO_MODE_INPUT, .pull_up_en = 1 };
    gpio_config(&gc);
    int held = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100));
        held = gpio_get_level(BOOT_GPIO) ? 0 : held + 100;
        if (held >= FACTORY_RESET_MS) {
            ESP_LOGW(TAG, "factory reset");
            tdk_store_reset();
            tdk_ble_clear_bonds();
            for (int i = 0; i < 10; i++) { gpio_set_level(LED_GPIO, i & 1); vTaskDelay(pdMS_TO_TICKS(60)); }
            esp_restart();
        }
    }
}

#ifdef TDK_SELFTEST
// ---- bench self-test: drives its own pins to simulate a button, an encoder and an analog voltage; checks NVS --------------
static void bench_pins(tdk_config_t *c)
{
    int boot = idx_of(9), b = idx_of(3), ea = idx_of(5), eb = idx_of(6), an = idx_of(0);
    c->pins[boot] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5, .name = "BOOT" };
    c->pins[b] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5, .name = "TEST" };
    c->pins[ea] = (tdk_pin_cfg_t){ .role = TDK_ROLE_ENC_A, .pull = TDK_PULL_UP, .peer = (uint8_t)eb, .detent = 4, .name = "ENC" };
    c->pins[eb] = (tdk_pin_cfg_t){ .role = TDK_ROLE_ENC_B, .pull = TDK_PULL_UP, .peer = (uint8_t)ea };
    c->pins[an] = (tdk_pin_cfg_t){ .role = TDK_ROLE_ANALOG, .name = "AN0" };
}
static void sim_open_drain(int gpio)
{
    gpio_set_direction((gpio_num_t)gpio, GPIO_MODE_INPUT_OUTPUT_OD);   // 0 pulls the pad low, 1 releases it to the internal pull-up
    gpio_set_level((gpio_num_t)gpio, 1);
}
static void sim_enc(int a, int b) { gpio_set_level(5, a); gpio_set_level(6, b); vTaskDelay(pdMS_TO_TICKS(4)); }

static int nvs_selftest(void)
{
    int ok = 1;
    tdk_store_reset();
    tdk_config_t c, l;
    ok &= tdk_store_load(&l) == TDK_STORE_DEFAULT;                       // nothing stored -> defaults
    tdk_config_default(&c);
    strcpy(c.device_name, "bench"); c.keymap[1][4] = (tdk_action_t){ .type = TDK_ACT_CONSUMER, .param = 0xE9 };
    tdk_config_finalize(&c);
    ok &= tdk_store_save(&c) == 0;
    ok &= tdk_store_load(&l) == TDK_STORE_OK && memcmp(&c, &l, sizeof c) == 0;   // round trip
    tdk_config_t bad = c; bad.keymap[0][0].type = 99;                    // invalid content must not be stored
    ok &= tdk_store_save(&bad) == -1;
    ok &= tdk_store_load(&l) == TDK_STORE_OK && strcmp(l.device_name, "bench") == 0;
    // a corrupted blob in NVS (valid size, wrong crc) must fall back to defaults and say so
    bad = c; bad.device_name[0] = 'X';
    nvs_handle_t h; nvs_open("tapdeck", NVS_READWRITE, &h); nvs_set_blob(h, "cfg", &bad, sizeof bad); nvs_commit(h); nvs_close(h);
    ok &= tdk_store_load(&l) == TDK_STORE_CORRUPT && strcmp(l.device_name, "tapdeck") == 0;
    tdk_store_reset();                                                   // leave the board clean
    ok &= tdk_store_load(&l) == TDK_STORE_DEFAULT;
    return ok;
}

static void selftest_task(void *arg)
{
    QueueHandle_t q = arg;
    vTaskDelay(pdMS_TO_TICKS(1500));
    sim_open_drain(3); sim_open_drain(5); sim_open_drain(6);
    vTaskDelay(pdMS_TO_TICKS(50));
    xQueueReset(q);
    gpio_set_level(3, 0); vTaskDelay(pdMS_TO_TICKS(2)); gpio_set_level(3, 1); vTaskDelay(pdMS_TO_TICKS(30));   // 2 ms glitch: ignored
    gpio_set_level(3, 0); vTaskDelay(pdMS_TO_TICKS(30)); gpio_set_level(3, 1); vTaskDelay(pdMS_TO_TICKS(30)); // 30 ms press
    sim_enc(1, 0); sim_enc(0, 0); sim_enc(0, 1); sim_enc(1, 1);
    sim_enc(1, 0); sim_enc(0, 0); sim_enc(0, 1); sim_enc(1, 1);
    sim_enc(0, 1); sim_enc(0, 0); sim_enc(1, 0); sim_enc(1, 1);
    vTaskDelay(pdMS_TO_TICKS(50));
    int down = 0, up = 0, cw = 0, ccw = 0; tdk_ev_t e;
    while (xQueueReceive(q, &e, 0)) {
        if (e.pin == idx_of(3) && e.type == TDK_EV_BTN_DOWN) down++;
        if (e.pin == idx_of(3) && e.type == TDK_EV_BTN_UP) up++;
        if (e.type == TDK_EV_ENC_CW) cw++;
        if (e.type == TDK_EV_ENC_CCW) ccw++;
    }
    int ok_btn = down == 1 && up == 1, ok_enc = cw == 2 && ccw == 1;
    gpio_set_direction(0, GPIO_MODE_OUTPUT);
    gpio_set_level(0, 1); vTaskDelay(pdMS_TO_TICKS(300)); int hi = tdk_hw_analog(idx_of(0));
    gpio_set_level(0, 0); vTaskDelay(pdMS_TO_TICKS(300)); int lo = tdk_hw_analog(idx_of(0));
    int ok_an = hi > 3000 && lo < 200;
    int ok_nvs = nvs_selftest();
    printf("SELFTEST button %s | encoder %s | analog hi=%d lo=%d %s | nvs %s\n", ok_btn ? "PASS" : "FAIL", ok_enc ? "PASS" : "FAIL",
           hi, lo, ok_an ? "PASS" : "FAIL", ok_nvs ? "PASS" : "FAIL");
    printf("SELFTEST %s\n", ok_btn && ok_enc && ok_an && ok_nvs ? "ALL PASS" : "FAILED");
    vTaskDelete(NULL);
}
#endif

#ifdef TDK_HIDDEMO
// Bench demo: once a host has subscribed, play one fixed sequence of every report type every 6 s, so a test central can check the bytes.
static void demo_step(void)
{
    static int64_t next;
    int64_t now = esp_timer_get_time() / 1000;
    if (tdk_ble_subscribers() < (g_cfg.gamepad_mode ? 1 : 4)) { next = now + 3000; return; }
    if (now < next) return;
    next = now + 6000;
    tdk_action_t key = { TDK_ACT_KEY, 0x0204 }, wheel = { TDK_ACT_WHEEL, 3 }, vol = { TDK_ACT_CONSUMER, 0xE9 }, mb = { TDK_ACT_MOUSE_BTN, 1 };
    tdk_action_t gb = { TDK_ACT_GP_BTN, 5 }, hat = { TDK_ACT_GP_HAT, 3 }, axis = { TDK_ACT_GP_AXIS, (4 << 8) | 0x7F };
    printf("DEMO begin\n");
    tdk_hid_press(&g_hid, key); tdk_hid_release(&g_hid, key);
    tdk_hid_press(&g_hid, mb); tdk_hid_press(&g_hid, wheel); tdk_hid_release(&g_hid, wheel); tdk_hid_release(&g_hid, mb);
    tdk_hid_press(&g_hid, vol); tdk_hid_release(&g_hid, vol);
    tdk_hid_press(&g_hid, gb); tdk_hid_press(&g_hid, hat); tdk_hid_press(&g_hid, axis);
    tdk_hid_release(&g_hid, axis); tdk_hid_release(&g_hid, hat); tdk_hid_release(&g_hid, gb);
    printf("DEMO end\n");
}
#endif

void app_main(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { nvs_flash_erase(); nvs_flash_init(); }
    gpio_config_t lc = { .pin_bit_mask = 1ULL << LED_GPIO, .mode = GPIO_MODE_OUTPUT };
    gpio_config(&lc);

    int rc = tdk_store_load(&g_cfg);
    ESP_LOGI(TAG, "config: %s, device name \"%s\"", rc == TDK_STORE_OK ? "loaded" : rc == TDK_STORE_DEFAULT ? "defaults (none stored)" : "defaults (stored one was corrupt)", g_cfg.device_name);
#ifdef TDK_SELFTEST
    bench_pins(&g_cfg);
#endif
    QueueHandle_t q = tdk_hw_start(g_cfg.pins);
    if (!q) { ESP_LOGE(TAG, "input start failed"); return; }
    tdk_map_init(&g_map, &g_cfg, (tdk_sink_t){ sink_press, sink_release, NULL });
    xTaskCreate(factory_reset_task, "freset", 2048, NULL, 3, NULL);
#ifdef TDK_SELFTEST
    xTaskCreate(selftest_task, "selftest", 4096, q, 5, NULL);
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
#else
    tdk_hid_init(&g_hid, hid_emit, NULL);
    const int boot_mode = g_cfg.gamepad_mode;   // the identity is fixed for this boot; changing the mode in the config restarts the board
    tdk_hid_set_mode(&g_hid, boot_mode);
    tdk_cfg_init(&g_cfg);
    if (tdk_ble_start(g_cfg.device_name, boot_mode) != 0) ESP_LOGE(TAG, "BLE start failed");
    else tdk_ota_confirm_later(10000);   // a freshly updated image that got this far is good: cancels the automatic rollback
#ifdef TDK_TESTCRASH
    vTaskDelay(pdMS_TO_TICKS(3000)); abort();   // rollback test image (docs/testing.md)
#endif
#ifdef TDK_HIDDEMO
    tdk_ble_log_reports(true);
#endif
    int boot = idx_of(BOOT_GPIO);
    bool was_session = false;
    int64_t next_live = 0;
    uint32_t last_live_lv = 0, last_live_pr = 0;
    for (;;) {
        tdk_ev_t ev;
        bool session = tdk_cfg_session_active();
        if (session && !was_session) { tdk_map_release_all(&g_map); tdk_hid_reset(&g_hid); }   // a config page connected: pause HID
        was_session = session;

        tdk_config_t pend;
        if (tdk_cfg_take_pending(&pend)) {   // a committed config: swap it in live
            tdk_map_release_all(&g_map);
            int nxt = 1 - s_curcfg;
            s_cfgbuf[nxt] = pend;
            tdk_hw_reconfigure(s_cfgbuf[nxt].pins);
            s_curcfg = nxt;
            tdk_map_init(&g_map, &g_cfg, (tdk_sink_t){ sink_press, sink_release, NULL });
            tdk_hid_reset(&g_hid);
            while (xQueueReceive(q, &ev, 0)) {}
            ESP_LOGI(TAG, "config applied (device name \"%s\")", g_cfg.device_name);
            if (g_cfg.gamepad_mode != boot_mode) { ESP_LOGW(TAG, "gamepad mode changed: restarting"); vTaskDelay(pdMS_TO_TICKS(800)); esp_restart(); }
        }

        while (xQueueReceive(q, &ev, pdMS_TO_TICKS(10))) {
            if (session) continue;   // events are only shown on the config page while it is connected
            if (ev.type == TDK_EV_ANALOG) {
                const tdk_analog_cfg_t *a = &g_cfg.analog[ev.pin];
                if (a->target == TDK_TARGET_GP_AXIS) tdk_hid_set_axis(&g_hid, a->axis, tdk_analog_map(a, ev.value));
            } else {
                printf("IN  type=%d pin=%d (gpio%d %s) layers=0x%x\n", ev.type, ev.pin, tdk_pin_info[ev.pin].gpio, g_cfg.pins[ev.pin].name, tdk_map_active_layers(&g_map));
                tdk_map_event(&g_map, ev);
            }
        }
        if (!session) {
            tdk_hid_flush(&g_hid);
            if (tdk_ble_take_resync()) tdk_hid_resend_all(&g_hid);
        } else if (tdk_cfg_monitor_active()) {   // live view for the page: on change, and at least every 50 ms
            int64_t now = esp_timer_get_time() / 1000;
            uint32_t lv = tdk_hw_levels(), pr = tdk_hw_pressed();
            if (now >= next_live || lv != last_live_lv || pr != last_live_pr) {
                uint16_t adc[5];
                for (int k = 0; k < 5; k++) adc[k] = tdk_hw_raw_adc(k);
                tdk_cfg_send_live((uint16_t)lv, (uint16_t)pr, tdk_map_active_layers(&g_map), adc);
                next_live = now + 50; last_live_lv = lv; last_live_pr = pr;
            }
        }
        gpio_set_level(LED_GPIO, !((tdk_hw_pressed() >> boot) & 1));
#ifdef TDK_HIDDEMO
        demo_step();
#endif
    }
#endif
}
