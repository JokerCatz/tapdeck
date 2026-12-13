// SPDX-License-Identifier: MIT
#include "input_hw.h"
#include <string.h>
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"

static const char *TAG = "input";
static tdk_input_t s_in;
static adc_oneshot_unit_handle_t s_adc;
static QueueHandle_t s_q;
static SemaphoreHandle_t s_mx;
static volatile uint32_t s_levels;
static uint16_t s_raw[TDK_NPINS];
static bool s_mon;
static uint8_t s_mon_pull;
static volatile uint32_t s_reserved;   // pin indexes this module must not touch (the BOOT and LED pins)
static uint32_t s_used;   // pins this module has configured (so reconfiguring can release them)
static tdk_mx_geom_t s_mg;   // the key matrix of the current config (nr = 0: none)
static uint8_t s_mx_mode, s_mx_deb;

static void on_event(void *ctx, tdk_ev_t ev)
{
    (void)ctx;
    xQueueSend(s_q, &ev, 0);   // a full queue drops the event; the consumer is far faster than a human
}

static void pin_input(gpio_num_t g, uint8_t pull)
{
    int ix = tdk_pin_index(g);
    if (ix >= 0 && (tdk_pin_info[ix].flags & TDK_PINF_INPUT_ONLY)) pull = TDK_PULL_NONE;   // these pads have no pull resistors
    gpio_config_t gc = { .pin_bit_mask = 1ULL << g, .mode = GPIO_MODE_INPUT, .pull_up_en = pull == TDK_PULL_UP, .pull_down_en = pull == TDK_PULL_DOWN };
    ESP_ERROR_CHECK(gpio_config(&gc));
}

// Caller holds s_mx (or the scan task is not running yet).
static void apply(void)
{
    for (int i = 0; i < TDK_NPINS; i++) {
        gpio_num_t g = (gpio_num_t)tdk_pin_info[i].gpio;
        const tdk_pin_cfg_t *c = &s_in.cfg[i];
        if ((s_reserved & (1u << i)) && !s_mon) continue;   // hardware discovery looks at every pin, the BOOT button and the LED pin included
        if (s_used & (1u << i)) { gpio_reset_pin(g); s_used &= ~(1u << i); }
        switch (c->role) {
        case TDK_ROLE_BUTTON: case TDK_ROLE_SWITCH: case TDK_ROLE_ENC_A: case TDK_ROLE_ENC_B: pin_input(g, c->pull); s_used |= 1u << i; break;
        case TDK_ROLE_MROW: case TDK_ROLE_MCOL: {   // read lines idle with a pull-up, driven lines idle high-Z (they are pulled low one at a time while scanning)
            int driven = (c->role == TDK_ROLE_MROW) == (s_mg.rows_driven != 0);
            pin_input(g, driven ? TDK_PULL_NONE : TDK_PULL_UP); s_used |= 1u << i; break;
        }
        case TDK_ROLE_ANALOG: if (s_mon) { pin_input(g, TDK_PULL_NONE); s_used |= 1u << i; } break;   // digital view only while discovering
        default: if (s_mon) { pin_input(g, s_mon_pull); s_used |= 1u << i; } break;
        }
    }
}

// One electrical scan: each driven line is pulled low in turn (never high) and the read lines say which switches close it.
// raw[r] bit c = the switch of row r and column c is closed.
static void matrix_scan(uint8_t raw[TDK_MX_MAX])
{
    memset(raw, 0, TDK_MX_MAX);
    int nd = s_mg.rows_driven ? s_mg.nr : s_mg.nc, nrd = s_mg.rows_driven ? s_mg.nc : s_mg.nr;
    const int8_t *dpin = s_mg.rows_driven ? s_mg.row_pin : s_mg.col_pin, *rpin = s_mg.rows_driven ? s_mg.col_pin : s_mg.row_pin;
    for (int d = 0; d < nd; d++) {
        if (dpin[d] < 0) continue;
        gpio_num_t g = (gpio_num_t)tdk_pin_info[dpin[d]].gpio;
        gpio_set_level(g, 0); gpio_set_direction(g, GPIO_MODE_OUTPUT);
        esp_rom_delay_us(10);
        for (int k = 0; k < nrd; k++) {
            if (rpin[k] < 0 || gpio_get_level((gpio_num_t)tdk_pin_info[rpin[k]].gpio)) continue;
            if (s_mg.rows_driven) raw[d] |= (uint8_t)(1u << k); else raw[k] |= (uint8_t)(1u << d);
        }
        gpio_set_direction(g, GPIO_MODE_INPUT);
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
        if (s_mg.nr) { uint8_t raw[TDK_MX_MAX]; matrix_scan(raw); tdk_input_matrix(&s_in, raw, on_event, NULL); }
        xSemaphoreGive(s_mx);
        vTaskDelayUntil(&last, 1);   // CONFIG_FREERTOS_HZ=1000
    }
}

QueueHandle_t tdk_hw_start(const tdk_pin_cfg_t *cfg, uint8_t mx_mode, uint8_t mx_debounce)
{
    char err[64];
    if (tdk_cfg_validate(cfg, err, sizeof err) != 0 || tdk_cfg_validate_matrix(cfg, mx_mode, err, sizeof err) != 0) { ESP_LOGE(TAG, "bad config: %s", err); return NULL; }
    s_q = xQueueCreate(64, sizeof(tdk_ev_t));
    s_mx = xSemaphoreCreateMutex();
    adc_oneshot_unit_init_cfg_t u = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&u, &s_adc));
    adc_oneshot_chan_cfg_t cc = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    for (int i = 0; i < TDK_NPINS; i++)
        if (tdk_pin_info[i].adc_ch >= 0) ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, (adc_channel_t)tdk_pin_info[i].adc_ch, &cc));
    tdk_input_init(&s_in, cfg);
    tdk_input_set_matrix(&s_in, mx_mode, mx_debounce); tdk_mx_geom(cfg, mx_mode, &s_mg);
    apply();
    xTaskCreate(scan_task, "scan", 3072, NULL, 10, NULL);
    return s_q;
}

void tdk_hw_reserve(uint32_t pin_mask)
{
    if (s_mx) xSemaphoreTake(s_mx, portMAX_DELAY);
    s_reserved = pin_mask;
    if (s_mx) xSemaphoreGive(s_mx);
}

void tdk_hw_reconfigure(const tdk_pin_cfg_t *cfg, uint8_t mx_mode, uint8_t mx_debounce)
{
    xSemaphoreTake(s_mx, portMAX_DELAY);
    tdk_input_init(&s_in, cfg);
    tdk_input_set_matrix(&s_in, mx_mode, mx_debounce); tdk_mx_geom(cfg, mx_mode, &s_mg);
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
uint64_t tdk_hw_matrix(void) { return s_in.mx_pressed; }
uint32_t tdk_hw_levels(void) { return s_levels; }
uint16_t tdk_hw_analog(int pin) { return tdk_input_analog(&s_in, pin); }
uint16_t tdk_hw_raw_adc(int ch)   // by ADC1 channel (= slot in the live frame)
{
    for (int i = 0; i < TDK_NPINS; i++) if (tdk_pin_info[i].adc_ch == ch) return s_raw[i];
    return 0;
}
