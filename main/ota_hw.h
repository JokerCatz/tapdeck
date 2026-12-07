// SPDX-License-Identifier: MIT
// Firmware update glue for the config protocol (esp_ota on the two app slots) and the rollback confirmation.
#pragma once
#include <stddef.h>
#include <stdint.h>

uint32_t tdk_ota_max(void);                                    // size of the slot that would be written
int tdk_ota_begin(void *ctx, uint32_t size);
int tdk_ota_write(void *ctx, const uint8_t *data, size_t n);
int tdk_ota_end(void *ctx);                                    // validates the image and makes it the next boot image
void tdk_ota_abort(void *ctx);
// After a new image has run long enough to prove itself (BLE up), cancels the automatic rollback to the previous image.
void tdk_ota_confirm_later(uint32_t delay_ms);
