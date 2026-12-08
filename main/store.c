// SPDX-License-Identifier: MIT
#include "store.h"
#include <string.h>
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "store";
#define NS "tapdeck"
#define KEY "cfg"

int tdk_store_load(tdk_config_t *out)
{
    nvs_handle_t h;
    static uint8_t buf[sizeof(tdk_config_t) + 8];
    size_t len = sizeof buf;
    char err[96];
    int rc = TDK_STORE_DEFAULT;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        esp_err_t e = nvs_get_blob(h, KEY, buf, &len);
        nvs_close(h);
        if (e == ESP_OK) {
            if (tdk_config_check(buf, len, out, err, sizeof err) == 0) return TDK_STORE_OK;
            ESP_LOGW(TAG, "stored config rejected (%s), using defaults", err);
            rc = TDK_STORE_CORRUPT;
        } else if (e != ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGW(TAG, "stored config unreadable (%s), using defaults", esp_err_to_name(e));
            rc = TDK_STORE_CORRUPT;
        }
    }
    tdk_config_default(out);
    return rc;
}

int tdk_store_save(const tdk_config_t *c)
{
    char err[96];
    if (tdk_config_check(c, sizeof *c, NULL, err, sizeof err) != 0) { ESP_LOGW(TAG, "refusing to store: %s", err); return -1; }
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return -2;
    esp_err_t e = nvs_set_blob(h, KEY, c, sizeof *c);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -2;
}

int tdk_store_reset(void)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return -2;
    nvs_erase_key(h, "host");
    esp_err_t e = nvs_erase_key(h, KEY);
    if (e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -2;
}

int tdk_store_host(void)
{
    nvs_handle_t h; uint8_t v = 0;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return 0;
    if (nvs_get_u8(h, "host", &v) != ESP_OK || v >= TDK_NHOSTS) v = 0;
    nvs_close(h);
    return v;
}

int tdk_store_set_host(int slot)
{
    nvs_handle_t h;
    if (slot < 0 || slot >= TDK_NHOSTS || nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return -2;
    esp_err_t e = nvs_set_u8(h, "host", (uint8_t)slot);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -2;
}
