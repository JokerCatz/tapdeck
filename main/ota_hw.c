// SPDX-License-Identifier: MIT
#include "ota_hw.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ota";
static esp_ota_handle_t s_h;
static const esp_partition_t *s_part;
static int s_open;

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
    s_open = 1;
    ESP_LOGI(TAG, "receiving %u bytes into %s", (unsigned)size, s_part->label);
    return 0;
}

int tdk_ota_write(void *ctx, const uint8_t *data, size_t n)
{
    (void)ctx;
    if (!s_open) return -1;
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
