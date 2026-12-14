// tapdeck config page: UI. State lives in S; render() rebuilds the current tab, live frames only repaint classes (paintLive).
// Rules that keep it phone-friendly: nothing asynchronous calls render() (live frames, timers, progress only patch nodes), text inputs only
// mutate state and call markDirty(), strings come from t() (never glued together), data-t attributes are hooks for the scripted test.
import { TARGET, cmpVersion, geom, setChip, CHIPS, chipName, UNTESTED_CHIPS, convertConfig, LED, COLOR_ORDERS, PINF, connectBle, makeBackup, parseBackup, parseImage, ProtoError, ROLE, ACT, MX, MX_MAX, NMKEY, NPINS, NBTN, srcBtn, NLAYERS, NPLANES, FN_PLANE, PIN_GPIO, NIR, IR_DRAFT, irDescribe, parseIrFile, makeIrFile, cleanIrName } from './tapdeck.js';
import { BOARDS } from './boards.js';
import { KEYS, keyGroup, MODS, CONSUMER, AXES, MOUSE_BTNS, HAT, XBOX_BUTTONS, ACTION_TYPES, actionLabel } from './keys.js';
import { t, setLang, getLang, detectLang, applyStatic, LANGS, LANG_NAMES } from './i18n.js';

const $ = (id) => document.getElementById(id);
const h = (tag, attrs = {}, ...kids) => {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'class') e.className = v;
    else if (v === true) e.setAttribute(k, '');
    else if (v !== false && v != null) e.setAttribute(k, v);
  }
  for (const c of kids.flat()) if (c != null && c !== false) e.append(c.nodeType ? c : document.createTextNode(c));
  return e;
};
const clone = (o) => JSON.parse(JSON.stringify(o));

// ---------- state ----------
const S = { mxSeen: new Set(), mxOpen: false, dev: null, info: null, cfg: null, saved: null, dirty: false, tab: 'pins', layer: 0, sel: null, openPin: null, pick: null, update: null,
  latest: null, outdated: false, live: null, base: null, hot: {}, hotTimer: {}, lastHot: -1, wiz: null, demo: false, restarting: false, modeSwitch: false, keep: {} };
const flags = (i) => (S.info ? S.info.pins[i].flags : 0), adcOf = (i) => (S.info ? S.info.pins[i].adc : i < 5 ? i : -1);
const gpio = (i) => PIN_GPIO[i];
// Hardware: the chip fixes the pin list; the picked board only hides the pins its headers do not have, and names the BOOT and LED pins.
const noPull = (i) => !!(flags(i) & PINF.INPUT_ONLY);   // classic ESP32 GPIO34..39: no internal pull resistors
const boardOf = (c) => BOARDS.find((b) => b.num === c.board && b.chip === c.chip) || null;   // null = generic (every pin of the chip)
const reserved = (i) => { const c = S.cfg, g = gpio(i); return g === c.boot || (c.led.type !== LED.NONE && g === c.led.gpio) || g === c.irTx || g === c.irRx; };   // BOOT, LED and infrared pins are never keys
const onBoard = (i) => { const b = boardOf(S.cfg); return !b || !b.pins || b.pins.some(([g]) => g === gpio(i)); };
const selectable = (i) => !reserved(i) && onBoard(i);                                 // may be given a role
const visible = (i) => !reserved(i) && (onBoard(i) || S.cfg.pins[i].role !== ROLE.UNUSED);   // listed (a pin already in use is always shown)
const p2 = (n) => String(n).padStart(2, '0');   // GPIO numbers are always shown with two digits, in a monospace face
const mxKeyName = (b) => `R${((b - NPINS) >> 3) + 1}C${((b - NPINS) & 7) + 1}`;   // a matrix key: its row and column number
const pinTitle = (i) => i >= NPINS ? mxKeyName(i) : (S.cfg.pins[i].name ? t('pin.titleNamed', { gpio: p2(gpio(i)), name: S.cfg.pins[i].name }) : t('pin.title', { gpio: p2(gpio(i)) }));

// ---------- messages, status ----------
function say(text, kind = 'ok', ms = 4000, action) {
  const m = $('msg');
  m.replaceChildren(h('span', { class: 'grow' }, text), action ? h('button', { 'data-t': 'msg-action', onclick: action.fn }, action.label) : null,
    h('button', { 'data-t': 'msg-close', 'aria-label': t('msg.close'), onclick: () => { m.className = ''; } }, '✕'));
  m.className = 'show ' + kind;
  clearTimeout(say.t); if (ms) say.t = setTimeout(() => { m.className = ''; }, ms);
}
const sayErr = (e) => say(t('msg.failed', { err: errText(e) }), 'err', 0);
function errText(e) {
  if (e instanceof ProtoError) return e.status === 2 ? t('err.status.2', { msg: e.message }) : t('err.status.' + e.status) || e.message;
  return (e && e.message) || String(e);
}
function updateStatus() {
  const s = $('status');
  s.textContent = S.dev && S.info ? t('status.on', { name: S.cfg ? S.cfg.name : '?', fw: S.info.fw }) : t('status.off');
  s.classList.toggle('on', !!S.dev);
}
function markDirty() {
  S.dirty = JSON.stringify(S.cfg) !== JSON.stringify(S.saved);
  document.body.classList.toggle('dirty', S.dirty);
}
addEventListener('beforeunload', (e) => { if (S.dirty || (S.update && S.update.busy)) { e.preventDefault(); e.returnValue = ''; } });

// ---------- connection ----------
async function connect() {
  try {
    if (S.demo) { const { mockDevice } = await import('./mock.js'); const q = new URLSearchParams(location.search); S.dev = mockDevice(q.get('fw') || undefined, q.has('oldformat') ? 855 : undefined, { s3: 9, esp32: 0, c6: 13, c5: 23 }[q.get('chip')] ?? 5); }
    else S.dev = await connectBle(navigator.bluetooth, onDisconnected);
    S.info = await S.dev.info();
    S.latest = await fetchLatest();
    S.unknownChip = !CHIPS[S.info.chip];
    if (!S.unknownChip) setChip(S.info.chip);
    S.outdated = S.unknownChip || S.info.cfgSize !== geom(S.info.chip).size;   // a firmware this page cannot read the settings of: only offer the update
    S.live = null; S.base = null; S.sel = null; S.mxSeen = new Set(); S.mxOpen = false; S.dirty = false; S.update = null; S.wiz = null;
    if (S.outdated) { S.cfg = null; S.saved = null; }
    else {
      S.cfg = await S.dev.readConfig(); normalize(S.cfg); S.saved = clone(S.cfg);
      S.dev.onLive = onLive;
      await S.dev.monitor(true, +$('pull').value);
      S.ir = null; loadIr();   // the infrared slots, in the background
    }
    markDirty();
    $('msg').className = '';
    if (!S.outdated && !(S.demo && location.hash)) S.tab = S.cfg.pins.some((q) => q.role !== ROLE.UNUSED) ? 'keys' : 'hw';   // first visit: start with the hardware; later: the keys
    if (S.outdated) say(t('fw.tooOld'), 'err', 0);
    else if (updateAvailable()) { S.tab = 'device'; say(t('msg.updateAvailable', { version: S.latest.version }), 'ok', 6000); }
    $('connect').style.display = 'none'; $('disconnect').style.display = ''; $('intro').style.display = 'none'; $('app').style.display = '';
    updateStatus(); render();
  } catch (e) {
    if (e && e.name === 'NotFoundError') return;   // the chooser was cancelled
    say(t('msg.connectFailed', { err: errText(e) }) + (S.demo ? '' : ' ' + t('msg.pairFirst')), 'err', 0);
    try { S.dev && S.dev.close(); } catch (x) { /* ignore */ }
    S.dev = null;
  }
}
// The newest published firmware: web/firmware/latest.json, written by tools/release.sh next to the matching tapdeck.bin.
async function fetchLatest() {
  if (S.latest) return S.latest;
  try {
    const r = await fetch('firmware/latest.json', { cache: 'no-store', signal: AbortSignal.timeout(4000) });
    if (!r.ok) return null;
    const j = await r.json();
    return j && typeof j.version === 'string' && (typeof j.file === 'string' || (j.images && typeof j.images === 'object')) ? j : null;
  } catch (e) { return null; }
}
// latest.json lists one image per chip ({ version, images: { esp32c3: { file, size, sha256 } } }); the old single-image form is a C3 image.
const imageFor = (L, chip) => (L && CHIPS[chip] ? (L.images ? L.images[CHIPS[chip].key] : chip === 5 ? L : null) || null : null);
const updateAvailable = () => !!(S.latest && S.info && S.info.otaMax && imageFor(S.latest, S.info.chip) && cmpVersion(S.info.fw, S.latest.version) < 0);
function onDisconnected() {
  wizardStop(); S.wiz = null; irStop();
  S.dev = null; S.live = null; S.dirty = false; markDirty(); updateStatus();
  $('connect').style.display = ''; $('disconnect').style.display = 'none';
  $('intro').style.display = ''; $('app').style.display = 'none';
  document.body.classList.remove('has-sheet');
  if (S.restarting) S.restarting = false;   // the message about the restart stays
  else say(t('msg.disconnected'), 'ok', 3000);
}
async function disconnect() { if (S.dev) { const d = S.dev; onDisconnected(); try { await d.close(); } catch (e) { /* ignore */ } } }
async function run(okText, fn) {
  try { const r = await fn(); say(okText, 'ok'); return { ok: true, r }; } catch (e) { sayErr(e); return { ok: false }; }
}
const connectAgain = () => ({ label: t('msg.connectAgain'), fn: connect });

async function applyConfig() {
  const [mr, mc] = mxSizeOf(S.cfg);
  if (!mr !== !mc) { say(t('mx.incomplete'), 'err', 6000); S.tab = 'hw'; render(); return; }
  const modeChanged = S.cfg.gamepadMode !== S.saved.gamepadMode;
  if (modeChanged) S.restarting = true;
  try { await S.dev.writeConfig(S.cfg); }
  catch (e) { S.restarting = false; sayErr(e); return; }
  S.saved = clone(S.cfg); markDirty();
  if (modeChanged) { onDisconnected(); say(t('msg.modeSaved'), 'ok', 0, connectAgain()); return; }
  S.info = await S.dev.info().catch(() => S.info);
  updateStatus(); say(t('msg.saved'), 'ok');
}
async function discard() { S.cfg = await S.dev.readConfig(); S.saved = clone(S.cfg); markDirty(); render(); say(t('msg.discarded'), 'ok', 2500); }

// ---------- live view ----------
function onLive(f) {
  if (!S.base) S.base = { levels: f.levels, adc: f.adc.slice() };   // what "idle" looks like: the first frame
  S.live = f;
  for (let i = 0; i < NPINS; i++) {
    const lv = (f.levels >> i) & 1, bl = (S.base.levels >> i) & 1, a = adcOf(i);
    const active = lv !== bl || (a >= 0 && Math.abs(f.adc[a] - S.base.adc[a]) > 700 && S.cfg.pins[i].role !== ROLE.ANALOG);
    if (active) { if (!S.hot[i]) S.lastHot = i; S.hot[i] = true; clearTimeout(S.hotTimer[i]); S.hotTimer[i] = setTimeout(() => { S.hot[i] = false; paintLive(); }, 1200); }
  }
  paintLive();
}
function paintMatrix(f) {
  const bits = f.matrix || 0n, down = (k) => ((bits >> BigInt(k)) & 1n) === 1n, sizes = mxSize();
  for (let k = 0; k < NMKEY; k++) if (down(k)) S.mxSeen.add(k);
  for (const e of document.querySelectorAll('[data-kind="mxcell"]')) { const k = +e.dataset.key; e.classList.toggle('act', down(k)); e.classList.toggle('seen', S.mxSeen.has(k)); }
  for (const e of document.querySelectorAll('[data-kind="mxhead"],[data-kind="mxdot"]')) {
    const row = +e.dataset.role === ROLE.MROW, k = +e.dataset.k, n = row ? sizes[1] : sizes[0]; let any = false;
    for (let j = 0; j < n; j++) if (down(row ? k * 8 + j : j * 8 + k)) any = true;
    e.classList.toggle('act', any);
  }
  const seen = document.querySelector('[data-t="mx-seen"]');
  if (seen) seen.textContent = t('mx.seen', { n: [...S.mxSeen].filter((k) => (k >> 3) < sizes[0] && (k & 7) < sizes[1]).length, total: seen.dataset.total });
}
function paintLive() {
  const f = S.live; if (!f) return;
  paintMatrix(f);
  for (const b of document.querySelectorAll('[data-layerbtn]')) { const l = +b.dataset.layerbtn; b.classList.toggle('live', l === FN_PLANE ? !!(f.layers & 16) : !!((f.layers >> l) & 1)); }
  for (const e of document.querySelectorAll('[data-pin],[data-kind="wizpin"]')) {
    const i = +(e.dataset.pin || 0), kind = e.dataset.kind;
    if (i >= NPINS) { if (kind === 'cell') e.classList.toggle('act', (((f.matrix || 0n) >> BigInt(i - NPINS)) & 1n) === 1n); continue; }   // a matrix key
    const lv = (f.levels >> i) & 1, a = adcOf(i);
    if (kind === 'dot') e.className = 'dot ' + (S.hot[i] ? 'act' : lv ? 'hi' : '');
    else if (kind === 'chip') e.className = S.hot[i] ? 'act' : lv ? 'hi' : '';
    else if (kind === 'row') e.classList.toggle('hot', !!S.hot[i]);
    else if (kind === 'cell') e.classList.toggle('act', !!((f.pressed >> i) & 1) || !!S.hot[i]);
    else if (kind === 'wizpin') e.textContent = S.lastHot >= 0 ? t('wiz.lastPin', { gpio: p2(gpio(S.lastHot)) }) : t('wiz.noPin');
    else if (kind === 'adc' && a >= 0) e.firstChild.style.transform = `scaleX(${f.adc[a] / 4095})`;
    else if (kind === 'raw' && a >= 0) e.textContent = f.adc[a];
  }
}

