// SPDX-License-Identifier: MIT
// The per-chip pin tables and the chip-dependent config rules, built three times (C3, S3, ESP32) by tools/hosttest.sh.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/config.h"

static char err[96];

int main(void)
{
    // table sanity: unique GPIOs, ascending, ADC channels unique and inside TDK_NADC, at most 32 pins (bit masks are 32 bits)
    assert(TDK_NPINS <= 32 && TDK_NADC <= 12);
    int seen_adc[16] = { 0 };
    for (int i = 0; i < TDK_NPINS; i++) {
        assert(tdk_pin_info[i].gpio <= 48);
        if (i) assert(tdk_pin_info[i].gpio > tdk_pin_info[i - 1].gpio);
        int ch = tdk_pin_info[i].adc_ch;
        if (ch >= 0) { assert(ch < TDK_NADC && !seen_adc[ch]); seen_adc[ch] = 1; }
        assert(tdk_pin_index(tdk_pin_info[i].gpio) == i);
    }
    assert(tdk_pin_index(255) == -1);
#if TDK_CHIP == TDK_CHIP_ESP32S3
    assert(TDK_NPINS == 31 && tdk_pin_index(19) < 0 && tdk_pin_index(20) < 0 && tdk_pin_index(26) < 0 && tdk_pin_index(37) < 0 && tdk_pin_index(48) >= 0 && tdk_pin_index(0) >= 0);
#elif TDK_CHIP == TDK_CHIP_ESP32
    assert(TDK_NPINS == 24 && tdk_pin_index(1) < 0 && tdk_pin_index(3) < 0 && tdk_pin_index(6) < 0 && tdk_pin_index(11) < 0 && tdk_pin_index(34) >= 0);
    assert(tdk_pin_info[tdk_pin_index(34)].flags & TDK_PINF_INPUT_ONLY);
    assert(tdk_pin_info[tdk_pin_index(16)].flags & TDK_PINF_RISKY);
#elif TDK_CHIP == TDK_CHIP_ESP32C6
    assert(TDK_NPINS == 22 && tdk_pin_index(12) < 0 && tdk_pin_index(13) < 0 && tdk_pin_index(24) < 0 && tdk_pin_index(9) >= 0 && (tdk_pin_info[tdk_pin_index(9)].flags & TDK_PINF_STRAP));
#elif TDK_CHIP == TDK_CHIP_ESP32C5
    assert(TDK_NPINS == 20 && tdk_pin_index(13) < 0 && tdk_pin_index(14) < 0 && tdk_pin_index(16) < 0 && tdk_pin_index(22) < 0 && tdk_pin_index(28) >= 0);
#else
    assert(TDK_NPINS == 13 && tdk_pin_index(18) < 0 && tdk_pin_index(19) < 0 && tdk_pin_index(9) >= 0 && tdk_pin_info[tdk_pin_index(9)].flags & TDK_PINF_STRAP);
#endif

    tdk_config_t c, b, out;
    tdk_config_default(&c);
    assert(c.chip == TDK_CHIP && sizeof c == TDK_CFG_SIZE && tdk_config_check(&c, sizeof c, &out, err, sizeof err) == 0);

    // a config made for another chip is refused
    b = c; b.chip = (uint8_t)(TDK_CHIP == TDK_CHIP_ESP32S3 ? TDK_CHIP_ESP32C3 : TDK_CHIP_ESP32S3); b.crc = tdk_crc32((const uint8_t *)&b + 10, sizeof b - 10);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "another chip"));

    // a key on the BOOT or the LED pin is refused; with that pin freed in the config it is fine
    int free_ix = -1;
    for (int i = 0; i < TDK_NPINS; i++) if (!(tdk_pin_info[i].flags & TDK_PINF_INPUT_ONLY)) { free_ix = i; break; }
    b = c; b.boot_gpio = tdk_pin_info[free_ix].gpio; b.pins[free_ix] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "BOOT or LED"));
    b.boot_gpio = 0xFF; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b.led_type = TDK_LED_GPIO; b.led_gpio = tdk_pin_info[free_ix].gpio; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);
    b.led_type = TDK_LED_NONE; tdk_config_finalize(&b);
    b.led_type = 9; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);   // bad LED type
    b = c; b.led_type = TDK_LED_WS2812; b.led_gpio = 0xFF; tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);   // LED without a pin
    b = c; b.led_type = TDK_LED_WS2812; b.led_gpio = tdk_pin_info[free_ix].gpio; b.led_flags = (uint8_t)(5 << 1); tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);   // colour order BGR
    b.led_flags = (uint8_t)(6 << 1); tdk_config_finalize(&b); assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);   // order 6 does not exist

#if TDK_CHIP == TDK_CHIP_ESP32
    // classic ESP32: GPIO34..39 have no internal pull resistors, so a pull on a used input-only pin is refused; none is fine
    int io = tdk_pin_index(34);
    b = c; b.pins[io] = (tdk_pin_cfg_t){ .role = TDK_ROLE_BUTTON, .pull = TDK_PULL_UP, .debounce_ms = 5 }; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1 && strstr(err, "no internal pull"));
    b.pins[io].pull = TDK_PULL_NONE; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == 0);
    b.led_type = TDK_LED_GPIO; b.led_gpio = 34; tdk_config_finalize(&b); b.pins[io].role = TDK_ROLE_UNUSED; tdk_config_finalize(&b);
    assert(tdk_config_check(&b, sizeof b, &out, err, sizeof err) == -1);   // an LED cannot sit on an input-only pin
#endif
    printf("chips (0x%x, %d pins, config %u bytes): all tests passed\n", TDK_CHIP, TDK_NPINS, (unsigned)sizeof c);
    return 0;
}
