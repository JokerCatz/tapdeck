// SPDX-License-Identifier: MIT
#include "analog_out.h"

int tdk_aout_rate(const tdk_analog2_t *cfg, tdk_aout_t *st, int16_t v, uint32_t dt_ms)
{
    int32_t n = (int32_t)v * 1000 / 32767;       // -1000..1000 (a little over for -32768)
    if (n > 1000) n = 1000; else if (n < -1000) n = -1000;
    if (cfg->curve == 1) n = n * (n < 0 ? -n : n) / 1000;    // soft: finer control near the center
    if (n == 0) { st->acc = 0; return 0; }
    st->acc += (int64_t)n * cfg->rate * dt_ms;   // units * 1e6
    int64_t u = st->acc / 1000000;
    st->acc -= u * 1000000;
    return (int)u;
}

int tdk_aout_keys(tdk_aout_t *st, int16_t v)
{
    int32_t n = (int32_t)v * 1000 / 32767;
    int32_t a = n < 0 ? -n : n;
    if (st->dir) { if (a < 400 || (n < 0) != (st->dir == 1)) st->dir = 0; }   // let go under 40%, or when the side flips
    if (!st->dir && a >= 600) st->dir = n < 0 ? 1 : 2;
    return st->dir;
}
