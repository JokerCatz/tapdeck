// SPDX-License-Identifier: MIT
#include "led.h"
#include <string.h>
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "pins.h"
#include "config.h"
#include "led_pattern.h"

static const char *TAG = "led";
static SemaphoreHandle_t s_mx;   // the status pattern (main loop) and the test (BLE task) share the pin
#define LOCK() do { if (!s_mx) s_mx = xSemaphoreCreateRecursiveMutex(); xSemaphoreTakeRecursive(s_mx, portMAX_DELAY); } while (0)
#define UNLOCK() xSemaphoreGiveRecursive(s_mx)
static uint8_t s_type = TDK_LED_NONE, s_gpio = 0xFF, s_flags;
static rmt_channel_handle_t s_ch;
static rmt_encoder_handle_t s_enc;
static int s_last = -1;               // last shown state, so the WS2812 is written only when it changes
static int64_t s_test_until;
static uint8_t s_test_gpio = 0xFF, s_test_mode;
static tdk_lp_t s_lp;

static void ws_close(void)
{
    if (s_ch) { rmt_disable(s_ch); rmt_del_channel(s_ch); s_ch = NULL; }
    if (s_enc) { rmt_del_encoder(s_enc); s_enc = NULL; }
}

// One WS2812 frame; the line is left low afterwards (a plain LED sharing the pin goes dark).
static int ws_write(uint8_t gpio, uint8_t order, uint8_t r, uint8_t g, uint8_t b)
{
    rmt_channel_handle_t ch; rmt_encoder_handle_t enc;
    rmt_tx_channel_config_t tc = { .gpio_num = gpio, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 2 };
    if (rmt_new_tx_channel(&tc, &ch) != ESP_OK) return -1;
    rmt_bytes_encoder_config_t be = {
        .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },
        .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },
        .flags.msb_first = 1,
    };
    rmt_new_bytes_encoder(&be, &enc);
    rmt_enable(ch);
    static const uint8_t ix[6][3] = { { 1, 0, 2 }, { 0, 1, 2 }, { 2, 0, 1 }, { 0, 2, 1 }, { 1, 2, 0 }, { 2, 1, 0 } };   // which of r,g,b goes on the wire first, second, third
    uint8_t rgb[3] = { r, g, b }, px[3];
    for (int k = 0; k < 3; k++) px[k] = rgb[ix[order < 6 ? order : 0][k]];
    for (int rep = 0; rep < 3; rep++) {   // a few frames in a row: the first one after a pin change is sometimes lost
        rmt_transmit_config_t xc = { .loop_count = 0 };
        rmt_transmit(ch, enc, px, sizeof px, &xc);
        rmt_tx_wait_all_done(ch, 100);
    }
    rmt_disable(ch); rmt_del_channel(ch); rmt_del_encoder(enc);
    gpio_reset_pin((gpio_num_t)gpio);
    gpio_set_direction((gpio_num_t)gpio, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)gpio, 0);
    return 0;
}

static void config_u(uint8_t type, uint8_t gpio, uint8_t flags)
{
    if (s_gpio != 0xFF && (s_gpio != gpio || s_type != type)) gpio_reset_pin((gpio_num_t)s_gpio);
    ws_close();
    s_type = type; s_gpio = type == TDK_LED_NONE ? 0xFF : gpio; s_flags = flags; s_last = -1;
    if (s_gpio == 0xFF) return;
    gpio_reset_pin((gpio_num_t)s_gpio);
    gpio_set_direction((gpio_num_t)s_gpio, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)s_gpio, (s_type == TDK_LED_GPIO && (s_flags & 1)) ? 1 : 0);   // off
}

static void show(int on, uint8_t r, uint8_t g, uint8_t b)
{
    if (s_gpio == 0xFF || s_test_until) return;
    int state = on ? 1 + ((r << 16) | (g << 8) | b) : 0;
    if (state == s_last) return;
    s_last = state;
    if (s_type == TDK_LED_GPIO) gpio_set_level((gpio_num_t)s_gpio, (s_flags & 1) ? !on : !!on);
    else if (s_type == TDK_LED_WS2812) ws_write(s_gpio, (s_flags >> 1) & 7, on ? r : 0, on ? g : 0, on ? b : 0);
}