// ---------- small widgets ----------
const sel = (opts, val, on, attrs = {}) => h('select', { ...attrs, onchange: (e) => on(e.target.value) }, opts.map((o) => (o.group
  ? h('optgroup', { label: o.group }, o.items.map(([v, txt]) => h('option', { value: v, selected: String(v) === String(val) }, txt)))
  : h('option', { value: o[0], selected: String(o[0]) === String(val) }, o[1]))));
const seg = (opts, val, on, tt) => h('div', { class: 'seg', role: 'group' }, opts.map(([v, txt]) => h('button', { class: String(v) === String(val) ? 'sel' : '', 'data-t': tt ? `${tt}-${v}` : null, onclick: () => on(v) }, txt)));
function stepper(val, min, max, on, tt, unit) {
  const out = h('output', {}, unit ? `${val} ${unit}` : String(val));
  const set = (v) => { v = Math.max(min, Math.min(max, v)); val = v; out.textContent = unit ? `${v} ${unit}` : String(v); on(v); };
  return h('span', { class: 'step', 'data-t': tt }, h('button', { 'aria-label': '−', onclick: () => set(val - 1) }, '−'), out, h('button', { 'aria-label': '+', onclick: () => set(val + 1) }, '+'));
}
const numInput = (val, min, max, on, tt) => h('input', { type: 'number', inputmode: 'numeric', min, max, value: val, 'data-t': tt, onchange: (e) => { const v = Math.max(min, Math.min(max, Math.round(+e.target.value || 0))); e.target.value = v; on(v); } });
const chipCheck = (label, checked, on, tt) => h('label', { class: 'chipbtn' + (checked ? ' sel' : '') }, h('input', { type: 'checkbox', checked: !!checked, 'data-t': tt, onchange: (e) => { e.target.parentNode.classList.toggle('sel', e.target.checked); on(e.target.checked); } }), label);
const field = (label, ...ctl) => h('div', { class: 'row' }, h('label', { class: 'lab' }, label), ...ctl);

// ---------- tabs ----------
const TABS = ['hw', 'pins', 'layout', 'ir', 'keys', 'device'];
const irTabOn = () => !!(S.info && S.info.nir && S.cfg && (S.cfg.irTx !== 255 || S.cfg.irRx !== 255));   // the infrared tab appears once the board has an infrared pin
const tabsNow = () => TABS.filter((id) => id !== 'ir' || irTabOn());
function render() {
  const nav = $('tabs');
  if (S.outdated) { nav.replaceChildren(); $('view').replaceChildren(firmwareCard()); return; }
  if (S.tab === 'ir' && !irTabOn()) S.tab = 'hw';
  nav.replaceChildren(...tabsNow().map((id) => h('button', { class: S.tab === id ? 'sel' : '', 'data-t': 'tab-' + id, onclick: () => { wizardStop(); S.wiz = null; S.tab = id; render(); } }, t('tab.' + id) + (id === 'device' && updateAvailable() ? ' •' : ''))));
  const keep = [...document.querySelectorAll('[data-keep]')].map((e) => [e.dataset.keep, e.scrollLeft, e.scrollTop]);
  const v = $('view');
  document.body.classList.toggle('has-sheet', S.tab === 'keys' && S.sel !== null);
  v.replaceChildren(...[S.wiz ? viewWizard() : { hw: viewHardware, pins: viewPins, layout: viewLayout, ir: viewIr, keys: viewKeys, device: viewDevice }[S.tab]()].flat());
  const nextTab = tabsNow()[tabsNow().indexOf(S.tab) + 1];   // a guide through the steps: every view but the last ends with a way to the next one
  if (!S.wiz && nextTab && S.tab !== 'keys') v.append(h('div', { class: 'row', style: 'margin-top:.75rem' }, h('button', { class: 'primary grow', 'data-t': 'next', onclick: () => { S.tab = nextTab; render(); scrollTo(0, 0); } }, t('guide.next', { tab: t('tab.' + nextTab) }))));
  for (const [k, l, tp] of keep) { const e = document.querySelector(`[data-keep="${k}"]`); if (e) { e.scrollLeft = l; e.scrollTop = tp; } }
  paintLive(); markDirty();
}

// ----- pins -----
// Layers: four, each standing alone (an empty key does nothing), plus one shared plane of Fn hotkeys that is used while the single Fn key is held.
// The Fn key is the same on every layer, so it is stored as the "Fn" action on layers 0..3; this page keeps that consistent.
const NONE = () => ({ type: ACT.NONE, param: 0 });
// Buttons: pins with the button role, then the keys of the matrix (button index NPINS + row * 8 + column). A button's keymap source is srcBtn(b).
const mxSizeOf = (c) => [c.pins.filter((q) => q.role === ROLE.MROW).length, c.pins.filter((q) => q.role === ROLE.MCOL).length];
const buttonsOf = (c) => {
  const out = c.pins.map((q, i) => i).filter((i) => c.pins[i].role === ROLE.BUTTON), [nr, nc] = mxSizeOf(c);
  for (let r = 0; r < nr; r++) for (let k = 0; k < nc; k++) out.push(NPINS + r * 8 + k);
  return out;
};
const findFn = (c) => buttonsOf(c).find((b) => c.keymap[0][srcBtn(b)].type === ACT.FN) ?? -1;
function enforceFn(c, fn) {
  if (c.oneKey) fn = -1;   // one key at a time: there is no way to hold Fn and press another key
  for (let l = 0; l < NPLANES; l++) for (let s = 0; s < c.keymap[l].length; s++) {
    const a = c.keymap[l][s];
    if (a.type === ACT.RESERVED || a.type === ACT.FN || (a.type === ACT.IR && c.irTx === 255) || ((a.type === ACT.TYPE_TEXT || a.type === ACT.HOST) && l !== FN_PLANE)) c.keymap[l][s] = NONE();
  }
  const isBtn = new Set(buttonsOf(c));
  for (let l = 0; l < NPLANES; l++) for (let p = 0; p < NBTN; p++) {   // long presses: buttons only, Fn only on the layers, text and host only in the Fn plane, never on the Fn key itself
    const a = c.hold[l][p];
    if (!isBtn.has(p) || p === fn || a.type === ACT.RESERVED || (a.type === ACT.IR && c.irTx === 255) || (a.type === ACT.FN && (l === FN_PLANE || c.oneKey)) || ((a.type === ACT.TYPE_TEXT || a.type === ACT.HOST) && l !== FN_PLANE)) c.hold[l][p] = NONE();
  }
  if (fn >= 0) for (let l = 0; l < NLAYERS; l++) c.keymap[l][srcBtn(fn)] = { type: ACT.FN, param: 0 };
}
const normalize = (c) => enforceFn(c, findFn(c));
const layerName = (l) => (l === FN_PLANE ? t('keys.fnPlane') : t('keys.layerN', { n: 'ABCD'[l] }));
function freeEncoderPeer(i) {
  const p = S.cfg.pins, q = p[i];
  if (q.role === ROLE.ENC_A || q.role === ROLE.ENC_B) { const o = q.peer; p[o].role = ROLE.UNUSED; p[o].peer = 0; }
}
function setRole(i, role) {
  const p = S.cfg.pins;
  freeEncoderPeer(i);
  p[i].role = role; p[i].peer = 0;
  if (role === ROLE.ENC_A) {
    const j = p.findIndex((q, k) => k !== i && q.role === ROLE.UNUSED && selectable(k));   // first free pin of this board (not BOOT / LED)
    if (j < 0) { p[i].role = ROLE.UNUSED; say(t('pin.noFreePin'), 'err'); return; }
    p[i].pull = noPull(i) ? 0 : +$('pull').value; p[i].invert = 0;   // same default as a button: follows the wiring choice
    pairEncoder(i, j);
  }
  if (role === ROLE.SWITCH) {   // a selector switch position: the first layer (B, C, D) no other position selects
    const free = [1, 2, 3].find((l) => !p.some((q, k) => k !== i && q.role === ROLE.SWITCH && q.peer === l));
    if (free === undefined) { p[i].role = ROLE.UNUSED; say(t('pin.noLayerLeft'), 'err'); return; }
    p[i].peer = free;
  }
  if (role === ROLE.BUTTON || role === ROLE.SWITCH) setWiring(p[i], noPull(i) ? (+$('pull').value === 2 ? 'exthigh' : 'extlow') : +$('pull').value === 2 ? 'vcc' : 'gnd');
  if (role === ROLE.ANALOG) { S.cfg.analog[i].target = S.cfg.analog[i].target || 1; S.cfg.analog[i].axis = 4; }
  else S.cfg.analog[i].target = 0;
  tidy();
}
// Button wiring in one choice: the pull and the pressed level always go together.
const WIRINGS = { gnd: [1, 0], vcc: [2, 1], extlow: [0, 0], exthigh: [0, 1] };
function setWiring(q, w) { [q.pull, q.invert] = WIRINGS[w]; }
const wiringOf = (q) => Object.keys(WIRINGS).find((k) => WIRINGS[k][0] === q.pull && WIRINGS[k][1] === q.invert) || 'custom';
function pairEncoder(a, b) {
  const p = S.cfg.pins;
  p[a].peer = b; p[b].role = ROLE.ENC_B; p[b].peer = a; p[b].pull = noPull(b) || noPull(a) ? 0 : p[a].pull; p[a].pull = p[b].pull; p[b].invert = 0;
  if (!p[a].detent) p[a].detent = 4;
}
// A pin that is no longer used must not keep a keymap entry or a layout cell.
function tidy() {
  const c = S.cfg;
  for (let i = 0; i < NPINS; i++) {
    const r = c.pins[i].role;
    if (r !== ROLE.BUTTON && r !== ROLE.ENC_A) for (let l = 0; l < NPLANES; l++) c.keymap[l][i] = NONE();
    if (r !== ROLE.ENC_A) for (let l = 0; l < NPLANES; l++) for (const s of [NPINS + i, 2 * NPINS + i]) c.keymap[l][s] = NONE();
    if (r === ROLE.UNUSED || r === ROLE.ENC_B || r === ROLE.SWITCH) c.layout.pos[i] = [0xFF, 0xFF];
    if (r !== ROLE.ANALOG) c.analog[i].target = 0;
  }
  const nr = mxLines(ROLE.MROW).length, nc = mxLines(ROLE.MCOL).length;   // keys of rows / columns that are gone lose their action and cell
  for (let k = 0; k < NMKEY; k++) {
    if ((k >> 3) < nr && (k & 7) < nc) continue;
    for (let l = 0; l < NPLANES; l++) { c.keymap[l][3 * NPINS + k] = NONE(); c.hold[l][NPINS + k] = NONE(); }
    c.layout.pos[NPINS + k] = [0xFF, 0xFF]; c.holdMs[NPINS + k] = 25;
  }
  normalize(c);
}

