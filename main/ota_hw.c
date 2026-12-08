// SPDX-License-Identifier: MIT
#include "ota_hw.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pins.h"

static const char *TAG = "ota";
static esp_ota_handle_t s_h;
static const esp_partition_t *s_part;
static int s_open;
static uint8_t s_hdr[14];
static int s_checked;
static uint32_t s_got;   // bytes of the image seen so far (only the first 14 are kept: the image header)

uint32_t tdk_ota_max(void)
{
    const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
    return p ? p->size : 0;
}

void tdk_ota_abort(void *ctx)
{
    (void)ctx;
    if (s_open) { esp_ota_abort(s_h); s_open = 0; ESP_LOGW(TAG, "update aborted"); }
}

int tdk_ota_begin(void *ctx, uint32_t size)
{
    tdk_ota_abort(ctx);
    s_part = esp_ota_get_next_update_partition(NULL);
    if (!s_part || size > s_part->size) return -1;
    // sequential writes: the flash is erased as the data arrives, so this call returns at once (erasing it all first would take seconds)
    esp_err_t e = esp_ota_begin(s_part, OTA_WITH_SEQUENTIAL_WRITES, &s_h);
    if (e != ESP_OK) { ESP_LOGE(TAG, "begin: %s", esp_err_to_name(e)); return -1; }
    s_open = 1; s_got = 0; s_checked = 0;
    ESP_LOGI(TAG, "receiving %u bytes into %s", (unsigned)size, s_part->label);
    return 0;
}

int tdk_ota_write(void *ctx, const uint8_t *data, size_t n)
{
    (void)ctx;
    if (!s_open) return -1;
    // The image header says which chip the image is for (offset 12, u16). A wrong-chip image is refused with the first block,
    // not after minutes of transfer.
    for (size_t i = 0; i < n && s_got < sizeof s_hdr; i++) s_hdr[s_got++] = data[i];
    if (s_got >= sizeof s_hdr && !s_checked) {
        unsigned chip = (unsigned)s_hdr[12] | ((unsigned)s_hdr[13] << 8);
        if (s_hdr[0] != 0xE9 || chip != (unsigned)TDK_CHIP) {
            ESP_LOGE(TAG, "image is not for this chip (magic %02x, chip id %u, this chip %u)", s_hdr[0], chip, (unsigned)TDK_CHIP);
            return -1;
        }
        s_checked = 1;
    }
    esp_err_t e = esp_ota_write(s_h, data, n);
    if (e != ESP_OK) { ESP_LOGE(TAG, "write: %s", esp_err_to_name(e)); return -1; }
    return 0;
}

int tdk_ota_end(void *ctx)
{
    (void)ctx;
    if (!s_open) return -1;
    s_open = 0;
    esp_err_t e = esp_ota_end(s_h);   // checks the image header and the SHA-256 the build appended
    if (e != ESP_OK) { ESP_LOGE(TAG, "image rejected: %s", esp_err_to_name(e)); return -1; }
    e = esp_ota_set_boot_partition(s_part);
    if (e != ESP_OK) { ESP_LOGE(TAG, "set boot: %s", esp_err_to_name(e)); return -1; }
    ESP_LOGI(TAG, "update accepted, boots %s next", s_part->label);
    return 0;
}

static void confirm_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS((uint32_t)(uintptr_t)arg));
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "new firmware confirmed");
    }
    vTaskDelete(NULL);
}
void tdk_ota_confirm_later(uint32_t delay_ms) { xTaskCreate(confirm_task, "otaok", 3072, (void *)(uintptr_t)delay_ms, 3, NULL); }
