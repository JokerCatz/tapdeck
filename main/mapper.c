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
    return (uint8_t)((1u << m->layer) | (m->fn_cnt ? 0x10u : 0u));
}

// Layers stand alone: the action is whatever the current layer (or, while Fn is held, the Fn plane) holds for this source.
static tdk_action_t resolve(const tdk_map_t *m, int src)
{
    if (m->fn_cnt) {
        tdk_action_t a = m->cfg->keymap[TDK_PLANE_FN][src];
        if (a.type == TDK_ACT_FN) a.type = TDK_ACT_NONE;   // validated away already; a second Fn does not nest
        return a;
    }
    return m->cfg->keymap[m->layer][src];
}

static void release_old(tdk_map_t *m, tdk_action_t old)
{
    if (old.type == TDK_ACT_FN) { if (m->fn_cnt) m->fn_cnt--; }
    else if (old.type != TDK_ACT_LAYER_GO && old.type != TDK_ACT_LAYER_STEP && m->sink.release) m->sink.release(m->sink.ctx, old);
}

static void press(tdk_map_t *m, int src, int tap)
{
    if (m->held[src].type != TDK_ACT_NONE) {   // a stuck or duplicate press: let go of the old one first
        tdk_action_t old = m->held[src];
        m->held[src].type = TDK_ACT_NONE;
        release_old(m, old);
    }
    tdk_action_t a = resolve(m, src);
    switch (a.type) {
    case TDK_ACT_NONE: return;
    case TDK_ACT_FN: if (!tap) { m->fn_cnt++; m->held[src] = a; } return;   // Fn on an encoder tap makes no sense
    case TDK_ACT_LAYER_GO: m->layer = (uint8_t)(a.param & 3); return;
    case TDK_ACT_LAYER_STEP: m->layer = (uint8_t)((m->layer + (a.param ? 1 : TDK_NLAYERS - 1)) % TDK_NLAYERS); return;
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
    release_old(m, a);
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