// ----- key matrix: rows and columns are pins with a role and their number (peer) in the matrix -----
const mxLines = (role) => S.cfg.pins.map((q, i) => i).filter((i) => S.cfg.pins[i].role === role).sort((a, b) => S.cfg.pins[a].peer - S.cfg.pins[b].peer);
const mxSize = () => [mxLines(ROLE.MROW).length, mxLines(ROLE.MCOL).length];
const mxWired = (c) => JSON.stringify([c.mxMode, c.pins.map((q) => (q.role === ROLE.MROW || q.role === ROLE.MCOL ? [q.role, q.peer] : 0))]);
const mxFree = (i) => selectable(i) && S.cfg.pins[i].role === ROLE.UNUSED && !(flags(i) & PINF.INPUT_ONLY);   // lines need pull-ups and outputs: no input-only pins
function mxAdd(role, i) {
  const n = mxLines(role).length;
  if (n >= MX_MAX) return;
  setRole(i, role); const q = S.cfg.pins[i]; q.peer = n; q.pull = 0; q.invert = 0; q.debounce = 5; q.detent = 1;
  markDirty(); render();
}
function mxRenumber(role) { mxLines(role).forEach((i, k) => { S.cfg.pins[i].peer = k; }); }
function mxRemove(i) { const role = S.cfg.pins[i].role; setRole(i, ROLE.UNUSED); S.cfg.pins[i].name = ''; mxRenumber(role); tidy(); markDirty(); render(); }
function mxMove(role, k, d) {
  const l = mxLines(role), a = l[k], b = l[k + d]; if (b === undefined) return;
  [S.cfg.pins[a].peer, S.cfg.pins[b].peer] = [S.cfg.pins[b].peer, S.cfg.pins[a].peer]; markDirty(); render();
}
function mxClear() { for (const role of [ROLE.MROW, ROLE.MCOL]) for (const i of mxLines(role)) { setRole(i, ROLE.UNUSED); S.cfg.pins[i].name = ''; } tidy(); markDirty(); render(); }
function mxState() {   // grey: not on the board yet, green: the board scans it
  const [nr, nc] = mxSize();
  if (!nr && !nc) return null;
  if (!nr || !nc) return ['bad', t('mx.incomplete')];
  return mxWired(S.cfg) !== mxWired(S.saved) ? ['off', t('mx.notSaved')] : ['on', t('mx.scanning')];
}
function mxDiodeSvg(mode) {   // one key between a row and a column line, the diode's striped end (cathode) on the side that is driven
  const svg = (tag, a = {}, ...k) => { const e = document.createElementNS('http://www.w3.org/2000/svg', tag); for (const [n, v] of Object.entries(a)) e.setAttribute(n, v); e.append(...k); return e; };
  const g = svg('svg', { viewBox: '0 0 120 40', width: 120, height: 40, 'aria-hidden': 'true', class: 'mxsvg', 'data-t': 'mx-svg' });
  const ln = (x1, y1, x2, y2) => svg('line', { x1, y1, x2, y2, stroke: 'currentColor', 'stroke-width': 2 });
  g.append(ln(2, 8, 118, 8), ln(2, 32, 118, 32), ln(30, 8, 30, 14), ln(30, 26, 30, 32), svg('path', { d: 'M22 14 L38 14 M30 14 L30 20 M30 26 L30 20', stroke: 'currentColor', fill: 'none', 'stroke-width': 2 }));
  if (mode === MX.NO_DIODE) g.append(ln(80, 8, 80, 32));
  else {
    const up = mode === MX.ROWS_DRIVEN;   // cathode towards the row (top line) for column-to-row
    g.append(ln(80, 8, 80, 12), ln(80, 28, 80, 32), svg('path', { d: up ? 'M72 24 L88 24 L80 14 Z' : 'M72 16 L88 16 L80 26 Z', fill: 'currentColor' }), ln(72, up ? 14 : 26, 88, up ? 14 : 26));
  }
  g.append(svg('text', { x: 2, y: 5, 'font-size': 7, fill: 'currentColor' }, 'row'), svg('text', { x: 2, y: 39, 'font-size': 7, fill: 'currentColor' }, 'col'));
  return g;
}
function matrixCard() {
  const c = S.cfg, [nr, nc] = mxSize(), on = nr + nc > 0 || S.mxOpen, card = h('div', { class: 'card', 'data-t': 'mx-card' }, h('h2', {}, t('mx.title')), h('p', { class: 'small mute', style: 'margin:0 0 .5rem' }, t('mx.help')),
    seg([[0, t('mx.no')], [1, t('mx.use')]], on ? 1 : 0, (v) => { if (v) S.mxOpen = true; else { S.mxOpen = false; mxClear(); } render(); }, 'mx-use'));
  if (!on) return card;
  const modes = [[MX.ROWS_DRIVEN, t('mx.mode0')], [MX.COLS_DRIVEN, t('mx.mode1')], [MX.NO_DIODE, t('mx.mode2')]];
  card.append(h('h3', {}, t('mx.diodes')), seg(modes, c.mxMode, (v) => { c.mxMode = v; markDirty(); render(); }, 'mx-mode'),
    h('div', { class: 'row', style: 'align-items:center' }, mxDiodeSvg(c.mxMode), h('p', { class: 'small mute grow', style: 'margin:0' }, [t('mx.mode0help'), t('mx.mode1help'), t('mx.mode2help')][c.mxMode])));
  for (const [role, title, addTxt, nameKey, hook] of [[ROLE.MROW, t('mx.rows'), t('mx.addRow'), 'row', 'mx-add-row'], [ROLE.MCOL, t('mx.cols'), t('mx.addCol'), 'col', 'mx-add-col']]) {
    const lines = mxLines(role), free = c.pins.map((q, i) => i).filter(mxFree);
    card.append(h('h3', {}, title));
    lines.forEach((i, k) => {
      const q = c.pins[i], lab = role === ROLE.MROW ? t('mx.rowN', { n: k + 1 }) : t('mx.colN', { n: k + 1 });
      card.append(h('div', { class: 'mxline', 'data-t': 'mx-line', 'data-pin': i, 'data-kind': 'mxline', 'data-role': role, 'data-k': k },
        h('div', { class: 'mxhead' }, h('span', { class: 'dot', 'data-pin': i, 'data-kind': 'mxdot', 'data-role': role, 'data-k': k }), h('b', { class: 'num' }, lab), h('span', { class: 'tag' }, 'GPIO' + p2(gpio(i))),
          flags(i) & PINF.STRAP ? h('span', { class: 'tag' }, 'strap') : ''),
        h('div', { class: 'mxtools' },
          h('input', { type: 'text', maxlength: 8, value: q.name, 'data-t': 'mx-name', 'aria-label': t('pin.name'), placeholder: t('pin.name'), oninput: (e) => { q.name = e.target.value.replace(/[^\x20-\x7e]/g, ''); markDirty(); } }),
          h('button', { 'data-t': 'mx-up', 'aria-label': t('mx.up'), disabled: k === 0, onclick: () => mxMove(role, k, -1) }, '↑'),
          h('button', { 'data-t': 'mx-down', 'aria-label': t('mx.down'), disabled: k === lines.length - 1, onclick: () => mxMove(role, k, 1) }, '↓'),
          h('button', { 'data-t': 'mx-remove', 'aria-label': t('mx.remove'), onclick: () => mxRemove(i) }, '✕'))));
    });
    if (lines.length < MX_MAX) card.append(sel([['', addTxt], ...free.map((i) => [i, 'GPIO' + p2(gpio(i)) + (flags(i) & PINF.STRAP ? ' (strap)' : '')])], '', (v) => { if (v !== '') mxAdd(role, +v); }, { 'data-t': hook, style: 'width:100%' }));
    else card.append(h('p', { class: 'small mute' }, t('mx.max')));
  }
  const st = mxState();
  if (st) {
    card.append(h('p', { class: 'small mxstate ' + st[0], 'data-t': 'mx-state' }, h('span', { class: 'dot' + (st[0] === 'on' ? ' hi' : '') }), ' ', st[1]));
    if (nr && nc) {
      const grid = h('div', { class: 'mxgrid' + (st[0] === 'on' ? '' : ' idle'), 'data-t': 'mx-grid', style: `grid-template-columns:1.6rem repeat(${nc},1fr)` }, h('span', {}));
      for (let k = 0; k < nc; k++) grid.append(h('span', { class: 'mxh', 'data-kind': 'mxhead', 'data-role': ROLE.MCOL, 'data-k': k, 'data-t': 'mx-colhead' }, k + 1));
      for (let r = 0; r < nr; r++) {
        grid.append(h('span', { class: 'mxh', 'data-kind': 'mxhead', 'data-role': ROLE.MROW, 'data-k': r, 'data-t': 'mx-rowhead' }, r + 1));
        for (let k = 0; k < nc; k++) grid.append(h('span', { class: 'mxcell', 'data-kind': 'mxcell', 'data-t': 'mx-cell', 'data-key': r * 8 + k, title: `R${r + 1}C${k + 1}` }, `R${r + 1}C${k + 1}`));
      }
      card.append(grid, h('p', { class: 'small mute', style: 'margin:.25rem 0', 'data-t': 'mx-seen', 'data-total': nr * nc }), h('p', { class: 'small mute', style: 'margin:0' }, t('mx.silent')));
    }
  }
  return card;
}
const readmeUrl = () => 'https://github.com/JokerCatz/tapdeck' + ({ 'zh-TW': '/blob/main/README.zh-TW.md', 'zh-CN': '/blob/main/README.zh-CN.md' }[getLang()] || '#readme');   // the guide, in the page's language
function viewHardware() { return [h('p', { class: 'small', style: 'margin:0 0 .5rem' }, h('a', { href: readmeUrl(), target: '_blank', rel: 'noopener', 'data-t': 'readme-hw' }, t('help.readme'))), hardwareCard(), matrixCard(), inputCard(), irCard()]; }

// How several keys at once are treated: normally all of them work. Hardware that cannot tell keys apart (a remote's matrix without diodes) can be limited to one.
function inputCard() {
  const c = S.cfg;
  return h('div', { class: 'card', 'data-t': 'input-card' }, h('h3', {}, t('inp.title')),
    h('div', { class: 'row' }, chipCheck(t('inp.oneKey'), c.oneKey, (v) => { c.oneKey = v; normalize(c); S.sel = null; markDirty(); render(); }, 'hw-onekey')),
    h('p', { class: 'small mute', style: 'margin:0' }, t('inp.help')));
}

// ----- hardware: board, BOOT button, LED -----
// The board picked here is only a mask over the chip's pins plus the BOOT / LED defaults; "generic" shows every pin and lets you set BOOT / LED by hand.
function freeReserved() {   // pins that became the BOOT or LED pin stop being keys
  const c = S.cfg; let n = 0;
  c.pins.forEach((q, i) => { if (reserved(i) && q.role !== ROLE.UNUSED) { freeEncoderPeer(i); q.role = ROLE.UNUSED; q.peer = 0; n++; } });
  if (n) { tidy(); say(t('hw.freed', { n }), 'err', 6000); }
}
function applyBoard(num) {
  const c = S.cfg, b = BOARDS.find((x) => x.num === num && x.chip === c.chip) || null;
  c.board = b ? b.num : 0;
  if (b) { c.boot = b.boot; c.led = { ...c.led, type: b.led.type, gpio: b.led.gpio, low: b.led.low }; }
  freeReserved(); render();
}
function ledText(c) {
  const g = p2(c.led.gpio);
  return c.led.type === LED.NONE ? t('hw.noLed') : c.led.type === LED.WS2812 ? t('hw.ledRgb', { gpio: g, order: COLOR_ORDERS[c.led.order] }) : c.led.low ? t('hw.ledLow', { gpio: g }) : t('hw.ledHigh', { gpio: g });
}
function hardwareCard() {
  const c = S.cfg, b = boardOf(c), generic = !b;
  const pinOpts = (extra, except) => [...extra, ...c.pins.map((q, i) => [gpio(i), 'GPIO' + p2(gpio(i))]).filter(([g], k) => (c.pins[k].role === ROLE.UNUSED || g === c.boot || g === c.led.gpio) && g !== except && g !== c.irTx && g !== c.irRx)];
  const card = h('div', { class: 'card', 'data-t': 'hw-card' }, h('h2', {}, t('hw.title')),
    UNTESTED_CHIPS.includes(c.chip) ? h('p', { class: 'small bad', 'data-t': 'hw-untested' }, t('hw.untested', { chip: chipName(c.chip) })) : '',
    field(t('hw.board'), sel([[0, t('hw.generic', { chip: chipName(c.chip) })], ...BOARDS.filter((x) => x.chip === c.chip).map((x) => [x.num, x.name])], c.board, (v) => applyBoard(+v), { 'data-t': 'board', class: 'grow' })),
    h('p', { class: 'small mute', style: 'margin:0', 'data-t': 'hw-summary' }, c.boot === 255 ? t('hw.noBoot') : t('hw.boot', { gpio: p2(c.boot) }), ' · ', ledText(c)));
  if (generic) {
    card.append(field(t('hw.bootPin'), sel(pinOpts([[255, t('hw.none')]], c.led.type ? c.led.gpio : -1), c.boot, (v) => { c.boot = +v; markDirty(); render(); }, { 'data-t': 'hw-boot' })),
      field(t('hw.ledType'), seg([[LED.NONE, t('hw.none')], [LED.GPIO, t('hw.ledPlain')], [LED.WS2812, t('hw.ledWs')]], c.led.type, (v) => {
        c.led.type = v; if (v && (c.led.gpio === 255 || c.led.gpio === c.boot)) c.led.gpio = (pinOpts([], c.boot).map((o) => o[0]).find((g) => !(flags(PIN_GPIO.indexOf(g)) & PINF.INPUT_ONLY))) ?? 255;
        if (!v) c.led.gpio = 255; freeReserved(); markDirty(); render(); }, 'hw-led')));
    if (c.led.type) {
      card.append(field(t('hw.ledPin'), sel(pinOpts([], c.boot).filter(([g]) => !(flags(PIN_GPIO.indexOf(g)) & PINF.INPUT_ONLY)), c.led.gpio, (v) => { c.led.gpio = +v; markDirty(); render(); }, { 'data-t': 'hw-led-pin' })));
      if (c.led.type === LED.GPIO) card.append(h('div', { class: 'row' }, chipCheck(t('hw.ledLowCheck'), c.led.low, (v) => { c.led.low = v; markDirty(); }, 'hw-led-low')));
      else card.append(field(t('hw.order'), sel(COLOR_ORDERS.map((o, k) => [k, o]), c.led.order, (v) => { c.led.order = +v; markDirty(); }, { 'data-t': 'hw-order' })));
    }
  }
  if (c.led.type) card.append(h('div', { class: 'row', 'data-t': 'hw-led-blink' }, h('label', { class: 'lab' }, t('hw.ledShows')), h('div', { class: 'chips' },
    chipCheck(t('hw.ledLayer'), c.led.layer, (v) => { c.led.layer = v; markDirty(); }, 'hw-led-layer'),
    chipCheck(t('hw.ledFlash'), c.led.flash, (v) => { c.led.flash = v; markDirty(); }, 'hw-led-flash'),
    chipCheck(t('hw.ledIdle'), c.led.idle, (v) => { c.led.idle = v; markDirty(); }, 'hw-led-idle'))));
  card.append(h('p', { class: 'small mute', style: 'margin:.25rem 0' }, generic ? t('hw.genericHelp') : t('hw.boardHelp')),
    h('div', { class: 'row stack' }, h('button', { 'data-t': 'hw-test', onclick: () => { S.wiz = { step: 'boot' }; render(); } }, t('hw.test'))));
  return card;
}

