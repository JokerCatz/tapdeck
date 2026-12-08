// SPDX-License-Identifier: MIT
// NVS persistence of the config blob (namespace "tapdeck", key "cfg").
#pragma once
#include "config.h"

enum { TDK_STORE_OK = 0, TDK_STORE_DEFAULT = 1 /* nothing stored */, TDK_STORE_CORRUPT = -1 /* stored blob rejected */ };

// Fills *out with the stored config, or the defaults when nothing valid is stored (the bad blob is left in place until saved over).
int tdk_store_load(tdk_config_t *out);
// Validates, then stores. Returns 0 or a negative error (-1 invalid config, -2 NVS error). The caller finalizes (crc) first.
int tdk_store_save(const tdk_config_t *c);
int tdk_store_reset(void);   // erases the stored config (factory reset)

// Which host slot (0..TDK_NHOSTS-1) the board advertises as; kept apart from the config blob so a config swap never changes it. Reset by a factory reset.
int tdk_store_host(void);
int tdk_store_set_host(int slot);
