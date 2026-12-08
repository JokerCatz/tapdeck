// SPDX-License-Identifier: MIT
// The persistent configuration: one fixed-size little-endian blob (version + CRC32), stored in NVS and exchanged with the web page.
// The web page encodes/decodes the same layout (docs/config-format.md). Platform independent; unit-tested on the PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "input_core.h"

#define TDK_NLAYERS 4
#define TDK_NPLANES 5        // planes 0..3 are the layers, plane 4 holds the Fn hotkeys (used while the Fn key is held)
#define TDK_PLANE_FN 4
#define TDK_NSRC (3 * TDK_NPINS)              // sources: [0,13) pin button | [13,26) encoder CW (A pin) | [26,39) encoder CCW (A pin)
#define TDK_SRC_BTN(pin) (pin)
#define TDK_SRC_CW(pin) (TDK_NPINS + (pin))
#define TDK_SRC_CCW(pin) (2 * TDK_NPINS + (pin))
#define TDK_CFG_MAGIC 0x4B54                  // "TK"
#define TDK_CFG_VERSION 2
#define TDK_DEVNAME_LEN 16

typedef enum {
    TDK_ACT_NONE = 0,       // does nothing (every layer stands alone: an empty key is empty)
    TDK_ACT_RESERVED,       // 1: was "transparent"; not valid any more
    TDK_ACT_KEY,            // param = (modifier mask << 8) | HID keyboard usage (usage 0 = modifiers only)
    TDK_ACT_MOUSE_BTN,      // param = button mask (bit0 left, bit1 right, bit2 middle, bit3 back, bit4 forward)
    TDK_ACT_WHEEL,          // param = signed step, vertical, 1..127 (tap or held)
    TDK_ACT_HWHEEL,         // param = signed step, horizontal
    TDK_ACT_CONSUMER,       // param = HID consumer usage, 1..0x3FF
    TDK_ACT_GP_BTN,         // param = gamepad button 1..32
    TDK_ACT_GP_HAT,         // param = direction mask (1 up, 2 right, 4 down, 8 left); opposite directions cancel
    TDK_ACT_GP_AXIS,        // param = (axis << 8) | signed 8-bit deflection; axes 0 LX 1 LY 2 RX 3 RY 4 LT 5 RT
    TDK_ACT_FN,             // the Fn key: while held, other keys use the Fn plane (plane 4). Does nothing alone. Only valid on layers 0..3
    TDK_ACT_LAYER_GO,       // go to layer param (0..3)
    TDK_ACT_LAYER_STEP,     // param 0 = previous layer, 1 = next layer (wraps around)
    TDK_ACT_COUNT
} tdk_act_type_t;

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint16_t param;
} tdk_action_t;

enum { TDK_TARGET_NONE = 0, TDK_TARGET_GP_AXIS, TDK_TARGET_COUNT };
#define TDK_NAXES 6

typedef struct __attribute__((packed)) {
    uint8_t target;       // TDK_TARGET_*
    uint8_t axis;         // gamepad axis 0..5 (4 and 5 are the triggers)
    uint16_t in_min, in_max, in_center;  // raw 12-bit calibration
    uint16_t deadzone;    // counts around the center (or above min for triggers)
} tdk_analog_cfg_t;

#define TDK_LAYOUT_MAXCOLS 16
#define TDK_LAYOUT_MAXROWS 24
#define TDK_UNPLACED 0xFF

// "Hardware definition": where each pin's key sits on a cols x rows grid (blanks allowed), so the web page can draw the device
// like a remote control. Only the page uses it; the firmware just stores it. An encoder is drawn at its A pin; its B pin stays unplaced.
typedef struct __attribute__((packed)) {
    uint8_t cols, rows;                 // 0 x 0 = no layout defined (the page falls back to a plain list)
    struct __attribute__((packed)) { uint8_t col, row; } pos[TDK_NPINS];   // col/row, or TDK_UNPLACED
} tdk_layout_t;

typedef struct __attribute__((packed)) {
    uint16_t magic;
    uint8_t version;
    uint8_t reserved0;
    uint16_t size;        // sizeof(tdk_config_t)
    uint32_t crc;         // CRC32 of every byte after this header (offset 10 .. size)
    uint8_t gamepad_mode; // 0 generic HID gamepad, 1 XInput (takes effect after a reboot)
    uint8_t reserved1[3];
    char device_name[TDK_DEVNAME_LEN + 1];
    uint8_t reserved2[3];
    tdk_pin_cfg_t pins[TDK_NPINS];
    tdk_action_t keymap[TDK_NPLANES][TDK_NSRC];
    tdk_analog_cfg_t analog[TDK_NPINS];
    tdk_layout_t layout;
} tdk_config_t;

#define TDK_CFG_SIZE 972
_Static_assert(sizeof(tdk_config_t) == TDK_CFG_SIZE, "config layout changed: bump TDK_CFG_VERSION and docs/config-format.md");

void tdk_config_default(tdk_config_t *c);
void tdk_config_finalize(tdk_config_t *c);   // sets magic/version/size/crc
// Validates a received/stored blob; on success copies it to *out. 0 ok, -1 with a reason in err.
int tdk_config_check(const void *buf, size_t len, tdk_config_t *out, char *err, size_t errlen);
uint32_t tdk_crc32(const void *buf, size_t len);
// Raw 12-bit analog reading (already inverted if the pin says so) -> axis value: bipolar -32768..32767, triggers 0..32767.
int16_t tdk_analog_map(const tdk_analog_cfg_t *a, uint16_t raw);
