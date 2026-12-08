// SPDX-License-Identifier: MIT
// The always-on config GATT service (docs/protocol.md): glue between BLE, the protocol handler, storage and the input hardware.
#pragma once
#include <stdbool.h>
#include "host/ble_hs.h"
#include "config.h"

extern const ble_uuid128_t tdk_cfg_svc_uuid;
extern const struct ble_gatt_chr_def tdk_cfg_chrs[];

void tdk_cfg_init(const tdk_config_t *cur);                  // before the BLE host starts
void tdk_cfg_on_subscribe(uint16_t conn, uint16_t attr, bool notify);   // from the GAP event handler
void tdk_cfg_on_disconnect(uint16_t conn);
bool tdk_cfg_session_active(void);                           // a config page is connected with notifications on: HID is paused
bool tdk_cfg_monitor_active(void);
bool tdk_cfg_take_pending(tdk_config_t *out);                // a committed config the main loop must apply (true once)
void tdk_cfg_send_live(uint32_t levels, uint32_t pressed, uint8_t layers, const uint16_t adc[TDK_NADC], uint64_t mx);
