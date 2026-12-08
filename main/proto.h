// SPDX-License-Identifier: MIT
// The config protocol (docs/protocol.md): request parsing, the staged config write, responses. Transport and hardware independent;
// unit-tested on the PC. The BLE glue (cfg_ble.c) feeds it frames and performs the actions it asks for.
#pragma once
#include "config.h"

#define TDK_PROTO_VERSION 1
#define TDK_PROTO_MAXFRAME 244
#define TDK_FW_VERSION "0.1.0"   // YYYY.MM.DD.N: the date, then 1, 2, ... for several builds on one day (tools/release.sh sets it)

enum { TDK_OP_INFO = 1, TDK_OP_READ, TDK_OP_WBEGIN, TDK_OP_WCHUNK, TDK_OP_WCOMMIT, TDK_OP_MONITOR, TDK_OP_FACTORY, TDK_OP_REBOOT, TDK_OP_FORGET, TDK_OP_OTA_BEGIN, TDK_OP_OTA_CHUNK, TDK_OP_OTA_END, TDK_OP_OTA_ABORT, TDK_OP_LED_TEST, TDK_OP_LIVE = 0x40 };
enum { TDK_ST_OK = 0, TDK_ST_BAD = 1, TDK_ST_INVALID = 2, TDK_ST_STORAGE = 3, TDK_ST_STATE = 4 };
enum { TDK_POST_NONE = 0, TDK_POST_FACTORY, TDK_POST_REBOOT };

typedef struct {
    int (*commit)(void *ctx, const tdk_config_t *cfg);   // store and apply; 0 ok, negative = storage error
    void (*monitor)(void *ctx, int on, int pull);
    void (*forget_hosts)(void *ctx);
    void *ctx;
    // Firmware update (docs/protocol.md OTA). ota_max = the biggest image that fits, 0 = updates not supported.
    int (*ota_begin)(void *ctx, uint32_t size);                      // 0 ok
    int (*ota_write)(void *ctx, const uint8_t *data, size_t n);      // sequential; 0 ok
    int (*ota_end)(void *ctx);                                       // validates and selects the new image; 0 ok
    void (*ota_abort)(void *ctx);
    uint32_t ota_max;
    // LED test (docs/protocol.md LED_TEST): 0 ok, negative = refused. NULL = not supported.
    int (*led_test)(void *ctx, uint8_t mode, uint8_t gpio, uint8_t a, uint8_t r, uint8_t g, uint8_t b, uint16_t duration_ms);
} tdk_proto_env_t;

typedef struct {
    tdk_proto_env_t env;
    tdk_config_t cur;          // what the device runs now (served by READ)
    tdk_config_t scratch;      // the config being checked / committed
    uint8_t stage[TDK_CFG_SIZE];
    uint16_t stage_next;       // bytes received so far
    uint8_t staging;
    uint16_t mtu;
    int post;                  // TDK_POST_*: to run after the response was sent
    uint8_t ota_active;
    uint32_t ota_size, ota_next;
} tdk_proto_t;

void tdk_proto_init(tdk_proto_t *p, tdk_proto_env_t env, const tdk_config_t *cur);
// Handles one request frame; writes the response frame to resp and returns its length (0 = nothing to send).
size_t tdk_proto_handle(tdk_proto_t *p, const uint8_t *req, size_t n, uint8_t *resp, size_t cap);
// The config session ended (page closed or link lost): drops a half-done firmware transfer.
void tdk_proto_session_end(tdk_proto_t *p);
// Builds a live frame (docs/protocol.md MONITOR).
size_t tdk_proto_live(uint8_t *out, uint32_t levels, uint32_t pressed, uint8_t layers, const uint16_t adc[TDK_NADC], uint64_t mx);