// ----- hardware test wizard: finds the BOOT button by pressing it, the LED by blinking it (1 s on, 4 s off tells the polarity) and the WS2812 colour order -----
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
function wizardStop() { const w = S.wiz; if (w && w.run) { w.run = false; if (S.dev) S.dev.ledTest(0, 0).catch(() => {}); } }
async function wizardBlink(gpioNo) {   // runs until wizardStop: high for 1 s, low for 4 s
  const w = S.wiz; w.run = true;
  try { while (w.run) { await S.dev.ledTest(1, gpioNo, 1, 0, 0, 0, 1000); await sleep(1000); if (!w.run) break; await S.dev.ledTest(1, gpioNo, 0, 0, 0, 0, 4000); await sleep(4000); } }
  catch (e) { w.run = false; sayErr(e); }
}
async function wizardColor(gpioNo, which) {   // shows one primary colour sent as if the LED were GRB: what it looks like tells the real order
  try { await S.dev.ledTest(2, gpioNo, 0, which === 'r' ? 60 : 0, which === 'g' ? 60 : 0, 0, 8000); } catch (e) { sayErr(e); }
}
const wizPins = () => S.cfg.pins.map((q, i) => i).filter((i) => S.cfg.pins[i].role === ROLE.UNUSED && !noPull(i) && onBoard(i) && gpio(i) !== S.cfg.boot && gpio(i) !== S.cfg.irTx && gpio(i) !== S.cfg.irRx).map((i) => [gpio(i), 'GPIO' + p2(gpio(i))]);
function viewWizard() {
  const w = S.wiz, c = S.cfg, back = () => { wizardStop(); S.wiz = null; render(); }, go = (step) => { wizardStop(); w.step = step; render(); };
  const head = h('div', { class: 'card' }, h('h2', {}, t('wiz.title')), h('p', { class: 'small mute', style: 'margin:0' }, t('wiz.intro')));
  const close = h('div', { class: 'row stack' }, h('button', { 'data-t': 'wiz-close', onclick: back }, t('wiz.close')));
  if (w.step === 'boot') {
    return [head, h('div', { class: 'card', 'data-t': 'wiz-boot' }, h('h3', { class: 'sub' }, t('wiz.bootTitle')), h('p', {}, t('wiz.bootHelp')),
      h('p', { class: 'big' }, h('b', { 'data-kind': 'wizpin', 'data-t': 'wiz-pin' }, t('wiz.noPin'))),
      h('div', { class: 'row stack' },
        h('button', { class: 'primary', 'data-t': 'wiz-use-boot', onclick: () => { if (S.lastHot < 0) { say(t('wiz.noPin'), 'err', 3000); return; } c.boot = gpio(S.lastHot); c.board = 0; freeReserved(); markDirty(); go('led'); } }, t('wiz.useBoot')),
        h('button', { 'data-t': 'wiz-no-boot', onclick: () => { c.boot = 255; c.board = 0; markDirty(); go('led'); } }, t('wiz.noBoot')),
        h('button', { 'data-t': 'wiz-skip', onclick: () => go('led') }, t('wiz.skip')))), close];
  }
  const opts = wizPins();
  if (!w.pin || !opts.some(([g]) => g === w.pin)) w.pin = opts.length ? opts[0][0] : 0;
  const nextPin = () => { const k = opts.findIndex(([g]) => g === w.pin); w.pin = opts[(k + 1) % opts.length][0]; w.ws = null; wizardStop(); render(); };
  const pinPick = field(t('wiz.ledPin'), sel(opts, w.pin, (v) => { w.pin = +v; w.ws = null; wizardStop(); render(); }, { 'data-t': 'wiz-led-pin' }));
  if (w.step === 'led') {
    return [head, h('div', { class: 'card', 'data-t': 'wiz-led' }, h('h3', { class: 'sub' }, t('wiz.ledTitle')), h('p', {}, t('wiz.ledHelp')), pinPick,
      h('div', { class: 'row stack' },
        h('button', { class: 'primary', 'data-t': 'wiz-blink', onclick: () => { wizardStop(); w.run = true; wizardBlink(w.pin); render(); } }, w.run ? t('wiz.blinking') : t('wiz.blink')),
        h('button', { 'data-t': 'wiz-high', onclick: () => { wizardStop(); c.led = { ...c.led, type: LED.GPIO, gpio: w.pin, low: false }; c.board = 0; freeReserved(); markDirty(); go('done'); } }, t('wiz.ansHigh')),
        h('button', { 'data-t': 'wiz-low', onclick: () => { wizardStop(); c.led = { ...c.led, type: LED.GPIO, gpio: w.pin, low: true }; c.board = 0; freeReserved(); markDirty(); go('done'); } }, t('wiz.ansLow')),
        h('button', { 'data-t': 'wiz-nothing', onclick: nextPin }, t('wiz.ansNothing')),
        h('button', { 'data-t': 'wiz-rgb', onclick: () => go('rgb') }, t('wiz.ansRgb')),
        h('button', { 'data-t': 'wiz-skip', onclick: () => go('done') }, t('wiz.skip')))), close];
  }
  if (w.step === 'rgb') {
    const colors = [['r', t('wiz.red')], ['g', t('wiz.green')], ['b', t('wiz.blue')]];
    w.ws = w.ws || { seenR: null, seenG: null };
    const both = w.ws.seenR && w.ws.seenG && w.ws.seenR !== w.ws.seenG;
    const order = both ? (() => { const x1 = w.ws.seenR.toUpperCase(), x0 = w.ws.seenG.toUpperCase(), x2 = 'RGB'.split('').find((k) => k !== x0 && k !== x1); return COLOR_ORDERS.indexOf(x0 + x1 + x2); })() : -1;
    return [head, h('div', { class: 'card', 'data-t': 'wiz-rgbcard' }, h('h3', { class: 'sub' }, t('wiz.rgbTitle')), h('p', {}, t('wiz.rgbHelp')), pinPick,
      h('div', { class: 'row stack' }, h('button', { 'data-t': 'wiz-show-r', onclick: () => wizardColor(w.pin, 'r') }, t('wiz.showFirst'))),
      field(t('wiz.seenFirst'), seg(colors, w.ws.seenR, (v) => { w.ws.seenR = v; render(); }, 'wiz-seen-r')),
      h('div', { class: 'row stack' }, h('button', { 'data-t': 'wiz-show-g', onclick: () => wizardColor(w.pin, 'g') }, t('wiz.showSecond'))),
      field(t('wiz.seenSecond'), seg(colors, w.ws.seenG, (v) => { w.ws.seenG = v; render(); }, 'wiz-seen-g')),
      w.ws.seenR && w.ws.seenG && !both ? h('p', { class: 'bad small' }, t('wiz.rgbSame')) : '',
      h('div', { class: 'row stack' },
        h('button', { class: 'primary', 'data-t': 'wiz-rgb-use', disabled: order < 0, onclick: () => { c.led = { type: LED.WS2812, gpio: w.pin, low: false, order }; c.board = 0; freeReserved(); markDirty(); go('done'); } }, t('wiz.rgbUse', { order: order >= 0 ? COLOR_ORDERS[order] : '?' })),
        h('button', { 'data-t': 'wiz-nothing', onclick: nextPin }, t('wiz.ansNothing')),
        h('button', { 'data-t': 'wiz-back', onclick: () => go('led') }, t('wiz.back')))), close];
  }
  return [head, h('div', { class: 'card', 'data-t': 'wiz-done' }, h('h3', { class: 'sub' }, t('wiz.doneTitle')),
    h('p', { 'data-t': 'wiz-result' }, c.boot === 255 ? t('hw.noBoot') : t('hw.boot', { gpio: p2(c.boot) }), ' · ', ledText(c)), h('p', { class: 'small mute' }, t('wiz.doneHelp')),
    h('div', { class: 'row stack' }, h('button', { class: 'primary', 'data-t': 'wiz-finish', onclick: back }, t('wiz.finish')), h('button', { 'data-t': 'wiz-again', onclick: () => go('boot') }, t('wiz.again'))))];
}

