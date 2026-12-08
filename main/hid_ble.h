// SPDX-License-Identifier: MIT
// BLE side of the HID device (NimBLE): HID-over-GATT service, device information, advertising, pairing/bonding, report notifications.
#pragma once
#include <stdint.h>
#include <stdbool.h>

void tdk_ble_set_slot(int slot);                             // host slot 0..2, before tdk_ble_start
int tdk_ble_start(const char *device_name, int xinput);      // starts the host and advertising; 0 on success. xinput = 1: Xbox-style gamepad only (own address and identity)
void tdk_ble_send(uint8_t report_id, const uint8_t *data, uint8_t len);   // queue one report snapshot (non-blocking, drops when full)
int tdk_ble_subscribers(void);                               // number of (connection, report) notification subscriptions
bool tdk_ble_take_resync(void);                              // true once after a host (re)subscribed: resend the current state
void tdk_ble_clear_bonds(void);
void tdk_ble_log_reports(bool on);                           // print every sent report as "HIDRPT <id> <hex>" (bench / tests)
