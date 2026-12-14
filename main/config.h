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
#define TDK_NSRC (3 * TDK_NPINS + TDK_NMKEY)  // sources: [0,N) pin button | [N,2N) encoder CW (A pin) | [2N,3N) encoder CCW (A pin) | [3N,3N+64) matrix keys
#define TDK_SRC_BTN(b) ((b) < TDK_NPINS ? (b) : 2 * TDK_NPINS + (b))   // b = button index: a pin, or TDK_NPINS + row * 8 + column
#define TDK_SRC_CW(pin) (TDK_NPINS + (pin))
#define TDK_SRC_CCW(pin) (2 * TDK_NPINS + (pin))
#define TDK_CFG_MAGIC 0x4B54                  // "TK"
#define TDK_CFG_VERSION 8
#define TDK_DEVNAME_LEN 16
#define TDK_NHOSTS 3         // bonded computers/phones: each has its own BLE address; Fn hotkeys switch between them
#define TDK_HOLD_DEFAULT 25  // long-press threshold in units of 10 ms (250 ms); valid 5..255
#define TDK_NIR 16           // stored infrared signals (slots 0..15), kept apart from the config in NVS (ir_store.c)
#define TDK_IR_MAXRAW 1200   // mark / space entries per signal
#define TDK_IR_NAMELEN 16    // bytes including the NUL
#define TDK_LEDF_LAYER 0x10    // led_flags: after a layer change flash 1 long + (layer + 1) short
#define TDK_LEDF_TRIGGER 0x20  // led_flags: one short flash when a key sends something (a keystroke, an infrared signal...)
#define TDK_LEDF_NOIDLE 0x40   // led_flags: no periodic layer burst every 10 s
#define TDK_NTEXT 2          // text slots for the "type text" action
#define TDK_TEXT_LEN 128     // bytes per slot including the NUL: up to 127 printable ASCII characters
#define TDK_DEFAULT_TEXT "https://jokercatz.github.io/tapdeck/"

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
    TDK_ACT_TYPE_TEXT,      // types text slot param (0..TDK_NTEXT-1) as US-layout keystrokes. Only valid in the Fn plane (4)
    TDK_ACT_HOST,           // switch to host slot param 0..2: the board restarts and advertises as that slot (own address, own pairing). Only valid in the Fn plane
    TDK_ACT_IR,             // 15: send a stored infrared signal: slot = param & 0xFF (0..TDK_NIR-1); param >> 8 = repeat interval while held in 10 ms units (0 = once, else 5..100)
    TDK_ACT_COUNT
} tdk_act_type_t;

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint16_t param;
} tdk_action_t;

enum { TDK_TARGET_NONE = 0, TDK_TARGET_GP_AXIS, TDK_TARGET_MOUSE_X, TDK_TARGET_MOUSE_Y, TDK_TARGET_WHEEL, TDK_TARGET_HWHEEL, TDK_TARGET_KEYS, TDK_TARGET_COUNT };
#define TDK_NAXES 6

typedef struct __attribute__((packed)) {
    uint8_t target;       // TDK_TARGET_*
    uint8_t axis;         // gamepad axis 0..5 (4 and 5 are the triggers)
    uint16_t in_min, in_max, in_center;  // raw 12-bit calibration
    uint16_t deadzone;    // counts around the center (or above min for triggers)
} tdk_analog_cfg_t;

// Extra analog settings per pin (the calibration above applies to every target).
// Mouse / wheel targets: `rate` = counts (or wheel notches) per second at full deflection, 1..2000; `curve` 0 linear, 1 soft (finer near the center).
// Keys target: `neg` / `pos` are pressed while the stick is pushed past 60% in that direction (released under 40%).
typedef struct __attribute__((packed)) {
    uint16_t rate;
    uint8_t curve;
    tdk_action_t neg, pos;
} tdk_analog2_t;

#define TDK_LAYOUT_MAXCOLS 16
#define TDK_LAYOUT_MAXROWS 24
#define TDK_UNPLACED 0xFF