function viewPins() {
  const c = S.cfg;
  const roles = [[0, t('role.unused')], [1, t('role.button')], [2, t('role.encoder')], [4, t('role.analog')], [7, t('role.switch')]];
  const strip = h('div', { id: 'strip', 'data-t': 'strip' }, c.pins.map((q, i) => !visible(i) ? null : h('button', { 'data-pin': i, 'data-kind': 'chip', 'aria-label': pinTitle(i),
    onclick: () => { const e = document.querySelector(`.pin[data-gpio="${gpio(i)}"]`); if (e) e.scrollIntoView({ block: 'center' }); } }, p2(gpio(i)))));
  const rows = c.pins.map((q, i) => {
    if (!visible(i)) return null;
    const adc = adcOf(i), isB = q.role === ROLE.ENC_B, isM = q.role === ROLE.MROW || q.role === ROLE.MCOL, f = flags(i), used = !isB && !isM && q.role !== ROLE.UNUSED;
    const tags = [adc >= 0 ? 'ADC' : null, f & PINF.STRAP ? 'strap' : null, f & PINF.INPUT_ONLY ? 'in only' : null, f & PINF.RISKY ? 'risky' : null, !onBoard(i) ? '?' : null].filter(Boolean).map((x) => h('span', { class: 'tag' }, x));
    const roleCell = isM ? h('span', { class: 'mute grow', 'data-t': 'pin-matrix' }, q.role === ROLE.MROW ? t('pin.mxRow', { n: q.peer + 1 }) : t('pin.mxCol', { n: q.peer + 1 }))
      : isB ? h('span', { class: 'mute grow' }, t('pin.encoderB', { gpio: p2(gpio(q.peer)) }))
      : sel(roles.filter(([r]) => r !== 4 || adc >= 0), q.role, (v) => { setRole(i, +v); render(); }, { 'data-t': 'role', 'aria-label': t('pin.role'), class: 'grow' });
    return h('div', { class: 'pin', 'data-t': 'pin-row', 'data-gpio': gpio(i), 'data-pin': i, 'data-kind': 'row' },
      h('div', { class: 'head' }, h('span', { class: 'dot', 'data-pin': i, 'data-kind': 'dot' }), h('b', { class: 'num' }, p2(gpio(i))), q.name ? h('span', { class: 'name' }, q.name) : '', tags,
        adc >= 0 ? h('span', { class: 'tools' }, h('span', { class: 'meter', 'data-pin': i, 'data-kind': 'adc' }, h('i')), h('span', { class: 'raw small mute', 'data-pin': i, 'data-kind': 'raw' }, '')) : ''),
      h('div', { class: 'head2' }, roleCell),
      used ? pinBody(i) : '');
  });
  return [h('div', { class: 'card' }, h('p', { class: 'small mute', style: 'margin:0 0 .5rem' }, t('pins.intro')),
    field(t('pins.probePull'), sel([[1, t('pull.up')], [2, t('pull.down')]], $('pull').value, (v) => { $('pull').value = v; S.dev.monitor(true, +v).catch(() => {}); }, { 'data-t': 'probe-pull' })),
    h('p', { class: 'small mute', style: 'margin:0' }, t('pins.probeHelp')),
    h('h2', { style: 'margin:.75rem 0 .25rem' }, t('pins.gpio')), strip), ...rows.filter(Boolean)];
}
function pinBody(i) {
  const c = S.cfg, q = c.pins[i], b = [];
  b.push(field(t('pin.name'), h('input', { type: 'text', maxlength: 8, value: q.name, 'data-t': 'pin-name', oninput: (e) => { q.name = e.target.value.replace(/[^\x20-\x7e]/g, ''); markDirty(); } })));
  if (q.role === ROLE.BUTTON || q.role === ROLE.SWITCH) {
    const w = wiringOf(q), opts = [['gnd', t('wiring.gnd')], ['vcc', t('wiring.vcc')], ['extlow', t('wiring.extlow')], ['exthigh', t('wiring.exthigh')]].filter(([k]) => !noPull(i) || k.startsWith('ext'));
    if (w === 'custom') opts.push(['custom', t('wiring.custom')]);
    b.push(field(t('pin.wiring'), sel(opts, w, (v) => { if (v !== 'custom') { setWiring(q, v); markDirty(); } }, { 'data-t': 'pin-wiring' })));
    b.push(field(t('pin.debounce'), stepper(q.debounce, 0, 50, (v) => { q.debounce = v; markDirty(); }, 'debounce', 'ms')));
  }
  if (q.role === ROLE.SWITCH) {   // which layer this position selects; picking one another position has swaps them
    b.push(field(t('pin.selects'), sel([1, 2, 3].map((l) => [l, layerName(l)]), q.peer, (v) => { const o = c.pins.find((x, k) => k !== i && x.role === ROLE.SWITCH && x.peer === +v); if (o) o.peer = q.peer; q.peer = +v; markDirty(); render(); }, { 'data-t': 'switch-layer' })));
    b.push(h('p', { class: 'small mute', style: 'margin:0' }, t('pin.switchHelp')));
  }
  if (q.role === ROLE.ENC_A) {
    b.push(field(t('pin.pull'), sel([[1, t('pull.up')], [2, t('pull.down')], [0, t('pull.none')]].filter(([v]) => !noPull(i) || v === 0), q.pull, (v) => { q.pull = +v; c.pins[q.peer].pull = +v; markDirty(); }, { 'data-t': 'pin-pull' })));
    b.push(h('div', { class: 'row' }, chipCheck(t('pin.reverse'), q.invert, (v) => { q.invert = v ? 1 : 0; markDirty(); }, 'pin-invert')));
  }
  if (q.role === ROLE.ANALOG) b.push(h('div', { class: 'row' }, chipCheck(t('pin.flip'), q.invert, (v) => { q.invert = v ? 1 : 0; markDirty(); }, 'pin-invert')));
  if (q.role === ROLE.ENC_A) {
    const cand = c.pins.map((x, k) => [k, 'GPIO' + p2(gpio(k))]).filter(([k]) => k !== i && selectable(k) && (c.pins[k].role === ROLE.UNUSED || k === q.peer));
    b.push(field(t('pin.bPin'), sel(cand, q.peer, (v) => { const old = q.peer; c.pins[old].role = ROLE.UNUSED; c.pins[old].peer = 0; pairEncoder(i, +v); tidy(); render(); }, { 'data-t': 'enc-b' })));
    b.push(field(t('pin.detent'), sel([[1, '1'], [2, '2'], [4, '4']], q.detent, (v) => { q.detent = +v; markDirty(); }, { 'data-t': 'enc-detent' })));
  }
  if (q.role === ROLE.ANALOG) b.push(analogBody(i));
  return h('div', { class: 'body' }, b);
}
// A press-type action for one stick direction (keys, mouse buttons, media keys, gamepad buttons).
const MINI = [ACT.NONE, ACT.KEY, ACT.MOUSE, ACT.CONSUMER, ACT.GP_BTN, ACT.GP_HAT];
function miniAction(label, a, id) {
  const set = (type, param) => { a.type = type; a.param = param & 0xFFFF; markDirty(); render(); };
  return h('div', { class: 'mini' }, field(label, sel(ACTION_TYPES.filter(([ty]) => MINI.includes(ty)).map(([ty, k]) => [ty, t('act.' + k)]), a.type, (v) => set(+v, defaults[+v] || 0), { 'data-t': 'analog-' + id + '-type' })), a.type ? paramFields(a, set) : '');
}
function analogBody(i) {
  const a = S.cfg.analog[i], b = S.cfg.analog2[i], rateText = () => (a.target <= TARGET.MOUSE_Y ? t('analog.rateMouse', { n: b.rate }) : t('analog.rateWheel', { n: b.rate })), live = () => (S.live ? S.live.adc[adcOf(i)] : 0);
  const calib = (key, label) => [h('span', { class: 'small' }, label), numInput(a[key], 0, 4095, (v) => { a[key] = v; markDirty(); }, 'cal-' + key),
    h('button', { 'data-t': 'use-' + key, onclick: () => { a[key] = live(); render(); } }, t('analog.useLive'))];
  return h('div', {},
    field(t('analog.drives'), sel([[TARGET.NONE, t('analog.nothing')], [TARGET.GP_AXIS, t('analog.gpAxis')], [TARGET.MOUSE_X, t('analog.mouseX')], [TARGET.MOUSE_Y, t('analog.mouseY')], [TARGET.WHEEL, t('analog.wheel')], [TARGET.HWHEEL, t('analog.hwheel')], [TARGET.KEYS, t('analog.keys')]], a.target, (v) => { a.target = +v; markDirty(); render(); }, { 'data-t': 'analog-target' }),
      a.target === TARGET.GP_AXIS ? sel(AXES.map((n, k) => [k, t('axis.' + n)]), a.axis, (v) => { a.axis = +v; markDirty(); }, { 'data-t': 'analog-axis' }) : ''),
    a.target >= TARGET.MOUSE_X && a.target <= TARGET.HWHEEL ? [
      field(rateText(), h('input', { type: 'range', min: 10, max: a.target <= TARGET.MOUSE_Y ? 2000 : 60, step: 10, value: b.rate, 'data-t': 'analog-rate', oninput: (e) => { b.rate = +e.target.value; markDirty(); e.target.closest('.row').querySelector('label').textContent = rateText(); } })),
      field(t('analog.curve'), seg([[0, t('analog.linear')], [1, t('analog.soft')]], b.curve, (v) => { b.curve = v; markDirty(); render(); }, 'analog-curve'))] : '',
    a.target === TARGET.KEYS ? [miniAction(t('analog.negKey'), b.neg, 'neg'), miniAction(t('analog.posKey'), b.pos, 'pos')] : '',
    h('div', { class: 'row small mute' }, t('analog.liveRaw'), h('b', { class: 'raw', 'data-pin': i, 'data-kind': 'raw' }, '')),
    h('div', { class: 'calib' }, calib('min', t('analog.min')), calib('center', t('analog.center')), calib('max', t('analog.max')),
      h('span', { class: 'small' }, t('analog.dead')), numInput(a.dead, 0, 1000, (v) => { a.dead = v; markDirty(); }, 'cal-dead'), h('span')),
    h('p', { class: 'small mute' }, t('analog.help')));
}

// ----- layout -----
function viewLayout() {
  const L = S.cfg.layout, pins = S.cfg.pins;
  const mxb = buttonsOf(S.cfg).filter((b) => b >= NPINS);
  const placeable = pins.map((q, i) => i).filter((i) => pins[i].role !== ROLE.UNUSED && pins[i].role !== ROLE.ENC_B && pins[i].role !== ROLE.SWITCH && pins[i].role !== ROLE.MROW && pins[i].role !== ROLE.MCOL).concat(mxb);
  const placed = (i) => L.pos[i][0] !== 0xFF;
  const at = (c, r) => placeable.find((i) => L.pos[i][0] === c && L.pos[i][1] === r);
  const resize = (cols, rows) => {
    let moved = 0; L.cols = cols; L.rows = rows;
    for (let i = 0; i < NBTN; i++) if (placed(i) && (L.pos[i][0] >= cols || L.pos[i][1] >= rows)) { L.pos[i] = [0xFF, 0xFF]; moved++; }
    if (moved) say(t('layout.movedBack', { n: moved }), 'ok');
    render();
  };
  const auto = () => {
    const cols = L.cols || 3, rows = Math.max(L.rows, Math.ceil(placeable.length / cols));
    L.cols = cols; L.rows = rows;
    placeable.forEach((i) => { L.pos[i] = [0xFF, 0xFF]; });
    placeable.forEach((i, k) => { L.pos[i] = [k % cols, Math.floor(k / cols)]; });
    S.pick = null; render();
  };
  const cell = (c, r) => {
    const here = at(c, r);
    if (here !== undefined) return h('button', { class: 'cell used' + (S.pick === here ? ' sel' : ''), 'data-t': 'layout-cell', 'data-pin': here, 'data-kind': 'cell',
      onclick: () => { if (S.pick !== null && S.pick !== here && placed(S.pick)) { const a = L.pos[S.pick], b = L.pos[here]; L.pos[S.pick] = b.slice(); L.pos[here] = a.slice(); S.pick = null; } else S.pick = S.pick === here ? null : here; render(); } },
      h('small', {}, here >= NPINS ? mxKeyName(here) : 'GPIO' + p2(gpio(here))), h('b', {}, here >= NPINS ? '' : pins[here].name || ''));
    return h('button', { class: 'cell empty' + (S.pick !== null ? ' target' : ''), 'data-t': 'layout-empty', 'aria-label': t('layout.emptyCell', { c: c + 1, r: r + 1 }),
      onclick: () => { if (S.pick !== null) { L.pos[S.pick] = [c, r]; S.pick = null; render(); } } }, '');
  };
  const cells = [];
  for (let r = 0; r < L.rows; r++) for (let c = 0; c < L.cols; c++) cells.push(cell(c, r));
  const unplaced = placeable.filter((i) => !placed(i) && i < NPINS), mxUnplaced = mxb.filter((b) => !placed(b));
  const [nr, nc] = mxSizeOf(S.cfg);
  const placeMatrix = () => {   // the matrix as one block, in its own shape, at the first free spot (the grid grows if it must)
    for (const b of mxb) L.pos[b] = [0xFF, 0xFF];
    const taken = (c0, r) => placeable.some((i) => i < NPINS && L.pos[i][0] === c0 && L.pos[i][1] === r);
    const clash = (r0) => { for (let r = 0; r < nr; r++) for (let k = 0; k < nc; k++) if (taken(k, r0 + r)) return true; return false; };
    let r0 = 0; while (clash(r0)) r0++;
    L.cols = Math.max(L.cols, nc, 1); L.rows = Math.max(L.rows, r0 + nr);
    for (let r = 0; r < nr; r++) for (let k = 0; k < nc; k++) L.pos[NPINS + r * 8 + k] = [k, r0 + r];
    S.pick = null; render();
  };
  return [h('div', { class: 'card' },
    h('p', { class: 'small mute', style: 'margin:0 0 .5rem' }, t('layout.intro')),
    field(t('layout.columns'), stepper(L.cols, 0, 16, (v) => resize(v, L.rows), 'cols')),
    field(t('layout.rows'), stepper(L.rows, 0, 24, (v) => resize(L.cols, v), 'rows')),
    h('div', { class: 'row stack' }, h('button', { 'data-t': 'autofill', onclick: auto }, t('layout.autofill')),
      h('button', { 'data-t': 'layout-clear', onclick: () => { L.cols = 0; L.rows = 0; for (let i = 0; i < NBTN; i++) L.pos[i] = [0xFF, 0xFF]; S.pick = null; render(); } }, t('layout.clear')))),
  h('div', { class: 'card' },
    !placeable.length ? h('p', { class: 'mute' }, t('layout.needRoles')) : '',
    mxb.length ? h('div', { class: 'row', 'data-t': 'mx-place' }, h('span', { class: 'small grow' }, mxUnplaced.length ? t('layout.mxLeft', { n: mxUnplaced.length }) : t('layout.mxPlaced')), h('button', { 'data-t': 'mx-place-btn', onclick: placeMatrix }, t('layout.mxPlace'))) : '',
    L.cols && L.rows && unplaced.length ? [h('p', { class: 'small', style: 'margin:0 0 .3rem' }, t('layout.notPlaced')), h('div', { class: 'chips tray', 'data-t': 'tray' }, unplaced.map((i) =>
      h('button', { class: 'chipbtn' + (S.pick === i ? ' sel' : ''), 'data-t': 'tray-chip', onclick: () => { S.pick = S.pick === i ? null : i; render(); } }, pinTitle(i))))] : '',
    L.cols && L.rows ? [h('p', { class: 'small mute', style: 'margin:0 0 .4rem' }, S.pick !== null ? t('layout.tapCell') : t('layout.tapPin')),
      S.pick !== null && placed(S.pick) ? h('p', {}, h('button', { 'data-t': 'unplace', onclick: () => { L.pos[S.pick] = [0xFF, 0xFF]; S.pick = null; render(); } }, t('layout.unplace'))) : '',
      h('div', { class: 'gridwrap', 'data-keep': 'layout' }, h('div', { class: 'grid', style: `grid-template-columns:repeat(${L.cols},minmax(52px,1fr))` }, cells))]
      : h('p', { class: 'mute' }, t('layout.noGrid')))];
}

