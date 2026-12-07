// SPDX-License-Identifier: MIT
// ESP32-C3 glue for input_core: configures the GPIOs/ADC from a pin config and runs the 1 ms scan task.
#pragma once
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "input_core.h"

// Applies cfg (must outlive the task), then starts the scan task. Events go to the returned queue (tdk_ev_t items).
QueueHandle_t tdk_hw_start(const tdk_pin_cfg_t *cfg);
// Switches to a new pin config at run time (the pointer must stay valid). Resets the input state; the caller flushes the event queue.
void tdk_hw_reconfigure(const tdk_pin_cfg_t *cfg);
// Hardware discovery: while on, every pin is an input (unused ones with the given TDK_PULL_*) and the raw ADC of GPIO0-4 is sampled.
void tdk_hw_monitor(bool on, uint8_t pull);
uint32_t tdk_hw_pressed(void);   // debounced button bitmask, bit per pin index
uint32_t tdk_hw_levels(void);    // raw levels (all pins while monitoring, else only the pins in use)
uint16_t tdk_hw_analog(int pin); // smoothed value of an analog pin
uint16_t tdk_hw_raw_adc(int pin);// last raw ADC sample of a pin index (valid for pins 0..4 while monitoring or when analog)
