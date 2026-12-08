// SPDX-License-Identifier: MIT
// "Type text" action: turns an ASCII string into keyboard press/release steps (US layout), one step at a time. Platform independent.
#pragma once
#include <stdint.h>
#include "config.h"

typedef struct {
    char buf[TDK_TEXT_LEN];
    uint16_t pos;
    uint8_t down;        // 1 = the last step was a press, the next one releases it
    uint8_t active;
    tdk_action_t cur;
} tdk_typer_t;

// US keyboard: ASCII char -> HID key param ((modifier mask << 8) | usage). 0 = ok, -1 = not typable.
int tdk_ascii_key(char c, uint16_t *param);
void tdk_typer_start(tdk_typer_t *t, const char *text);   // copies the text; restarts if already typing
void tdk_typer_stop(tdk_typer_t *t);
int tdk_typer_active(const tdk_typer_t *t);
// Next step: returns 1 and fills *a / *press (1 = press, 0 = release), or 0 when the text is finished.
int tdk_typer_step(tdk_typer_t *t, tdk_action_t *a, int *press);