// ----- keys -----
function sourceOf(sel) { return sel.dir === 'cw' ? NPINS + sel.pin : sel.dir === 'ccw' ? 2 * NPINS + sel.pin : srcBtn(sel.pin); }
function viewKeys() {
  const c = S.cfg, L = c.layout, layer = S.layer;
  const act = (src) => c.keymap[layer][src];
  const usable = c.pins.map((q, i) => i).filter((i) => c.pins[i].role === ROLE.BUTTON || c.pins[i].role === ROLE.ENC_A).concat(buttonsOf(c).filter((b) => b >= NPINS));
  const cellFor = (pin) => {
    const q = c.pins[pin] || { name: '' }, enc = q.role === ROLE.ENC_A, selected = S.sel && S.sel.pin === pin;
    const isFn = pin === findFn(c);
    return h('button', { class: 'cell used' + (selected ? ' sel' : ''), 'data-t': 'key-cell', 'data-gpio': pin < NPINS ? gpio(pin) : 'mx' + (pin - NPINS), 'data-pin': pin, 'data-kind': 'cell',
      onclick: () => { S.sel = selected ? null : { pin, dir: enc ? 'cw' : null }; render(); const e = document.querySelector(`[data-t="key-cell"][data-pin="${pin}"]`); if (e && S.sel) e.scrollIntoView({ block: 'nearest', inline: 'nearest' }); } },
      h('small', {}, pin >= NPINS ? mxKeyName(pin) : 'GPIO' + p2(gpio(pin)) + (q.name ? ' ' + q.name : '')),
      enc ? [h('b', {}, '↻ ' + actionLabel(act(NPINS + pin))), h('b', {}, '↺ ' + actionLabel(act(2 * NPINS + pin)))] : h('b', {}, isFn ? 'Fn' : actionLabel(act(srcBtn(pin)))));
  };
  let board;
  const placedPins = usable.filter((i) => L.pos[i][0] !== 0xFF);
  if (L.cols && L.rows && placedPins.length) {
    const cells = [];
    for (let r = 0; r < L.rows; r++) for (let col = 0; col < L.cols; col++) {
      const pin = usable.find((i) => L.pos[i][0] === col && L.pos[i][1] === r);
      cells.push(pin !== undefined ? cellFor(pin) : h('div', { class: 'cell' }));
    }
    const rest = usable.filter((i) => L.pos[i][0] === 0xFF);
    board = [h('div', { class: 'gridwrap', 'data-keep': 'keys' }, h('div', { class: 'grid', style: `grid-template-columns:repeat(${L.cols},minmax(64px,1fr))` }, cells)),
      rest.length ? [h('p', { class: 'small mute' }, t('keys.notOnLayout')), h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fill,minmax(110px,1fr))' }, rest.map(cellFor))] : ''];
  } else board = usable.length ? h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fill,minmax(110px,1fr))' }, usable.map(cellFor)) : h('p', { class: 'mute' }, t('keys.needRoles'));
  const fn = findFn(c), btns = buttonsOf(c);
  if (S.layer === FN_PLANE && fn < 0) S.layer = 0;
  const setFn = (v) => { enforceFn(c, -1); if (v >= 0) enforceFn(c, v); S.sel = null; render(); };
  const planes = [0, 1, 2, 3].concat(fn >= 0 ? [FN_PLANE] : []), others = planes.filter((l) => l !== S.layer);
  let copyFrom = others[0];
  const layerSeg = seg(planes.map((l) => [l, l === FN_PLANE ? 'Fn' : 'ABCD'[l]]), S.layer, (v) => { S.layer = v; S.sel = null; render(); }, 'layer');
  layerSeg.querySelectorAll('button').forEach((b, i) => { b.dataset.layerbtn = planes[i]; });
  const out = [
    c.oneKey ? h('div', { class: 'card', 'data-t': 'fn-off' }, h('p', { class: 'small mute', style: 'margin:0' }, t('keys.fnOff'))) : h('div', { class: 'card' },
      field(t('keys.fnKey'), sel([[-1, t('keys.fnNone')], ...btns.map((i) => [i, pinTitle(i)])], fn, (v) => setFn(+v), { 'data-t': 'fn-pin' })),
      h('p', { class: 'small mute', style: 'margin:0' }, t('keys.fnHelp'))),
    layerSeg,
    S.layer === FN_PLANE ? h('p', { class: 'small mute' }, t('keys.fnPlaneHelp')) : '',
    h('div', { class: 'card', style: 'margin-top:.75rem' }, board,
      h('details', {}, h('summary', {}, t('keys.howLayers')), h('p', { class: 'small mute' }, t('keys.layerHelp')),
        h('div', { class: 'row' }, h('label', { class: 'lab' }, t('keys.copyFrom')), sel(others.map((l) => [l, layerName(l)]), copyFrom, (v) => { copyFrom = +v; }, { 'data-t': 'copy-from' }),
          h('button', { 'data-t': 'copy', onclick: () => { c.keymap[S.layer] = clone(c.keymap[copyFrom]); c.hold[S.layer] = clone(c.hold[copyFrom]); enforceFn(c, fn); S.sel = null; render(); say(t('keys.copied', { from: layerName(copyFrom), to: layerName(S.layer) }), 'ok', 2500); } }, t('keys.copy'))),
        h('div', { class: 'row stack' }, h('button', { class: 'danger', 'data-t': 'clear-layer', onclick: () => { c.keymap[S.layer] = c.keymap[S.layer].map(NONE); c.hold[S.layer] = c.hold[S.layer].map(NONE); enforceFn(c, fn); S.sel = null; render(); } }, t('keys.clear'))))),
  ];
  if (S.sel) out.push(editor());
  return out;
}
function paramFields(a, set) {
  const c = S.cfg, p = a.param, s8 = ((p & 0xFF) << 24) >> 24, body = [];
  if (a.type === ACT.KEY) {
    const mods = (p >> 8) & 0xFF, keyOpts = [[0, t('key.modsOnly')]];
    const groups = {}; for (const [u, l] of KEYS) (groups[keyGroup(u)] = groups[keyGroup(u)] || []).push([u, l]);
    for (const g of ['letters', 'digits', 'basic', 'function', 'nav', 'keypad', 'modifiers']) keyOpts.push({ group: t('keygroup.' + g), items: groups[g] || [] });
    body.push(field(t('key.key'), sel(keyOpts, p & 0xFF, (v) => set(ACT.KEY, (mods << 8) | +v), { 'data-t': 'act-param' })));
    body.push(h('div', { class: 'row' }, h('label', { class: 'lab' }, t('key.modsLeft')), h('div', { class: 'chips' }, MODS.map(([bit, name]) => chipCheck(name, mods & bit, (on) => set(ACT.KEY, ((on ? mods | bit : mods & ~bit) << 8) | (p & 0xFF)), 'mod-' + name)))));
    body.push(h('div', { class: 'row' }, h('label', { class: 'lab' }, t('key.modsRight')), h('div', { class: 'chips' }, MODS.map(([bit, name]) => chipCheck(name, mods & (bit << 4), (on) => set(ACT.KEY, ((on ? mods | (bit << 4) : mods & ~(bit << 4)) << 8) | (p & 0xFF)), 'rmod-' + name)))));
  } else if (a.type === ACT.MOUSE) {
    body.push(h('div', { class: 'row' }, h('label', { class: 'lab' }, t('mouse.buttons')), h('div', { class: 'chips' }, MOUSE_BTNS.map(([id], i) => chipCheck(t('mbtn.' + id), (p >> i) & 1, (on) => set(ACT.MOUSE, ((p & ~(1 << i)) | (on ? 1 << i : 0)) || 1), 'mbtn-' + id)))));
  } else if (a.type === ACT.WHEEL || a.type === ACT.HWHEEL) {
    const vert = a.type === ACT.WHEEL, mag = Math.abs(s8) || 1, neg = s8 < 0;
    body.push(field(t('wheel.direction'), seg(vert ? [[1, t('wheel.up')], [-1, t('wheel.down')]] : [[1, t('wheel.right')], [-1, t('wheel.left')]], neg ? -1 : 1, (d) => set(a.type, d * mag), 'wheel-dir')));
    body.push(field(t('wheel.steps'), stepper(mag, 1, 10, (v) => { a.param = ((neg ? -v : v)) & 0xFFFF; markDirty(); }, 'wheel-steps')));
  } else if (a.type === ACT.CONSUMER) {
    const opts = CONSUMER.map(([u, id]) => [u, t('cons.' + id)]); if (!CONSUMER.some((x) => x[0] === p)) opts.push([p || 1, t('cons.custom', { hex: (p || 1).toString(16) })]);
    body.push(field(t('cons.function'), sel(opts, p || 0xE9, (v) => set(ACT.CONSUMER, +v), { 'data-t': 'act-param' })));
  } else if (a.type === ACT.GP_BTN) {
    const xb = c.gamepadMode === 1, opts = Array.from({ length: xb ? 11 : 32 }, (_, i) => [i + 1, xb ? `${i + 1} · ${XBOX_BUTTONS[i]}` : String(i + 1)]);
    body.push(field(t('gp.button'), sel(opts, p || 1, (v) => set(ACT.GP_BTN, +v), { 'data-t': 'act-param' })));
  } else if (a.type === ACT.GP_HAT) {
    body.push(h('div', { class: 'row' }, h('label', { class: 'lab' }, t('gp.directions')), h('div', { class: 'chips' }, HAT.map(([bit, n]) => chipCheck(n, p & bit, (on) => set(ACT.GP_HAT, ((p & ~bit) | (on ? bit : 0)) || 1), 'hat-' + bit)))));
  } else if (a.type === ACT.GP_AXIS) {
    const mag = Math.abs(s8) || 127;
    body.push(field(t('gp.axis'), sel(AXES.map((n, k) => [k, t('axis.' + n)]), p >> 8, (v) => set(ACT.GP_AXIS, (+v << 8) | (p & 0xFF) || 127), { 'data-t': 'act-param' })));
    body.push(field(t('gp.direction'), seg([[1, '+'], [-1, '−']], s8 < 0 ? -1 : 1, (d) => set(ACT.GP_AXIS, ((p >> 8) << 8) | ((d * mag) & 0xFF)), 'axis-dir')));
    body.push(field(t('gp.deflection', { n: mag }), h('input', { type: 'range', min: 1, max: 127, value: mag, 'data-t': 'axis-range', oninput: (e) => { a.param = (((p >> 8) << 8) | (((s8 < 0 ? -1 : 1) * +e.target.value) & 0xFF)) & 0xFFFF; markDirty(); } })));
  } else if (a.type === ACT.LAYER_GO) {
    body.push(field(t('layer.which'), sel([0, 1, 2, 3].map((l) => [l, layerName(l)]), p & 3, (v) => set(ACT.LAYER_GO, +v), { 'data-t': 'act-param' })));
  } else if (a.type === ACT.HOST) {
    body.push(field(t('host.which'), seg([[0, '1'], [1, '2'], [2, '3']], p & 3, (v) => set(ACT.HOST, v), 'host-slot')));
    body.push(h('p', { class: 'small mute', style: 'margin:0' }, t('host.help')));
  } else if (a.type === ACT.TYPE_TEXT) {
    const slot = p & 1;
    body.push(field(t('text.slot'), seg([[0, '1'], [1, '2']], slot, (v) => set(ACT.TYPE_TEXT, +v), 'text-slot')));
    body.push(field(t('text.text'), h('textarea', { rows: 3, maxlength: 127, spellcheck: false, autocapitalize: 'off', autocomplete: 'off', 'data-t': 'text-input', oninput: (e) => { const v = e.target.value.replace(/[^\x20-\x7e]/g, ''); if (v !== e.target.value) e.target.value = v; c.text[slot] = v; markDirty(); } }, c.text[slot])));
    body.push(h('p', { class: 'small mute', style: 'margin:0' }, t('text.help')));
  } else if (a.type === ACT.IR) {
    const slot = p & 0xFF, rep = p >> 8, list = S.ir && S.ir.list, known = [0, 12, 20, 50];
    const opts = Array.from({ length: NIR }, (_, k) => [k, String(k + 1) + (list && list[k] && list[k].n ? ' · ' + list[k].name : '')]);
    body.push(field(t('ir.slot'), sel(opts, slot, (v) => set(ACT.IR, (rep << 8) | +v), { 'data-t': 'act-param' })));
    if (list && !(list[slot] && list[slot].n)) body.push(h('p', { class: 'small bad', 'data-t': 'ir-slot-empty' }, t('ir.slotEmpty')));
    body.push(field(t('ir.repeat'), sel([[0, t('ir.once')], ...known.slice(1).map((v) => [v, t('ir.every', { ms: v * 10 })]), ...(known.includes(rep) ? [] : [[rep, t('ir.every', { ms: rep * 10 })]])], rep, (v) => set(ACT.IR, (+v << 8) | slot), { 'data-t': 'ir-repeat' })));
    body.push(h('p', { class: 'small mute', style: 'margin:0' }, t('ir.repeatHelp')));
  } else if (a.type === ACT.LAYER_STEP) {
    body.push(field(t('layer.which'), sel([[0, t('step.prev')], [1, t('step.next')]], p & 1, (v) => set(ACT.LAYER_STEP, +v), { 'data-t': 'act-param' })));
  }
  return body;
}
function editor() {
  const c = S.cfg, sel0 = S.sel, q = c.pins[sel0.pin] || { role: -1 }, enc = q.role === ROLE.ENC_A, src = sourceOf(sel0);
  const a = c.keymap[S.layer][src], set = (type, param) => {
    a.type = type; a.param = param & 0xFFFF; render(); };
  if (sel0.pin === findFn(c)) return h('div', { class: 'sheet', 'data-t': 'editor' }, h('div', { class: 'sh' }, h('b', {}, pinTitle(sel0.pin)), h('button', { 'data-t': 'editor-close', 'aria-label': t('msg.close'), onclick: () => { S.sel = null; render(); } }, '✕')), h('p', {}, t('keys.isFn')));
  const body = paramFields(a, set);
  const typeSel = sel(ACTION_TYPES.filter(([ty]) => actionOffered(ty)).map(([ty, id]) => [ty, t('act.' + id)]), a.type, (v) => set(+v, defaults[+v] || 0), { 'data-t': 'act-type' });
  return h('div', { class: 'sheet', 'data-t': 'editor' },
    h('div', { class: 'sh' }, h('b', {}, t('keys.editing', { pin: pinTitle(sel0.pin), layer: layerName(S.layer) })), h('button', { 'data-t': 'editor-close', 'aria-label': t('msg.close'), onclick: () => { S.sel = null; render(); } }, '✕')),
    enc ? seg([['cw', '↻ ' + t('keys.cw')], ['ccw', '↺ ' + t('keys.ccw')]], sel0.dir, (d) => { S.sel = { pin: sel0.pin, dir: d }; render(); }, 'dir') : '',
    field(t('keys.action'), typeSel), body, holdSection(sel0, src, enc));
}

