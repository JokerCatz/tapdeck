// SPDX-License-Identifier: MIT
#include "led_pattern.h"
#include <string.h>

#define LONG_ON 400
#define LONG_OFF 250
#define SHORT_ON 100
#define SHORT_OFF 180
#define FLASH_ON 80

void tdk_lp_layer(tdk_lp_t *p, int64_t now, int layer)
{
    memset(p, 0, sizeof *p);
    int shorts = (layer < 0 ? 0 : layer > 3 ? 3 : layer) + 1;
    p->n = (uint8_t)(1 + shorts);
    p->on[0] = LONG_ON; p->off[0] = LONG_OFF;
    for (int k = 1; k < p->n; k++) { p->on[k] = SHORT_ON; p->off[k] = SHORT_OFF; }
    p->t0 = now;
}

int tdk_lp_state(tdk_lp_t *p, int64_t now)
{
    if (!p->n) return -1;
    int64_t t = now - p->t0;
    for (int k = 0; k < p->n; k++) {
        if (t < p->on[k]) return 1;
        t -= p->on[k];
        if (t < p->off[k]) return 0;
        t -= p->off[k];
    }
    p->n = 0;
    return -1;
}

void tdk_lp_flash(tdk_lp_t *p, int64_t now)
{
    if (tdk_lp_state(p, now) >= 0 && p->n > 1) return;   // a layer pattern (several steps) keeps going
    memset(p, 0, sizeof *p);
    p->n = 1; p->on[0] = FLASH_ON; p->off[0] = 60; p->t0 = now;
}