static void status_u(int64_t now, int layer, int xinput)
{
    static const uint8_t col[5][3] = { { 0, 0, 40 }, { 0, 40, 0 }, { 40, 24, 0 }, { 32, 0, 32 }, { 0, 32, 32 } };   // A blue, B green, C amber, D magenta, XInput cyan
    int n = xinput ? 5 : layer + 1;
    const uint8_t *c = col[xinput ? 4 : (layer & 3)];
    int st = tdk_lp_state(&s_lp, now);   // an event pattern (layer change, key sent) wins over the idle burst
    if (st >= 0) { show(st, c[0], c[1], c[2]); return; }
    if (s_flags & TDK_LEDF_NOIDLE) { show(0, 0, 0, 0); return; }
    int64_t ph = (now + 8000) % 10000;   // first burst 2 s after boot
    int on = ph < n * 150 && (ph % 150) < 50;
    show(on, c[0], c[1], c[2]);
}

static void blink_u(int times)
{
    if (s_gpio == 0xFF) return;
    for (int i = 0; i < times; i++) {
        show(1, 40, 40, 40); vTaskDelay(pdMS_TO_TICKS(200));
        show(0, 0, 0, 0); vTaskDelay(pdMS_TO_TICKS(250));
    }
}

static void service_u(int64_t now);
static int test_u(uint8_t mode, uint8_t gpio, uint8_t a, uint8_t r, uint8_t g, uint8_t b, uint16_t duration_ms, int64_t now)
{
    if (mode == 0) { s_test_until = now; service_u(now); return 0; }
    if (mode > 2 || gpio > 48 || duration_ms == 0 || duration_ms > 10000) return -1;
    if (s_test_until && s_test_gpio != gpio) service_u(now + 1000000);   // a test on another pin is replaced: let go of the old pin first
    s_test_gpio = gpio; s_test_mode = mode; s_test_until = now + duration_ms; if (!s_test_until) s_test_until = 1;
    if (mode == 1) {
        gpio_reset_pin((gpio_num_t)gpio);
        gpio_set_direction((gpio_num_t)gpio, GPIO_MODE_OUTPUT);
        gpio_set_level((gpio_num_t)gpio, a ? 1 : 0);
    } else if (ws_write(gpio, a, r, g, b) != 0) { s_test_until = 0; ESP_LOGW(TAG, "test: RMT failed"); return -1; }
    return 0;
}

static void service_u(int64_t now)
{
    if (s_test_until && now >= s_test_until) {
        s_test_until = 0;
        if (s_test_mode == 2) ws_write(s_test_gpio, 0, 0, 0, 0);   // a WS2812 keeps its last colour: send black before letting go
        gpio_reset_pin((gpio_num_t)s_test_gpio);
        s_test_gpio = 0xFF;
        config_u(s_type, s_gpio, s_flags);   // back to the configured LED (re-opens its pin, shows nothing until the next status)
    }
}

bool tdk_led_testing(void) { return s_test_until != 0; }

void tdk_led_config(uint8_t type, uint8_t gpio, uint8_t flags) { LOCK(); config_u(type, gpio, flags); UNLOCK(); }
void tdk_led_status(int64_t now, int layer, int xinput) { LOCK(); status_u(now, layer, xinput); UNLOCK(); }
void tdk_led_event_layer(int64_t now, int layer) { LOCK(); if (s_flags & TDK_LEDF_LAYER) tdk_lp_layer(&s_lp, now, layer); UNLOCK(); }
void tdk_led_event_flash(int64_t now) { LOCK(); if (s_flags & TDK_LEDF_TRIGGER) tdk_lp_flash(&s_lp, now); UNLOCK(); }
void tdk_led_blink(int times) { LOCK(); blink_u(times); UNLOCK(); }
int tdk_led_test(uint8_t mode, uint8_t gpio, uint8_t a, uint8_t r, uint8_t g, uint8_t b, uint16_t dur, int64_t now) { LOCK(); int rc = test_u(mode, gpio, a, r, g, b, dur, now); UNLOCK(); return rc; }
void tdk_led_service(int64_t now) { LOCK(); service_u(now); UNLOCK(); }