// Long press: a button can do something else when held for a while (threshold per pin). Encoder turns have no long press.
function holdSection(sel0, src, enc) {
  const c = S.cfg, pin = sel0.pin;
  if (enc) return '';
  const hd = c.hold[S.layer][pin], set = (type, param) => { hd.type = type; hd.param = param & 0xFFFF; render(); };
  const types = ACTION_TYPES.filter(([ty]) => actionOffered(ty));
  if (S.layer !== FN_PLANE && !S.cfg.oneKey) types.splice(1, 0, [ACT.FN, 'fn']);
  const typeSel = sel(types.map(([ty, id]) => [ty, t('act.' + id)]), hd.type, (v) => set(+v, defaults[+v] || 0), { 'data-t': 'hold-type' });
  const out = [h('h3', { class: 'sub' }, t('hold.title')), h('p', { class: 'small mute', style: 'margin:0' }, t('hold.help')), field(t('hold.action'), typeSel)];
  if (hd.type !== ACT.NONE) {
    out.push(...paramFields(hd, set));
    out.push(field(t('hold.time', { ms: c.holdMs[pin] * 10 }), h('input', { type: 'range', min: 5, max: 100, step: 1, value: c.holdMs[pin], 'data-t': 'hold-time', oninput: (e) => { c.holdMs[pin] = +e.target.value; markDirty(); e.target.closest('.row').querySelector('label').textContent = t('hold.time', { ms: c.holdMs[pin] * 10 }); } })));
  }
  return out;
}
const actionOffered = (ty) => ((ty !== ACT.TYPE_TEXT && ty !== ACT.HOST) || S.layer === FN_PLANE) && (ty !== ACT.IR || S.cfg.irTx !== 255) && (ty !== ACT.FN || !S.cfg.oneKey);   // text and host only in the Fn plane; IR needs a transmit pin
const defaults = { [ACT.IR]: 0, [ACT.KEY]: 0x04, [ACT.MOUSE]: 1, [ACT.WHEEL]: 1, [ACT.HWHEEL]: 1, [ACT.CONSUMER]: 0xE9, [ACT.GP_BTN]: 1, [ACT.GP_HAT]: 1, [ACT.GP_AXIS]: (4 << 8) | 127, [ACT.LAYER_GO]: 1, [ACT.LAYER_STEP]: 1, [ACT.TYPE_TEXT]: 0, [ACT.HOST]: 1, [ACT.FN]: 0 };

// ----- infrared: the two pins (Hardware tab) and the signals (Infrared tab) -----
// The pins: a transmit pin drives the infrared LED (usually through a transistor); a receiver on the other pin is only used to learn signals.
// Circuit sketches: the same in every language (parts and pin names are not translated).
const IR_WIRING = `short range
 pin --[100R]--|>|-- GND   (IR LED)

longer range
 3.3V --[47R]--|>|--+
                    C
 pin --[1k]---------B  NPN
              |     E
            [10k]   |
              |     |
             GND---GND

receiver (VS1838B, dome to you)
 OUT   GND   VCC
  |     |     |
 pin   GND   3.3V

status LED
 pin --[330R..1k]--|>|-- GND`;
function irCard() {
  const c = S.cfg;
  const free = (noInput) => c.pins.map((q, i) => i).filter((i) => (c.pins[i].role === ROLE.UNUSED || gpio(i) === c.irTx || gpio(i) === c.irRx) && onBoard(i) && gpio(i) !== c.boot && !(c.led.type && gpio(i) === c.led.gpio) && !(noInput && noPull(i)));
  const opts = (noInput, other) => [[255, t('hw.none')], ...free(noInput).filter((i) => gpio(i) !== other).map((i) => [gpio(i), 'GPIO' + p2(gpio(i))])];
  const card = h('div', { class: 'card', 'data-t': 'ir-card' }, h('h2', {}, t('ir.hwTitle')), h('p', { class: 'small mute', style: 'margin:0' }, t('ir.hwHelp')));
  card.append(field(t('ir.txPin'), sel(opts(true, c.irRx), c.irTx, (v) => { c.irTx = +v; tidy(); markDirty(); render(); }, { 'data-t': 'hw-ir-tx' })),
    field(t('ir.rxPin'), sel(opts(false, c.irTx), c.irRx, (v) => { c.irRx = +v; tidy(); markDirty(); render(); }, { 'data-t': 'hw-ir-rx' })),
    h('p', { class: 'small mute', style: 'margin:0' }, t('ir.pinHelp')),
    h('details', { 'data-t': 'ir-wiring' }, h('summary', {}, t('ir.wiringTitle')),
      h('pre', { class: 'wiring small' }, IR_WIRING),
      h('p', { class: 'small mute' }, t('ir.wiringTx')), h('p', { class: 'small mute' }, t('ir.wiringOrig')),
      h('p', { class: 'small mute' }, t('ir.wiringRx')), h('p', { class: 'small mute' }, t('ir.wiringLed')),
      h('p', { class: 'small mute' }, t('ir.wiringPower'))));
  return card;
}

const IRS = () => S.ir || (S.ir = { list: null, busy: false, error: '', learn: { state: 'idle' }, timer: null });
function irStop() { const ir = S.ir; if (ir && ir.timer) { clearTimeout(ir.timer); ir.timer = null; } if (ir) ir.learn = { state: 'idle' }; }
async function loadIr() {
  if (!S.dev || !S.info || !S.info.nir) return;
  const ir = IRS(); if (ir.busy) return;
  ir.busy = true; ir.error = '';
  try {
    const list = [];
    for (let k = 0; k < S.info.nir; k++) { const m = await S.dev.irGet(k); list.push({ ...m, desc: m.n ? irDescribe(m.raw) : '' }); }
    ir.list = list;
  } catch (e) { ir.error = errText(e); }
  ir.busy = false; paintIr();
}
function paintIr() { const b = $('irbox'); if (b) b.replaceChildren(...irBody()); }   // the infrared tab repaints itself: no render() from the background
function viewIr() { if (S.dev && S.info.nir && !IRS().list && !IRS().busy) loadIr(); return [h('div', { id: 'irbox', 'data-t': 'ir-box' }, irBody())]; }

function irLearnCard() {
  const c = S.cfg, ir = IRS(), L = ir.learn, rxOk = !!S.saved && S.saved.irRx !== 255, txOk = !!S.saved && S.saved.irTx !== 255;
  const card = h('div', { class: 'card', 'data-t': 'ir-learn-card' }, h('h2', {}, t('ir.learnTitle')));
  if (L.state === 'wait') {
    card.append(h('p', { 'data-t': 'ir-listening' }, t('ir.listening')), h('div', { class: 'row stack' }, h('button', { 'data-t': 'ir-cancel', onclick: cancelLearn }, t('ir.cancel'))));
  } else if (L.state === 'got') {
    const used = (k) => ir.list && ir.list[k] && ir.list[k].n;
    card.append(h('p', { 'data-t': 'ir-got' }, t('ir.got', { n: L.raw.length, desc: L.desc })),
      field(t('ir.name'), h('input', { type: 'text', maxlength: 15, value: L.name, 'data-t': 'ir-name', oninput: (e) => { L.name = cleanIrName(e.target.value); } })),
      field(t('ir.saveTo'), sel(Array.from({ length: NIR }, (_, k) => [k, String(k + 1) + (used(k) ? ' · ' + ir.list[k].name : '')]), L.slot, (v) => { L.slot = +v; }, { 'data-t': 'ir-slot-pick' })),
      h('div', { class: 'row stack' }, h('button', { class: 'primary', 'data-t': 'ir-save', onclick: saveLearned }, t('ir.save')),
        txOk ? h('button', { 'data-t': 'ir-test-draft', onclick: () => S.dev.irSend(IR_DRAFT).then(() => say(t('ir.sent'), 'ok', 1500)).catch(sayErr) }, t('ir.test')) : '',
        h('button', { 'data-t': 'ir-discard', onclick: () => { ir.learn = { state: 'idle' }; paintIr(); } }, t('ir.discard'))));
  } else {
    if (L.state === 'gaveup') card.append(h('p', { class: 'small bad', 'data-t': 'ir-gaveup' }, t('ir.gaveUp')));
    card.append(h('p', { class: 'small mute', style: 'margin:0' }, t('ir.learnHelp')),
      h('div', { class: 'row stack' }, h('button', { class: 'primary', 'data-t': 'ir-learn', disabled: !rxOk || (c.irRx !== S.saved.irRx), onclick: startLearn }, t('ir.learn'))));
  }
  return card;
}
async function startLearn() {
  const ir = IRS();
  try { await S.dev.irLearn(true); } catch (e) { sayErr(e); return; }
  ir.learn = { state: 'wait' }; paintIr();
  const poll = async () => {
    ir.timer = null;
    if (!S.dev || ir.learn.state !== 'wait') return;
    try {
      const st = await S.dev.irPoll();
      if (st.state === 2) {
        const m = await S.dev.irGet(IR_DRAFT), list = ir.list || [], free = list.findIndex((x) => !x.n);
        const slot = free < 0 ? 0 : free;
        ir.learn = { state: 'got', raw: m.raw, desc: irDescribe(m.raw), slot, name: t('ir.defaultName', { n: slot + 1 }) };
        paintIr(); return;
      }
      if (st.state === 3 || st.state === 0) { ir.learn = { state: st.state === 3 ? 'gaveup' : 'idle' }; paintIr(); return; }
    } catch (e) { ir.learn = { state: 'idle' }; paintIr(); sayErr(e); return; }
    ir.timer = setTimeout(poll, 400);
  };
  ir.timer = setTimeout(poll, 400);
}
async function cancelLearn() { const ir = IRS(); if (ir.timer) { clearTimeout(ir.timer); ir.timer = null; } ir.learn = { state: 'idle' }; try { await S.dev.irLearn(false); } catch (e) { /* ignore */ } paintIr(); }
async function saveLearned() {
  const ir = IRS(), L = ir.learn, name = cleanIrName(L.name) || t('ir.defaultName', { n: L.slot + 1 });
  if (ir.list && ir.list[L.slot] && ir.list[L.slot].n && !confirm(t('ir.overwrite', { n: L.slot + 1, name: ir.list[L.slot].name }))) return;
  try {
    await S.dev.irSave(L.slot, name);
    if (ir.list) ir.list[L.slot] = { slot: L.slot, n: L.raw.length, carrier: 38, name, raw: L.raw, desc: L.desc };
    ir.learn = { state: 'idle' }; paintIr(); say(t('ir.saved', { n: L.slot + 1 }), 'ok', 2500);
  } catch (e) { sayErr(e); }
}
function irSlotsCard() {
  const ir = IRS(), txOk = !!S.saved && S.saved.irTx !== 255, card = h('div', { class: 'card', 'data-t': 'ir-slots' }, h('h2', {}, t('ir.slotsTitle')));
  if (ir.error) card.append(h('p', { class: 'small bad' }, ir.error));
  if (!ir.list) { card.append(h('p', { class: 'mute' }, t('ir.loading'))); return card; }
  for (const m of ir.list) {
    card.append(h('div', { class: 'row irslot', 'data-t': 'ir-slot', 'data-slot': m.slot },
      h('b', { class: 'num' }, String(m.slot + 1)),
      m.n ? h('span', { class: 'grow' }, h('span', {}, m.name), ' ', h('span', { class: 'small mute' }, `${m.desc} · ${m.carrier ? m.carrier + ' kHz' : t('ir.noCarrier')}`)) : h('span', { class: 'grow mute' }, t('ir.empty')),
      m.n && txOk ? h('button', { 'data-t': 'ir-send', onclick: () => S.dev.irSend(m.slot).then(() => say(t('ir.sent'), 'ok', 1500)).catch(sayErr) }, t('ir.send')) : '',
      m.n ? h('button', { class: 'danger', 'data-t': 'ir-del', onclick: async () => { try { await S.dev.irDelete(m.slot); ir.list[m.slot] = { slot: m.slot, n: 0, carrier: 0, name: '', raw: [], desc: '' }; paintIr(); } catch (e) { sayErr(e); } } }, t('ir.delete')) : ''));
  }
  return card;
}
function irFileCard() {
  const ir = IRS();
  return h('div', { class: 'card' }, h('h2', {}, t('ir.fileTitle')), h('p', { class: 'small mute', style: 'margin:0' }, t('ir.fileHelp')),
    h('div', { class: 'row stack' },
      h('button', { 'data-t': 'ir-export', disabled: !(ir.list && ir.list.some((m) => m.n)), onclick: () => { const blob = new Blob([makeIrFile(ir.list.filter((m) => m.n).map((m) => ({ name: m.name, carrier: m.carrier, raw: m.raw })))], { type: 'application/json' }); h('a', { href: URL.createObjectURL(blob), download: `tapdeck-ir-${S.cfg.name || 'board'}.json` }).click(); } }, t('ir.export')),
      h('button', { 'data-t': 'ir-import', disabled: !ir.list, onclick: () => $('irfile').click() }, t('ir.import'))));
}
function irBody() {
  const c = S.cfg, dirtyPins = !!S.saved && (c.irTx !== S.saved.irTx || c.irRx !== S.saved.irRx);
  return [h('div', { class: 'card' }, h('p', { class: 'small mute', style: 'margin:0' }, t('ir.intro')),
      c.irTx === 255 ? h('p', { class: 'small bad', 'data-t': 'ir-notx' }, t('ir.noTx')) : '',
      c.irRx === 255 ? h('p', { class: 'small mute', 'data-t': 'ir-norx' }, t('ir.noRx')) : '',
      dirtyPins ? h('p', { class: 'small bad', 'data-t': 'ir-unsaved' }, t('ir.saveFirst')) : ''),
    irLearnCard(), irSlotsCard(), irFileCard()];
}
// Signals from a file go into the first free slots, one after another (the board is written slot by slot).
async function importIrText(text) {
  const ir = IRS(), sigs = parseIrFile(text);
  if (!ir.list) throw new Error('the slots are not loaded yet');
  const free = ir.list.filter((m) => !m.n).map((m) => m.slot);
  if (sigs.length > free.length) say(t('ir.importFull', { n: sigs.length, free: free.length }), 'err', 0);
  let done = 0;
  for (const sg of sigs.slice(0, free.length)) {
    const slot = free[done];
    await S.dev.irWrite(slot, sg.name, sg.carrier, sg.raw);
    ir.list[slot] = { slot, n: sg.raw.length, carrier: sg.carrier, name: sg.name, raw: sg.raw, desc: irDescribe(sg.raw) };
    done++;
  }
  paintIr(); return done;
}

