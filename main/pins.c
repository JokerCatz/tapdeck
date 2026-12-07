// SPDX-License-Identifier: MIT
#include "pins.h"

// GPIO18/19 are the USB D-/D+ pins, so they are not offered. GPIO20/21 are free because the console is USB-Serial-JTAG.
// ADC1 is GPIO0..4 (channels 0..4); ADC2 (GPIO5) is not used.
const tdk_pin_info_t tdk_pin_info[TDK_NPINS] = {
    { 0, 0, 0 }, { 1, 1, 0 }, { 2, 2, TDK_PINF_STRAP }, { 3, 3, 0 }, { 4, 4, 0 },
    { 5, -1, 0 }, { 6, -1, 0 }, { 7, -1, 0 },
    { 8, -1, TDK_PINF_STRAP | TDK_PINF_LED }, { 9, -1, TDK_PINF_STRAP | TDK_PINF_BOOT },
    { 10, -1, 0 }, { 20, -1, 0 }, { 21, -1, 0 },
};
