// SPDX-License-Identifier: MIT
#include "mapper.h"
#include <string.h>

void tdk_map_init(tdk_map_t *m, const tdk_config_t *cfg, tdk_sink_t sink)
{
    memset(m, 0, sizeof *m);
    m->cfg = cfg;
    m->sink = sink;
}

uint8_t tdk_map_active_layers(const tdk_map_t *m)
{
    uint8_t mask = (uint8_t)(1u | (1u << m->base) | m->tog);
    for (int l = 0; l < TDK_NLAYERS; l++)
        if (m->mo_cnt[l]) mask |= (uint8_t)(1u << l);
    return mask;
}

static tdk_action_t resolve(const tdk_map_t *m, int src)
{
    uint8_t mask = tdk_map_active_layers(m);
    for (int l = TDK_NLAYERS - 1; l >= 0; l--) {
        if (!(mask & (1u << l))) continue;
        tdk_action_t a = m->cfg->keymap[l][src];
        if (a.type == TDK_ACT_TRANSPARENT) continue;
        return a;
    }
    return (tdk_action_t){ .type = TDK_ACT_NONE };
}

static void press(tdk_map_t *m, int src, int tap)
{
    if (m->held[src].type != TDK_ACT_NONE) {   // a stuck or duplicate press: let go of the old one first
        tdk_action_t old = m->held[src];
        m->held[src].type = TDK_ACT_NONE;
        if (old.type == TDK_ACT_LAYER_MO) { if (m->mo_cnt[old.param & 3]) m->mo_cnt[old.param & 3]--; }
        else if (old.type != TDK_ACT_LAYER_TG && old.type != TDK_ACT_LAYER_TO && m->sink.release) m->sink.release(m->sink.ctx, old);
    }
    tdk_action_t a = resolve(m, src);
    switch (a.type) {
    case TDK_ACT_NONE: case TDK_ACT_TRANSPARENT: return;
    case TDK_ACT_LAYER_MO: if (!tap) { m->mo_cnt[a.param & 3]++; m->held[src] = a; } return;   // a momentary layer on a tap makes no sense
    case TDK_ACT_LAYER_TG: m->tog ^= (uint8_t)(1u << (a.param & 3)); return;
    case TDK_ACT_LAYER_TO: m->base = (uint8_t)(a.param & 3); m->tog = 0; return;
    default: break;
    }
    if (m->sink.press) m->sink.press(m->sink.ctx, a);
    m->held[src] = a;
}

static void release(tdk_map_t *m, int src)
{
    tdk_action_t a = m->held[src];
    m->held[src].type = TDK_ACT_NONE;
    if (a.type == TDK_ACT_NONE) return;
    if (a.type == TDK_ACT_LAYER_MO) { if (m->mo_cnt[a.param & 3]) m->mo_cnt[a.param & 3]--; return; }
    if (m->sink.release) m->sink.release(m->sink.ctx, a);
}

void tdk_map_event(tdk_map_t *m, tdk_ev_t ev)
{
    if (ev.pin >= TDK_NPINS) return;
    switch (ev.type) {
    case TDK_EV_BTN_DOWN: press(m, TDK_SRC_BTN(ev.pin), 0); break;
    case TDK_EV_BTN_UP: release(m, TDK_SRC_BTN(ev.pin)); break;
    case TDK_EV_ENC_CW: press(m, TDK_SRC_CW(ev.pin), 1); release(m, TDK_SRC_CW(ev.pin)); break;
    case TDK_EV_ENC_CCW: press(m, TDK_SRC_CCW(ev.pin), 1); release(m, TDK_SRC_CCW(ev.pin)); break;
    default: break;
    }
}

void tdk_map_release_all(tdk_map_t *m)
{
    for (int s = 0; s < TDK_NSRC; s++) release(m, s);
}