// ----- device -----
function viewDevice() {
  const c = S.cfg;
  return [firmwareCard(),
    h('div', { class: 'card' }, h('h2', {}, t('dev.backup')), h('p', { class: 'small mute', style: 'margin:0' }, t('dev.backupHelp')),
      h('div', { class: 'row stack' },
        h('button', { 'data-t': 'backup-download', onclick: () => { const blob = new Blob([makeBackup(c, S.info.fw)], { type: 'application/json' }); h('a', { href: URL.createObjectURL(blob), download: `tapdeck-${c.name || 'board'}.json` }).click(); } }, t('dev.download')),
        h('button', { 'data-t': 'backup-restore', onclick: () => $('restorefile').click() }, t('dev.restore')))),
    h('div', { class: 'card' }, h('h2', {}, t('dev.name')),
      h('div', { class: 'row' }, h('input', { type: 'text', maxlength: 16, value: c.name, 'data-t': 'dev-name', oninput: (e) => { c.name = e.target.value.replace(/[^\x20-\x7e]/g, ''); markDirty(); } })),
      h('p', { class: 'small mute', style: 'margin:0' }, t('dev.nameHelp'))),
    h('div', { class: 'card' }, h('h2', {}, t('dev.language')),
      sel(Object.keys(LANGS).map((l) => [l, LANG_NAMES[l]]), getLang(), chooseLanguage, { 'data-t': 'dev-lang', 'aria-label': t('lang.switch'), style: 'width:100%' })),
    h('div', { class: 'card' }, h('h2', {}, t('dev.mode')),
      sel([[0, t('mode.generic')], [1, t('mode.xinput')]], c.gamepadMode, (v) => { c.gamepadMode = +v; markDirty(); render(); }, { 'data-t': 'dev-mode', style: 'width:100%' }),
      c.gamepadMode !== S.saved.gamepadMode ? h('p', { class: 'small bad' }, t('mode.warn')) : '',
      c.gamepadMode === 1 ? h('p', { class: 'small mute' }, t('mode.xinputHelp')) : h('p', { class: 'small mute' }, t('mode.genericHelp'))),
    h('div', { class: 'card' }, h('h2', {}, t('dev.board')), h('p', { class: 'small mute', style: 'margin:0' }, t('dev.boardInfo', { chip: chipName(S.info.chip), fw: S.info.fw, proto: S.info.proto, pins: S.info.pins.length })),
      h('div', { class: 'row stack' },
        h('button', { 'data-t': 'restart', onclick: async () => { S.restarting = true; const r = await run(t('msg.restarting'), () => S.dev.reboot()); if (r.ok) { onDisconnected(); say(t('msg.restarting'), 'ok', 0, connectAgain()); } else S.restarting = false; } }, t('dev.restart')),
        h('button', { 'data-t': 'forget', onclick: () => { if (confirm(t('dev.forgetConfirm'))) run(t('msg.forgotten'), () => S.dev.forgetHosts()); } }, t('dev.forget')))),
    h('div', { class: 'card danger-zone' }, h('h2', {}, t('dev.danger')),
      h('div', { class: 'row stack' }, h('button', { class: 'danger', 'data-t': 'factory', onclick: async () => { if (!confirm(t('dev.factoryConfirm', { name: c.name }))) return; S.restarting = true; const r = await run(t('msg.factoryDone'), () => S.dev.factoryReset()); if (r.ok) { onDisconnected(); say(t('msg.factoryDone'), 'ok', 0, connectAgain()); } else S.restarting = false; } }, t('dev.factory'))))];
}

// ----- firmware update -----
function firmwareCard() {
  const U = S.update, L = S.latest, card = h('div', { class: 'card', 'data-t': 'fwcard' }, h('h2', {}, t('fw.title')));
  if (!S.info.otaMax) { card.append(h('p', { class: 'mute small' }, t('fw.unsupported'))); return card; }
  const newer = updateAvailable(), cmp = L ? cmpVersion(S.info.fw, L.version) : 0;
  card.append(h('div', { class: 'row' }, h('span', {}, t('fw.board')), h('b', { 'data-t': 'fw-board' }, S.info.fw)),
    h('div', { class: 'row' }, h('span', {}, t('fw.newest')), h('b', { 'data-t': 'fw-newest' }, L ? L.version : '—')),
    h('p', { class: 'small ' + (newer ? '' : 'mute'), 'data-t': 'fw-state' }, !L ? t('fw.checkFailed') : newer ? t('fw.available') : cmp === 0 ? t('fw.upToDate') : t('fw.newerBoard')));
  if (newer) card.append(h('div', { class: 'row stack' }, h('button', { class: 'primary', 'data-t': 'fw-download', disabled: S.dirty, onclick: downloadAndUpdate }, t('fw.download', { version: L.version })),
    S.dirty ? h('p', { class: 'small mute' }, t('fw.applyFirst')) : ''));
  card.append(h('p', { class: 'small mute', style: 'margin:.5rem 0' }, t('fw.help')));
  card.append(h('div', { class: 'row stack' }, h('button', { 'data-t': 'fw-choose', onclick: () => $('fwfile').click() }, t('fw.choose'))));
  if (U) {
    card.append(h('p', { 'data-t': 'fw-desc' }, t('fw.desc', { name: U.name, version: U.img.version, date: U.img.date.trim(), kb: (U.img.size / 1024).toFixed(0) })));
    if (U.img.project !== 'tapdeck') card.append(h('p', { class: 'bad' }, t('fw.wrongProject', { project: U.img.project })));
    const wrongChip = U.img.chip !== S.info.chip;
    if (wrongChip) card.append(h('p', { class: 'bad', 'data-t': 'fw-wrongchip' }, t('fw.wrongChip', { image: chipName(U.img.chip), board: chipName(S.info.chip) })));
    card.append(h('div', { class: 'row stack' }, h('button', { class: 'primary', 'data-t': 'fw-go', disabled: U.img.project !== 'tapdeck' || wrongChip || S.dirty, onclick: startUpdate }, t('fw.update')),
      S.dirty ? h('p', { class: 'small mute' }, t('fw.applyFirst')) : ''));
  }
  return card;
}
async function downloadAndUpdate() {
  const L = S.latest;
  try {
    say(t('fw.downloading'), 'ok', 0);
    const im = imageFor(L, S.info.chip);
    if (!im) throw new Error(t('fw.noImage', { chip: chipName(S.info.chip) }));
    const r = await fetch(`firmware/${im.file}?v=${encodeURIComponent(L.version)}`, { cache: 'no-store' });
    if (!r.ok) throw new Error(`HTTP ${r.status}`);
    const bytes = new Uint8Array(await r.arrayBuffer()), img = parseImage(bytes);
    if (img.chip !== S.info.chip) throw new Error(t('fw.wrongChip', { image: chipName(img.chip), board: chipName(S.info.chip) }));
    if (img.project !== 'tapdeck' || img.version !== L.version) throw new Error(t('fw.mismatch', { got: img.version, want: L.version }));
    $('msg').className = '';
    S.update = { bytes, name: im.file, img, pct: 0, busy: false };
  } catch (e) { say(t('fw.downloadFailed', { err: e.message }), 'err', 0); return; }
  await startUpdate();
}
async function startUpdate() {
  const U = S.update;
  if (!confirm(t('fw.confirm', { from: S.info.fw, to: U.img.version }))) return;
  U.busy = true; U.pct = 0; showCover(true);
  let lock = null;
  try { if (navigator.wakeLock) lock = await navigator.wakeLock.request('screen'); } catch (e) { /* not essential */ }
  try {
    await S.dev.monitor(false).catch(() => {});
    await S.dev.ota(U.bytes, { onProgress: (a, n) => { U.pct = Math.floor((a * 100) / n); paintCover(U.pct); } });
    S.update = null; S.restarting = true; showCover(false); onDisconnected();
    say(t('msg.fwSent'), 'ok', 0, connectAgain());
  } catch (e) { U.busy = false; showCover(false); sayErr(e); try { await S.dev.monitor(true, +$('pull').value); } catch (x) { /* link gone */ } render(); }
  finally { try { lock && await lock.release(); } catch (e) { /* ignore */ } }
}
function showCover(on) { $('cover').classList.toggle('show', on); if (on) paintCover(0); }
function paintCover(pct) { $('coverpct').textContent = pct + '%'; $('coverbar').firstChild.style.transform = `scaleX(${pct / 100})`; }

// ---------- start ----------
function chooseLanguage(l) {
  setLang(l); try { localStorage.setItem('tapdeck.lang', l); } catch (e) { /* private mode */ }
  applyStatic(); $('lang2').value = l; $('readme').href = readmeUrl();
  updateStatus(); if (S.cfg && S.dev) render();
}
function start() {
  S.demo = new URLSearchParams(location.search).has('demo');
  let saved = null; try { saved = localStorage.getItem('tapdeck.lang'); } catch (e) { /* ignore */ }
  setLang(detectLang(location.search, saved, navigator.languages || [navigator.language || 'en']));
  applyStatic(); $('readme').href = readmeUrl();
  for (const l of Object.keys(LANGS)) $('lang2').append(h('option', { value: l }, LANG_NAMES[l]));
  $('lang2').value = getLang(); $('lang2').onchange = (e) => chooseLanguage(e.target.value);
  for (const id of ['connect', 'connect2']) $(id).onclick = connect;
  $('disconnect').onclick = disconnect;
  $('demo').onclick = () => { S.demo = true; connect(); };
  $('apply').onclick = applyConfig; $('revert').onclick = discard;
  $('pull').onchange = () => S.dev && S.dev.monitor(true, +$('pull').value).catch(() => {});
  $('fwfile').onchange = async (e) => {
    const f = e.target.files[0]; e.target.value = ''; if (!f) return;
    try { const bytes = new Uint8Array(await f.arrayBuffer()); S.update = { bytes, name: f.name, img: parseImage(bytes), pct: 0, busy: false }; }
    catch (x) { S.update = null; say(t('msg.badFile', { err: x.message }), 'err', 0); }
    render();
  };
  $('irfile').onchange = async (e) => {
    const f = e.target.files[0]; e.target.value = ''; if (!f) return;
    try { const n = await importIrText(await f.text()); say(t('ir.imported', { n }), 'ok', 4000); }
    catch (x) { say(t('msg.badFile', { err: x.message }), 'err', 0); }
  };
  S.importIr = importIrText;   // for the scripted test (a real file chooser cannot be driven from it)
  $('restorefile').onchange = async (e) => {
    const f = e.target.files[0]; e.target.value = ''; if (!f) return;
    try {
      const got = parseBackup(await f.text(), S.cfg.name), conv = convertConfig(got, S.cfg.chip);   // a backup of another chip is moved over by GPIO number
      S.cfg = conv.cfg; normalize(S.cfg); freeReserved(); S.layer = 0; S.sel = null;
      if (got.chip !== S.cfg.chip) say(t('msg.restoredOther', { from: chipName(got.chip), to: chipName(S.cfg.chip), n: conv.dropped.length }), conv.dropped.length ? 'err' : 'ok', 0);
      else say(t('msg.restored', { name: S.cfg.name }), 'ok', 6000);
      render();
    }
    catch (x) { say(t('msg.badFile', { err: x.message }), 'err', 0); }
  };
  if (!navigator.bluetooth) { $('nosupport').style.display = ''; $('connect').style.display = 'none'; $('connect2').style.display = 'none'; }
  if (S.demo) { S.tab = location.hash.slice(1) || 'pins'; if (location.hash) connect(); }
  const topbar = () => document.documentElement.style.setProperty('--topbar', $('top').offsetHeight + 'px');
  new ResizeObserver(topbar).observe($('top')); topbar();
  window.__tapdeck = S; window.__setLang = chooseLanguage;   // for tests and curious people
}
start();
