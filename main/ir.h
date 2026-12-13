// SPDX-License-Identifier: MIT
// Infrared: stored raw signals (mark / space times in microseconds, alternating, starting with a mark) that a key can send with a hardware
// 38 kHz-style carrier (RMT), and learning a signal from a receiver (VS1838B type) on the page's request. Sending runs in its own task: a long
// air-conditioner frame takes hundreds of milliseconds and must not hold up the keys or Bluetooth.
#pragma once
#include <stdint.h>
#include "config.h"

#define TDK_IR_DRAFT 0xFF   // "slot" number of the last learned signal that was not saved yet

typedef struct { uint16_t n; uint8_t carrier_khz; char name[TDK_IR_NAMELEN]; } tdk_ir_meta_t;

void tdk_ir_init(void);                                  // creates the IR task (once)
void tdk_ir_config(uint8_t tx_gpio, uint8_t rx_gpio);    // from the config (0xFF = none); opens the transmit channel
void tdk_ir_press(uint8_t slot, uint8_t repeat_10ms);    // key down: sends the signal; with repeat_10ms > 0 again every that many 10 ms until tdk_ir_release()
void tdk_ir_release(void);
int tdk_ir_meta(uint8_t slot, tdk_ir_meta_t *m);         // 0 ok (m->n == 0: empty slot), negative error; slot TDK_IR_DRAFT = the learned draft
int tdk_ir_read(uint8_t slot, uint16_t first, uint8_t count, uint16_t *out);   // entries first .. first+count-1; 0 ok
int tdk_ir_write(uint8_t slot, const char *name, uint8_t carrier_khz, uint16_t n, const uint16_t *raw);   // 0 ok, -1 invalid, -2 storage
int tdk_ir_delete(uint8_t slot);
int tdk_ir_send_now(uint8_t slot);                       // the page's test button: 0 queued, negative = nothing to send
int tdk_ir_learn(int on);                                // 1 = wait up to 20 s for a signal, 0 = stop; negative = no receiver pin / busy
int tdk_ir_learn_state(uint16_t *n, uint8_t *carrier_khz);   // 0 idle, 1 waiting, 2 got a signal (the draft), 3 gave up / failed
int tdk_ir_save_draft(uint8_t slot, const char *name);   // 0 ok
void tdk_ir_erase_all(void);                             // factory reset
