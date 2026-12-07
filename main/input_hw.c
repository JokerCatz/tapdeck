// SPDX-License-Identifier: MIT
#include "input_hw.h"
#include <string.h>
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "input";
static tdk_input_t s_in;
static adc_oneshot_unit_handle_t s_adc;
static QueueHandle_t s_q;
static SemaphoreHandle_t s_mx;
static volatile uint32_t s_levels;
static uint16_t s_raw[TDK_NPINS];
static bool s_mon;
static uint8_t s_mon_pull;
static uint32_t s_used;   // pins this module has configured (so reconfiguring can release them)

static void on_event(void *ctx, tdk_ev_t ev)
{
    (void)ctx;
    xQueueSend(s_q, &ev, 0);   // a full queue drops the event; the consumer is far faster than a human
}

static void pin_input(gpio_num_t g, uint8_t pull)
{
    gpio_config_t gc = { .pin_bit_mask = 1ULL << g, .mode = GPIO_MODE_INPUT, .pull_up_en = pull == TDK_PULL_UP, .pull_down_en = pull == TDK_PULL_DOWN };
    ESP_ERROR_CHECK(gpio_config(&gc));
}

// Caller holds s_mx (or the scan task is not running yet).
static void apply(void)
{
    for (int i = 0; i < TDK_NPINS; i++) {
        gpio_num_t g = (gpio_num_t)tdk_pin_info[i].gpio;
        const tdk_pin_cfg_t *c = &s_in.cfg[i];
        if (s_used & (1u << i)) { gpio_reset_pin(g); s_used &= ~(1u << i); }
        switch (c->role) {
        case TDK_ROLE_BUTTON: case TDK_ROLE_ENC_A: case TDK_ROLE_ENC_B: pin_input(g, c->pull); s_used |= 1u << i; break;
        case TDK_ROLE_ANALOG: if (s_mon) { pin_input(g, TDK_PULL_NONE); s_used |= 1u << i; } break;   // digital view only while discovering
        default: if (s_mon) { pin_input(g, s_mon_pull); s_used |= 1u << i; } break;
        }
    }
}

static uint32_t read_levels(void)
{
    uint32_t l = 0;
    for (int i = 0; i < TDK_NPINS; i++)
        if ((s_used & (1u << i)) && gpio_get_level((gpio_num_t)tdk_pin_info[i].gpio)) l |= 1u << i;
    return l;
}

static void scan_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    unsigned n = 0;
    for (;;) {
        xSemaphoreTake(s_mx, portMAX_DELAY);
        s_levels = read_levels();
        const uint16_t *adc = NULL;
        if ((n++ & 3) == 0) {   // analog every 4 ms
            for (int i = 0; i < TDK_NPINS; i++) {
                int v = 0;
                if (tdk_pin_info[i].adc_ch >= 0 && (s_mon || s_in.cfg[i].role == TDK_ROLE_ANALOG) &&
                    adc_oneshot_read(s_adc, (adc_channel_t)tdk_pin_info[i].adc_ch, &v) == ESP_OK)
                    s_raw[i] = (uint16_t)v;
            }
            adc = s_raw;
        }
        tdk_input_tick(&s_in, s_levels, adc, on_event, NULL);
        xSemaphoreGive(s_mx);
        vTaskDelayUntil(&last, 1);   // CONFIG_FREERTOS_HZ=1000
    }
}

QueueHandle_t tdk_hw_start(const tdk_pin_cfg_t *cfg)
{
    char err[64];
    if (tdk_cfg_validate(cfg, err, sizeof err) != 0) { ESP_LOGE(TAG, "bad config: %s", err); return NULL; }
    s_q = xQueueCreate(64, sizeof(tdk_ev_t));
    s_mx = xSemaphoreCreateMutex();
    adc_oneshot_unit_init_cfg_t u = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&u, &s_adc));
    adc_oneshot_chan_cfg_t cc = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    for (int i = 0; i < TDK_NPINS; i++)
        if (tdk_pin_info[i].adc_ch >= 0) ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, (adc_channel_t)tdk_pin_info[i].adc_ch, &cc));
    tdk_input_init(&s_in, cfg);
    apply();
    xTaskCreate(scan_task, "scan", 3072, NULL, 10, NULL);
    return s_q;
}

void tdk_hw_reconfigure(const tdk_pin_cfg_t *cfg)
{
    xSemaphoreTake(s_mx, portMAX_DELAY);
    tdk_input_init(&s_in, cfg);
    apply();
    xSemaphoreGive(s_mx);
}

void tdk_hw_monitor(bool on, uint8_t pull)
{
    xSemaphoreTake(s_mx, portMAX_DELAY);
    s_mon = on; s_mon_pull = pull;
    apply();
    xSemaphoreGive(s_mx);
}

uint32_t tdk_hw_pressed(void) { return s_in.pressed; }
uint32_t tdk_hw_levels(void) { return s_levels; }
uint16_t tdk_hw_analog(int pin) { return tdk_input_analog(&s_in, pin); }
uint16_t tdk_hw_raw_adc(int pin) { return s_raw[pin]; }
