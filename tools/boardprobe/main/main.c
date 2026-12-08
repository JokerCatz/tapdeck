// Board probe: prints what a board really does, so the board catalog does not rest on guesses. Not part of the tapdeck firmware.
//  1. every GPIO as input with pull-up and with pull-down (a pin that cannot follow both is wired to something on the board)
//  2. which GPIO shows the level change when you press a button (watch BOOT)
//  3. WS2812 test: sends red, green, blue, off on candidate GPIOs one after another; tell which one lights up
#include <stdio.h>
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_chip_info.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/soc_caps.h"

static void delay(int ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

static int ws_send(int gpio, uint8_t r, uint8_t g, uint8_t b)
{
    rmt_channel_handle_t ch; rmt_encoder_handle_t enc;
    rmt_tx_channel_config_t tc = { .gpio_num = gpio, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 2 };
    if (rmt_new_tx_channel(&tc, &ch) != ESP_OK) return -1;
    rmt_bytes_encoder_config_t be = {
        .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },    // 0.3 us high, 0.9 us low
        .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },
        .flags.msb_first = 1,
    };
    rmt_new_bytes_encoder(&be, &enc);
    rmt_enable(ch);
    uint8_t px[3] = { g, r, b };
    rmt_transmit_config_t xc = { .loop_count = 0 };
    rmt_transmit(ch, enc, px, sizeof px, &xc);
    rmt_tx_wait_all_done(ch, 100);
    rmt_disable(ch); rmt_del_channel(ch); rmt_del_encoder(enc);
    gpio_reset_pin(gpio);
    return 0;
}

static int skip(int g)
{
#if CONFIG_IDF_TARGET_ESP32S3
    return g == 19 || g == 20 || (g >= 22 && g <= 37);   // USB, nonexistent, flash/PSRAM
#elif CONFIG_IDF_TARGET_ESP32C3
    return g == 18 || g == 19 || (g >= 11 && g <= 17);
#else
    return (g >= 6 && g <= 11) || g == 1 || g == 3;   // flash, console UART
#endif
}

void app_main(void)
{
    esp_chip_info_t ci; esp_chip_info(&ci);
#ifdef LEDTEST_GPIO
    {   // plain LED test: this GPIO 1 s high, 4 s low, forever (a plain LED lights while it is high if it is active high)
        gpio_reset_pin(LEDTEST_GPIO); gpio_set_direction(LEDTEST_GPIO, GPIO_MODE_OUTPUT);
        for (;;) { gpio_set_level(LEDTEST_GPIO, 1); printf("PROBE LED gpio %d HIGH (1 s)\n", LEDTEST_GPIO); delay(1000); gpio_set_level(LEDTEST_GPIO, 0); printf("PROBE LED gpio %d LOW (4 s)\n", LEDTEST_GPIO); delay(4000); }
    }
#endif
    printf("\nPROBE chip model %d revision %d cores %d\n", ci.model, ci.revision, ci.cores);
    delay(1500);
    printf("PROBE pins: gpio  pullup  pulldown   (1/0 read back; 'floating' = follows the pull, 'stuck' = something drives it)\n");
    for (int g = 0; g < GPIO_NUM_MAX; g++) {
        if (skip(g) || !GPIO_IS_VALID_GPIO(g)) continue;
        gpio_reset_pin(g); gpio_set_direction(g, GPIO_MODE_INPUT);
        gpio_set_pull_mode(g, GPIO_PULLUP_ONLY); delay(5); int up = gpio_get_level(g);
        gpio_set_pull_mode(g, GPIO_PULLDOWN_ONLY); delay(5); int dn = gpio_get_level(g);
        gpio_set_pull_mode(g, GPIO_FLOATING);
        printf("PROBE pin %2d  up=%d down=%d  %s\n", g, up, dn, up == dn ? "STUCK" : "floating");
    }
    // WS2812 candidates
    static const int cand[] = {
#if CONFIG_IDF_TARGET_ESP32S3
        48, 38, 21, 47, 46,
#elif CONFIG_IDF_TARGET_ESP32C3
        8,
#else
        -1,   // no WS2812 stage on this chip; plain LEDs are found with the pin scan (STUCK pins) and tools in the notes
#endif
    };
    printf("PROBE ws2812 test starts in 3 s: for each candidate GPIO: red 1 s, green 1 s, blue 1 s, off. Watch the board and note which GPIO lights up.\n");
    delay(3000);
    for (unsigned i = 0; i < sizeof cand / sizeof cand[0]; i++) {
        if (cand[i] < 0) continue;
        printf("PROBE ws2812 on gpio %d: red\n", cand[i]);   ws_send(cand[i], 40, 0, 0); delay(1000);
        printf("PROBE ws2812 on gpio %d: green\n", cand[i]); ws_send(cand[i], 0, 40, 0); delay(1000);
        printf("PROBE ws2812 on gpio %d: blue\n", cand[i]);  ws_send(cand[i], 0, 0, 40); delay(1000);
        ws_send(cand[i], 0, 0, 0); delay(500);
    }
    printf("PROBE button watch: press and release any button now (BOOT). Reports every level change of every scanned pin for 60 s.\n");
    int last[GPIO_NUM_MAX]; int watch[GPIO_NUM_MAX], n = 0;
    for (int g = 0; g < GPIO_NUM_MAX; g++) {
        if (skip(g) || !GPIO_IS_VALID_GPIO(g)) continue;
        gpio_reset_pin(g); gpio_set_direction(g, GPIO_MODE_INPUT); gpio_set_pull_mode(g, GPIO_PULLUP_ONLY);
        watch[n++] = g;
    }
    delay(50);
    for (int i = 0; i < n; i++) last[watch[i]] = gpio_get_level(watch[i]);
    int64_t end = esp_timer_get_time() + 60000000;
    while (esp_timer_get_time() < end) {
        for (int i = 0; i < n; i++) { int v = gpio_get_level(watch[i]); if (v != last[watch[i]]) { printf("PROBE change gpio %d -> %d\n", watch[i], v); last[watch[i]] = v; } }
        delay(5);
    }
    printf("PROBE done\n");
    for (;;) delay(1000);
}