// "Hardware definition": where each pin's key sits on a cols x rows grid (blanks allowed), so the web page can draw the device
// like a remote control. Only the page uses it; the firmware just stores it. An encoder is drawn at its A pin; its B pin stays unplaced.
typedef struct __attribute__((packed)) {
    uint8_t cols, rows;                 // 0 x 0 = no layout defined (the page falls back to a plain list)
    struct __attribute__((packed)) { uint8_t col, row; } pos[TDK_NBTN];   // col/row per button index (pins, then matrix keys), or TDK_UNPLACED
} tdk_layout_t;

typedef struct __attribute__((packed)) {
    uint16_t magic;
    uint8_t version;
    uint8_t chip;         // TDK_CHIP of the firmware that wrote it: a config is only valid on the chip it was made for (the page converts on restore)
    uint16_t size;        // sizeof(tdk_config_t)
    uint32_t crc;         // CRC32 of every byte after this header (offset 10 .. size)
    uint8_t gamepad_mode; // 0 generic HID gamepad, 1 XInput (takes effect after a reboot)
    uint8_t boot_gpio;    // GPIO of the BOOT button (0xFF = none). Never a key: only "hold 3..10 s = type the page address, 10 s = factory reset"
    uint8_t led_type;     // TDK_LED_NONE / GPIO / WS2812
    uint8_t led_gpio;     // 0xFF = none
    char device_name[TDK_DEVNAME_LEN + 1];
    uint8_t led_flags;    // bit0 plain LED lights when the pin is LOW; bits 1..3 WS2812 colour order (0 GRB, 1 RGB, 2 BRG, 3 RBG, 4 GBR, 5 BGR); bits 4..6 TDK_LEDF_*
    uint16_t board_id;    // which board of the page's catalog was picked (0 = generic / none); informational for the page
    uint8_t mx_mode;      // TDK_MX_*: rows driven / columns driven / no diodes
    uint8_t mx_debounce;  // matrix debounce in ms, 1..50
    uint8_t ir_tx_gpio;   // GPIO that drives the infrared LED (or its transistor); 0xFF = none (the IR action is then not allowed)
    uint8_t ir_rx_gpio;   // GPIO of an infrared receiver (VS1838B type, low while it sees light), used only to learn signals; 0xFF = none
    tdk_pin_cfg_t pins[TDK_NPINS];
    tdk_action_t keymap[TDK_NPLANES][TDK_NSRC];
    tdk_analog_cfg_t analog[TDK_NPINS];
    tdk_layout_t layout;
    char text[TDK_NTEXT][TDK_TEXT_LEN];   // printable ASCII, NUL terminated; may be empty
    tdk_action_t hold[TDK_NPLANES][TDK_NBTN];    // long-press action of a button or matrix key (none = the key acts on press, as before)
    uint8_t hold_ms10[TDK_NBTN];                 // long-press threshold per button index, 5..255 x 10 ms
    tdk_analog2_t analog2[TDK_NPINS];
    uint8_t input_flags;                         // bit 0 TDK_INF_ONE_KEY: only one key at a time (the first pressed wins); the Fn key is then not allowed
} tdk_config_t;
#define TDK_INF_ONE_KEY 0x01
#define TDK_INF_MASK 0x01

// The size depends on the chip's pin count (the page reads it from INFO). A layout change must bump TDK_CFG_VERSION and docs/config-format.md.
#define TDK_CFG_SIZE ((unsigned)sizeof(tdk_config_t))

void tdk_config_default(tdk_config_t *c);
void tdk_config_finalize(tdk_config_t *c);   // sets magic/version/size/crc
// Validates a received/stored blob; on success copies it to *out. 0 ok, -1 with a reason in err.
int tdk_config_check(const void *buf, size_t len, tdk_config_t *out, char *err, size_t errlen);
uint32_t tdk_crc32(const void *buf, size_t len);
// Raw 12-bit analog reading (already inverted if the pin says so) -> axis value: bipolar -32768..32767, triggers 0..32767.
int16_t tdk_analog_map(const tdk_analog_cfg_t *a, uint16_t raw);
