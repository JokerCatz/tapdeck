// SPDX-License-Identifier: MIT
#include "mapper.h"
#include <string.h>

void tdk_map_init(tdk_map_t *m, const tdk_config_t *cfg, tdk_sink_t sink)
{
    memset(m, 0, sizeof *m);
    m->cfg = cfg;
    m->sink = sink;
    m->one_key = -1;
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

static void apply(tdk_map_t *m, int src, tdk_action_t a, int tap)
{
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

static void release(tdk_map_t *m, int src);

static int modifier_like(tdk_action_t a)
{
    return a.type == TDK_ACT_FN || a.type == TDK_ACT_LAYER_GO || (a.type == TDK_ACT_KEY && (a.param & 0xFF) == 0);
}

// The waiting button turns into a long press (as_hold) or a tap (press now; it is released when the key is).
static void settle(tdk_map_t *m, int as_hold)
{
    if (!m->pend.active) return;
    int src = m->pend.src;
    tdk_action_t a = as_hold ? m->pend.hold : m->pend.tap;
    m->pend.active = 0;
    apply(m, src, a, 0);
}

static void press(tdk_map_t *m, int src, int tap, uint32_t now)
{
    if (m->pend.active) settle(m, modifier_like(m->pend.hold));   // another key while one waits
    if (m->held[src].type != TDK_ACT_NONE) {   // a stuck or duplicate press: let go of the old one first
        tdk_action_t old = m->held[src];
        m->held[src].type = TDK_ACT_NONE;
        release_old(m, old);
    }
    tdk_action_t a = resolve(m, src);
    int btn = src < TDK_NPINS ? src : src >= 3 * TDK_NPINS ? src - 2 * TDK_NPINS : -1;   // button index (pin or matrix key); encoder sources have none
    if (!tap && btn >= 0) {
        tdk_action_t hd = m->cfg->hold[m->fn_cnt ? TDK_PLANE_FN : m->layer][btn];
        if (hd.type == TDK_ACT_FN && m->fn_cnt) hd.type = TDK_ACT_NONE;   // a second Fn does not nest
        if (hd.type != TDK_ACT_NONE) {
            m->pend.active = 1; m->pend.src = (uint8_t)src; m->pend.t0 = now; m->pend.thr_ms = (uint32_t)m->cfg->hold_ms10[btn] * 10u;
            m->pend.tap = a; m->pend.hold = hd;
            return;
        }
    }
    apply(m, src, a, tap);
}

static void release(tdk_map_t *m, int src)
{
    if (m->pend.active && m->pend.src == src) settle(m, 0);   // released early: a tap, pressed and released now
    tdk_action_t a = m->held[src];
    m->held[src].type = TDK_ACT_NONE;
    if (a.type == TDK_ACT_NONE) return;
    release_old(m, a);
}

void tdk_map_tick(tdk_map_t *m, uint32_t now)
{
    if (m->pend.active && (uint32_t)(now - m->pend.t0) >= m->pend.thr_ms) settle(m, 1);
}

void tdk_map_event(tdk_map_t *m, tdk_ev_t ev, uint32_t now)
{
    if (ev.pin >= TDK_NBTN || (ev.type != TDK_EV_BTN_DOWN && ev.type != TDK_EV_BTN_UP && ev.pin >= TDK_NPINS)) return;
    if (ev.pin < TDK_NPINS && m->cfg->pins[ev.pin].role == TDK_ROLE_SWITCH) {   // a selector switch position: it sets the layer, it is not a key
        uint8_t bit = (uint8_t)(1u << (m->cfg->pins[ev.pin].peer & 3));
        if (ev.type == TDK_EV_BTN_DOWN) m->sw_mask |= bit; else if (ev.type == TDK_EV_BTN_UP) m->sw_mask &= (uint8_t)~bit;
        else return;
        uint8_t l = 0;
        for (uint8_t k = 1; k < TDK_NLAYERS; k++) if (m->sw_mask & (1u << k)) l = k;
        m->layer = l;
        return;
    }
    if ((m->cfg->input_flags & TDK_INF_ONE_KEY) && (ev.type == TDK_EV_BTN_DOWN || ev.type == TDK_EV_BTN_UP)) {
        // Hardware that cannot tell keys apart (a remote's matrix without diodes): the first key down owns the output, every other
        // key is ignored until it is let go, and so is its release. A key that is still held when the owner lets go does not start late.
        if (ev.type == TDK_EV_BTN_DOWN) { if (m->one_key >= 0 && m->one_key != ev.pin) return; m->one_key = ev.pin; }
        else { if (m->one_key != ev.pin) return; m->one_key = -1; }
    }
    switch (ev.type) {
    case TDK_EV_BTN_DOWN: press(m, TDK_SRC_BTN(ev.pin), 0, now); break;
    case TDK_EV_BTN_UP: release(m, TDK_SRC_BTN(ev.pin)); break;
    case TDK_EV_ENC_CW: press(m, TDK_SRC_CW(ev.pin), 1, now); release(m, TDK_SRC_CW(ev.pin)); break;
    case TDK_EV_ENC_CCW: press(m, TDK_SRC_CCW(ev.pin), 1, now); release(m, TDK_SRC_CCW(ev.pin)); break;
    default: break;
    }
}

void tdk_map_release_all(tdk_map_t *m)
{
    m->pend.active = 0; m->one_key = -1;
    for (int s = 0; s < TDK_NSRC; s++) release(m, s);
}
