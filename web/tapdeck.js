// tapdeck config library: the config blob codec (docs/config-format.md) and the protocol client (docs/protocol.md).
// No DOM and no dependencies. The transport is a tiny interface, so the same code runs over Web Bluetooth, a mock, or the node tests.

export const UUID = {
  svc: '7e4f0001-9b2a-4c3d-8e1f-746170646563',
  cmd: '7e4f0002-9b2a-4c3d-8e1f-746170646563',
  evt: '7e4f0003-9b2a-4c3d-8e1f-746170646563',
};
export const NLAYERS = 4, NPLANES = 5, FN_PLANE = 4, NTEXT = 2, TEXT_LEN = 128;   // planes 0..3 are the layers, plane 4 holds the Fn hotkeys
// Firmware versions are dates: YYYY.MM.DD.N (N = 1, 2, ... for several builds in one day). Older "0.2" style numbers compare fine too.
export function cmpVersion(a, b) {
  const x = String(a).split('.').map((n) => parseInt(n, 10) || 0), y = String(b).split('.').map((n) => parseInt(n, 10) || 0);
  for (let i = 0; i < Math.max(x.length, y.length); i++) { const d = (x[i] || 0) - (y[i] || 0); if (d) return d < 0 ? -1 : 1; }
  return 0;
}
export const ROLE = { UNUSED: 0, BUTTON: 1, ENC_A: 2, ENC_B: 3, ANALOG: 4, MROW: 5, MCOL: 6, SWITCH: 7 };   // SWITCH: one position of a selector switch; peer = the layer it selects (1..3)
export const MX_MAX = 8, NMKEY = 64, MX = { ROWS_DRIVEN: 0, COLS_DRIVEN: 1, NO_DIODE: 2 };   // key matrix: up to 8 x 8, button index NPINS + row * 8 + column
export const DEFAULT_TEXT = 'https://jokercatz.github.io/tapdeck/';
export const ACT = { NONE: 0, RESERVED: 1, KEY: 2, MOUSE: 3, WHEEL: 4, HWHEEL: 5, CONSUMER: 6, GP_BTN: 7, GP_HAT: 8, GP_AXIS: 9, FN: 10, LAYER_GO: 11, LAYER_STEP: 12, TYPE_TEXT: 13, HOST: 14, IR: 15 };   // IR: param = slot | repeat << 8 (repeat in 10 ms units, 0 = once)
export const NIR = 16, IR_MAXRAW = 1200, IR_NAMELEN = 16;
export const TARGET = { NONE: 0, GP_AXIS: 1, MOUSE_X: 2, MOUSE_Y: 3, WHEEL: 4, HWHEEL: 5, KEYS: 6 };
export const NHOSTS = 3, HOLD_DEFAULT = 25;
const OP = { INFO: 1, READ: 2, WBEGIN: 3, WCHUNK: 4, WCOMMIT: 5, MONITOR: 6, FACTORY: 7, REBOOT: 8, FORGET: 9, OBEGIN: 10, OCHUNK: 11, OEND: 12, OABORT: 13, LED_TEST: 14, IR_META: 15, IR_READ: 16, IR_WBEGIN: 17, IR_WCHUNK: 18, IR_WCOMMIT: 19, IR_DELETE: 20, IR_SEND: 21, IR_LEARN: 22, IR_POLL: 23, IR_SAVE: 24 };

// ---------- chips ----------
// One entry per supported chip; the tables mirror main/pins.c (web/test.mjs checks that they agree). pins = [gpio, adc channel or -1, flags],
// flags: 1 strapping pin, 2 input only (no pull resistors), 4 in use on some modules. The firmware sends the same table in INFO.
export const PINF = { STRAP: 1, INPUT_ONLY: 2, RISKY: 4 };
export const LED = { NONE: 0, GPIO: 1, WS2812: 2 };
export const COLOR_ORDERS = ['GRB', 'RGB', 'BRG', 'RBG', 'GBR', 'BGR'];   // WS2812 colour order: the order the colours go over the wire
const P = (gpio, adc = -1, flags = 0) => [gpio, adc, flags];
export const CHIPS = {
  5: { id: 5, key: 'esp32c3', name: 'ESP32-C3', nadc: 5, boot: 9, led: { type: LED.GPIO, gpio: 8, low: true, order: 0 }, pins: [
    P(0, 0), P(1, 1), P(2, 2, 1), P(3, 3), P(4, 4), P(5), P(6), P(7), P(8, -1, 1), P(9, -1, 1), P(10), P(20), P(21)] },
  9: { id: 9, key: 'esp32s3', name: 'ESP32-S3', nadc: 10, boot: 0, led: { type: LED.NONE, gpio: 255, low: false, order: 0 }, pins: [
    P(0, -1, 1), P(1, 0), P(2, 1), P(3, 2, 1), P(4, 3), P(5, 4), P(6, 5), P(7, 6), P(8, 7), P(9, 8), P(10, 9),
    P(11), P(12), P(13), P(14), P(15), P(16), P(17), P(18), P(21),
    P(38), P(39), P(40), P(41), P(42), P(43), P(44), P(45, -1, 1), P(46, -1, 1), P(47), P(48)] },
  13: { id: 13, key: 'esp32c6', name: 'ESP32-C6', nadc: 7, boot: 9, led: { type: LED.WS2812, gpio: 8, low: false, order: 0 }, pins: [
    P(0, 0), P(1, 1), P(2, 2), P(3, 3), P(4, 4, 1), P(5, 5, 1), P(6, 6), P(7), P(8, -1, 1), P(9, -1, 1), P(10), P(11),
    P(14), P(15, -1, 1), P(16), P(17), P(18), P(19), P(20), P(21), P(22), P(23)] },
  23: { id: 23, key: 'esp32c5', name: 'ESP32-C5', nadc: 6, boot: 28, led: { type: LED.WS2812, gpio: 27, low: false, order: 0 }, pins: [
    P(0), P(1, 0), P(2, 1, 1), P(3, 2), P(4, 3), P(5, 4), P(6, 5), P(7, -1, 1), P(8), P(9), P(10), P(11), P(12),
    P(15), P(23), P(24), P(25, -1, 1), P(26, -1, 1), P(27, -1, 1), P(28, -1, 1)] },
  0: { id: 0, key: 'esp32', name: 'ESP32', nadc: 8, boot: 0, led: { type: LED.NONE, gpio: 255, low: false, order: 0 }, pins: [
    P(0, -1, 1), P(2, -1, 1), P(4), P(5, -1, 1), P(12, -1, 1), P(13), P(14), P(15, -1, 1), P(16, -1, 4), P(17, -1, 4), P(18), P(19), P(21), P(22), P(23), P(25), P(26), P(27),
    P(32, 4), P(33, 5), P(34, 6, 2), P(35, 7, 2), P(36, 0, 2), P(39, 3, 2)] },
};
// Chips that were built but never run on hardware (docs/multi-chip.md): the page says so.
export const UNTESTED_CHIPS = [13, 23];
export const chipName = (id) => (CHIPS[id] ? CHIPS[id].name : `chip ${id}`);

// Everything that depends on the chip's pin count: sources per plane, blob offsets and size (docs/config-format.md).
// "Buttons" are the pins followed by the 64 matrix keys (button index N + row * 8 + column); sources are the buttons' pins, encoder CW, encoder CCW, then matrix keys.
const offsetsOf = (n, nb, nsrc) => {
  const keymap = 38 + 15 * n, analog = keymap + 5 * nsrc * 3, layout = analog + 10 * n, text = layout + 2 + 2 * nb, hold = text + NTEXT * TEXT_LEN, holdMs = hold + 5 * nb * 3, analog2 = holdMs + nb;
  return { mode: 10, boot: 11, ledType: 12, ledGpio: 13, name: 14, ledFlags: 31, boardId: 32, mxMode: 34, mxDebounce: 35, irTx: 36, irRx: 37, pins: 38, keymap, analog, layout, text, hold, holdMs, analog2, flags: analog2 + 9 * n, size: analog2 + 9 * n + 1 };
};
export function geom(chip) {
  const C = CHIPS[chip];
  if (!C) throw new Error(`unknown chip id ${chip}`);
  const n = C.pins.length, nb = n + NMKEY, nsrc = 3 * n + NMKEY, off = offsetsOf(n, nb, nsrc);
  return { chip, C, npins: n, nbtn: nb, nsrc, size: off.size, gpios: C.pins.map((p) => p[0]), off };
}
// The layout of version 6 (before the infrared pins): the v5 migration builds it, then the v6 one adds the two bytes.
const offsetsOf6 = (n, nb, nsrc) => { const o = offsetsOf(n, nb, nsrc), d = (k) => k - 2; return { keymap: d(o.keymap), analog: d(o.analog), layout: d(o.layout), text: d(o.text), hold: d(o.hold), holdMs: d(o.holdMs), analog2: d(o.analog2), size: d(o.size) - 1 }; };
// The layout of version 5 (no matrix): only the migration needs it.
const offsetsV5 = (n) => { const nsrc = 3 * n, keymap = 34 + 15 * n, analog = keymap + 5 * nsrc * 3, layout = analog + 10 * n, text = layout + 2 + 2 * n, hold = text + NTEXT * TEXT_LEN, holdMs = hold + 5 * n * 3, analog2 = holdMs + n; return { keymap, analog, layout, text, hold, holdMs, analog2, size: analog2 + 9 * n }; };
// The chip the page is working with now (the connected board, or the one picked offline). Live bindings: importers always see the current values.
export let CHIP = 5, NPINS = 13, NBTN = 77, NSRC = 103, CFG_SIZE = 3670, NADC = 5, PIN_GPIO = geom(5).gpios;
export function setChip(chip) { const g = geom(chip); CHIP = chip; NPINS = g.npins; NBTN = g.nbtn; NSRC = g.nsrc; CFG_SIZE = g.size; NADC = g.C.nadc; PIN_GPIO = g.gpios; return g; }
export const pinIndex = (chip, gpio) => geom(chip).gpios.indexOf(gpio);
// Source indexes of the keymap: a button (pin, or matrix key N + row * 8 + column), an encoder turn.
export const srcBtn = (b, n = NPINS) => (b < n ? b : 2 * n + b);
export const srcCw = (p, n = NPINS) => n + p;
export const srcCcw = (p, n = NPINS) => 2 * n + p;

// ---------- config blob ----------
let crcTable;
export function crc32(bytes) {
  if (!crcTable) { crcTable = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crcTable[n] = c >>> 0; } }
  let c = 0xFFFFFFFF;
  for (let i = 0; i < bytes.length; i++) c = crcTable[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

// A config of `chip`: all pins unused, BOOT and LED as the chip's usual boards have them (the board picker changes them).
export function emptyConfig(chip = CHIP) {
  const g = geom(chip), n = g.npins, C = g.C;
  return {
    chip, board: 0, gamepadMode: 0, name: 'tapdeck', mxMode: MX.ROWS_DRIVEN, mxDebounce: 5,   // matrix: diode direction and debounce (ms)
    oneKey: false,   // only one key at a time (the first pressed wins); for hardware that cannot tell keys apart. Not together with an Fn key
    irTx: 255, irRx: 255,   // GPIO of the infrared LED driver and of a receiver used to learn signals (255 = none)
    boot: C.boot, led: { ...C.led, layer: true, flash: true, idle: false },   // layer: 1 long + N short flashes after a layer change; flash: a short flash when a key sends something; idle: the burst every 10 s | boot: GPIO of the BOOT button (255 none); led: { type, gpio (255 none), low (plain LED lights when the pin is low), order (WS2812) }
    pins: Array.from({ length: n }, () => ({ role: 0, pull: 0, invert: 0, debounce: 5, peer: 0, detent: 1, name: '' })),
    keymap: Array.from({ length: NPLANES }, () => Array.from({ length: g.nsrc }, () => ({ type: ACT.NONE, param: 0 }))),
    analog: Array.from({ length: n }, () => ({ target: 0, axis: 0, min: 0, max: 4095, center: 2048, dead: 0 })),
    layout: { cols: 0, rows: 0, pos: Array.from({ length: g.nbtn }, () => [0xFF, 0xFF]) },   // per button: the pins, then the 64 matrix keys
    hold: Array.from({ length: NPLANES }, () => Array.from({ length: g.nbtn }, () => ({ type: ACT.NONE, param: 0 }))),   // long-press actions of buttons
    holdMs: Array.from({ length: g.nbtn }, () => HOLD_DEFAULT),   // long-press threshold in units of 10 ms
    analog2: Array.from({ length: n }, () => ({ rate: 600, curve: 0, neg: { type: ACT.NONE, param: 0 }, pos: { type: ACT.NONE, param: 0 } })),
    text: [DEFAULT_TEXT, ''],   // slots of the "type text" action (Fn plane only)
  };
}

// Older saved configs: MIGRATIONS[v] turns a blob of version v into version v + 1 (bytes in, bytes out, CRC and size fixed up by the step).
// A format change adds its step here and bumps CFG_VERSION. Versions up to 4 only existed for the ESP32-C3.
export const CFG_VERSION = 8;
const V4 = { size: 1553, pins: 34, holdMs: 1423, analog2: 1436 };
const seal = (o, version) => { o[2] = version; new DataView(o.buffer).setUint16(4, o.length, true); new DataView(o.buffer).setUint32(6, crc32(o.subarray(10)), true); return o; };
export const MIGRATIONS = {
  7(b) {   // v7 -> v8: one flag byte appended (one key at a time: off)
    const o = new Uint8Array(b.length + 1); o.set(b); return seal(o, 8);
  },
  6(b) {   // v6 -> v7: two infrared GPIOs in the header (none); LED flags get the layer blink and the key flash on, the 10 s burst off (as a fresh board)
    const n = geom(b[3]).npins, o7 = offsetsOf(n, n + NMKEY, 3 * n + NMKEY), o = new Uint8Array(o7.size - 1);
    o.set(b.subarray(0, 36)); o[36] = 255; o[37] = 255; o.set(b.subarray(36), 38);
    o[31] |= 0x70;
    return seal(o, 7);
  },
  5(b) {   // v5 -> v6: the key matrix. Two header bytes (mode, debounce), 64 matrix sources per plane, 64 more buttons in the layout and long-press tables
    const n = geom(b[3]).npins, nb = n + NMKEY, o5 = offsetsV5(n), o6 = offsetsOf6(n, nb, 3 * n + NMKEY), o = new Uint8Array(o6.size);
    o.set(b.subarray(0, 34)); o[34] = MX.ROWS_DRIVEN; o[35] = 5;
    o.set(b.subarray(34, o5.keymap), 36);
    for (let l = 0; l < NPLANES; l++) o.set(b.subarray(o5.keymap + l * 9 * n, o5.keymap + (l + 1) * 9 * n), o6.keymap + l * (3 * n + NMKEY) * 3);
    o.set(b.subarray(o5.analog, o5.layout), o6.analog);
    o[o6.layout] = b[o5.layout]; o[o6.layout + 1] = b[o5.layout + 1];
    for (let i = 0; i < nb; i++) { const x = i < n ? [b[o5.layout + 2 + 2 * i], b[o5.layout + 3 + 2 * i]] : [0xFF, 0xFF]; o[o6.layout + 2 + 2 * i] = x[0]; o[o6.layout + 3 + 2 * i] = x[1]; }
    o.set(b.subarray(o5.text, o5.hold), o6.text);
    for (let l = 0; l < NPLANES; l++) o.set(b.subarray(o5.hold + l * 3 * n, o5.hold + (l + 1) * 3 * n), o6.hold + l * 3 * nb);
    o.fill(HOLD_DEFAULT, o6.holdMs, o6.holdMs + nb); o.set(b.subarray(o5.holdMs, o5.holdMs + n), o6.holdMs);
    o.set(b.subarray(o5.analog2, o5.size), o6.analog2);
    return seal(o, 6);
  },
  4(b) {   // v4 -> v5: the chip id and the BOOT / LED settings move into the header. Before, BOOT (pin 9) and the LED (pin 8) were ordinary slots:
    // a slot that was in use keeps working (the BOOT / LED role is then dropped), an unused one becomes BOOT / LED as on a C3 Super Mini.
    const o = b.slice(), used = (gpio) => o[V4.pins + gpio * 15] !== 0;   // C3: GPIO 8 and 9 sit at pin indexes 8 and 9
    o[3] = 5;
    o[11] = used(9) ? 255 : 9;
    if (used(8)) { o[12] = 0; o[13] = 255; o[31] = 0; } else { o[12] = LED.GPIO; o[13] = 8; o[31] = 1; }
    return seal(o, 5);
  },
  3(b) {   // v3 -> v4: long-press actions (none), their time (250 ms) and the analog speed settings are appended
    const o = new Uint8Array(V4.size); o.set(b.subarray(0, 1228));
    for (let i = 0; i < 13; i++) { o[V4.holdMs + i] = HOLD_DEFAULT; new DataView(o.buffer).setUint16(V4.analog2 + i * 9, 600, true); }
    return seal(o, 4);
  },
  2(b) {   // v2 -> v3: the two text slots are appended (slot 0 holds the config page address)
    const o = new Uint8Array(1228); o.set(b.subarray(0, 972));
    for (let i = 0; i < DEFAULT_TEXT.length; i++) o[972 + i] = DEFAULT_TEXT.charCodeAt(i);
    return seal(o, 3);
  },
};
export function migrateConfig(b) {
  while (b.length > 2 && b[2] < CFG_VERSION) {
    const step = MIGRATIONS[b[2]];
    if (!step) throw new Error(`config version ${b[2]} is too old to open`);
    b = step(b);
  }
  return b;
}

// Decodes a blob of any supported chip (the chip id is in it). Does not change the page's current chip.
export function decodeConfig(b) {
  b = migrateConfig(b);
  if (b.length < 10) throw new Error('not a tapdeck config (too short)');
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  if (v.getUint16(0, true) !== 0x4B54) throw new Error('not a tapdeck config (bad magic)');
  if (b[2] !== CFG_VERSION) throw new Error(`unsupported config version ${b[2]}`);
  const g = geom(b[3]), OFF = g.off, NP = g.npins, NS = g.nsrc, NB = g.nbtn;
  if (b.length !== g.size) throw new Error(`config must be ${g.size} bytes, got ${b.length}`);
  if (v.getUint16(4, true) !== g.size) throw new Error('bad size field');
  if (v.getUint32(6, true) !== crc32(b.subarray(10))) throw new Error('CRC mismatch (file damaged)');
  const c = emptyConfig(g.chip);
  c.gamepadMode = b[OFF.mode];
  c.boot = b[OFF.boot]; c.led = { type: b[OFF.ledType], gpio: b[OFF.ledGpio], low: !!(b[OFF.ledFlags] & 1), order: (b[OFF.ledFlags] >> 1) & 7, layer: !!(b[OFF.ledFlags] & 0x10), flash: !!(b[OFF.ledFlags] & 0x20), idle: !(b[OFF.ledFlags] & 0x40) };
  c.irTx = b[OFF.irTx]; c.irRx = b[OFF.irRx]; c.oneKey = !!(b[OFF.flags] & 1);
  c.board = v.getUint16(OFF.boardId, true);
  c.mxMode = b[OFF.mxMode]; c.mxDebounce = b[OFF.mxDebounce];
  let n = ''; for (let i = 0; i < 17 && b[OFF.name + i]; i++) n += String.fromCharCode(b[OFF.name + i]);
  c.name = n;
  for (let p = 0; p < NP; p++) {
    const o = OFF.pins + p * 15; let nm = '';
    for (let i = 0; i < 9 && b[o + 6 + i]; i++) nm += String.fromCharCode(b[o + 6 + i]);
    c.pins[p] = { role: b[o], pull: b[o + 1], invert: b[o + 2], debounce: b[o + 3], peer: b[o + 4], detent: b[o + 5], name: nm };
  }
  for (let l = 0; l < NPLANES; l++) for (let s = 0; s < NS; s++) {
    const o = OFF.keymap + (l * NS + s) * 3;
    c.keymap[l][s] = { type: b[o], param: v.getUint16(o + 1, true) };
  }
  for (let p = 0; p < NP; p++) {
    const o = OFF.analog + p * 10;
    c.analog[p] = { target: b[o], axis: b[o + 1], min: v.getUint16(o + 2, true), max: v.getUint16(o + 4, true), center: v.getUint16(o + 6, true), dead: v.getUint16(o + 8, true) };
  }
  c.layout.cols = b[OFF.layout]; c.layout.rows = b[OFF.layout + 1];
  for (let p = 0; p < NB; p++) c.layout.pos[p] = [b[OFF.layout + 2 + 2 * p], b[OFF.layout + 3 + 2 * p]];
  for (let l = 0; l < NPLANES; l++) for (let p = 0; p < NB; p++) { const o = OFF.hold + (l * NB + p) * 3; c.hold[l][p] = { type: b[o], param: v.getUint16(o + 1, true) }; }
  for (let p = 0; p < NB; p++) c.holdMs[p] = b[OFF.holdMs + p];
  for (let p = 0; p < NP; p++) {
    const o = OFF.analog2 + p * 9;
    c.analog2[p] = { rate: v.getUint16(o, true), curve: b[o + 2], neg: { type: b[o + 3], param: v.getUint16(o + 4, true) }, pos: { type: b[o + 6], param: v.getUint16(o + 7, true) } };
  }
  c.text = [0, 1].map((k) => { let s = ''; for (let i = 0; i < TEXT_LEN - 1 && b[OFF.text + k * TEXT_LEN + i]; i++) s += String.fromCharCode(b[OFF.text + k * TEXT_LEN + i]); return s; });
  return c;
}

export function encodeConfig(c) {
  const g = geom(c.chip), OFF = g.off, NP = g.npins, NS = g.nsrc, NB = g.nbtn;
  const b = new Uint8Array(g.size), v = new DataView(b.buffer);
  v.setUint16(0, 0x4B54, true); b[2] = CFG_VERSION; b[3] = g.chip; v.setUint16(4, g.size, true);
  b[OFF.mode] = c.gamepadMode;
  b[OFF.boot] = c.boot; b[OFF.ledType] = c.led.type; b[OFF.ledGpio] = c.led.gpio; b[OFF.ledFlags] = (c.led.low ? 1 : 0) | (c.led.order << 1) | (c.led.layer ? 0x10 : 0) | (c.led.flash ? 0x20 : 0) | (c.led.idle ? 0 : 0x40); b[OFF.irTx] = c.irTx; b[OFF.irRx] = c.irRx; b[OFF.flags] = c.oneKey ? 1 : 0; v.setUint16(OFF.boardId, c.board || 0, true);
  b[OFF.mxMode] = c.mxMode; b[OFF.mxDebounce] = c.mxDebounce;
  for (let i = 0; i < Math.min(16, c.name.length); i++) b[OFF.name + i] = c.name.charCodeAt(i);
  for (let p = 0; p < NP; p++) {
    const o = OFF.pins + p * 15, q = c.pins[p];
    b[o] = q.role; b[o + 1] = q.pull; b[o + 2] = q.invert; b[o + 3] = q.debounce; b[o + 4] = q.peer; b[o + 5] = q.detent;
    for (let i = 0; i < Math.min(8, q.name.length); i++) b[o + 6 + i] = q.name.charCodeAt(i);
  }
  for (let l = 0; l < NPLANES; l++) for (let s = 0; s < NS; s++) {
    const o = OFF.keymap + (l * NS + s) * 3, a = c.keymap[l][s];
    b[o] = a.type; v.setUint16(o + 1, a.param & 0xFFFF, true);
  }
  for (let p = 0; p < NP; p++) {
    const o = OFF.analog + p * 10, a = c.analog[p];
    b[o] = a.target; b[o + 1] = a.axis; v.setUint16(o + 2, a.min, true); v.setUint16(o + 4, a.max, true); v.setUint16(o + 6, a.center, true); v.setUint16(o + 8, a.dead, true);
  }
  b[OFF.layout] = c.layout.cols; b[OFF.layout + 1] = c.layout.rows;
  for (let p = 0; p < NB; p++) { b[OFF.layout + 2 + 2 * p] = c.layout.pos[p][0]; b[OFF.layout + 3 + 2 * p] = c.layout.pos[p][1]; }
  for (let l = 0; l < NPLANES; l++) for (let p = 0; p < NB; p++) { const o = OFF.hold + (l * NB + p) * 3, a = c.hold[l][p]; b[o] = a.type; v.setUint16(o + 1, a.param & 0xFFFF, true); }
  for (let p = 0; p < NB; p++) b[OFF.holdMs + p] = c.holdMs[p];
  for (let p = 0; p < NP; p++) {
    const o = OFF.analog2 + p * 9, q = c.analog2[p];
    v.setUint16(o, q.rate, true); b[o + 2] = q.curve; b[o + 3] = q.neg.type; v.setUint16(o + 4, q.neg.param & 0xFFFF, true); b[o + 6] = q.pos.type; v.setUint16(o + 7, q.pos.param & 0xFFFF, true);
  }
  for (let k = 0; k < NTEXT; k++) for (let i = 0; i < Math.min(TEXT_LEN - 1, (c.text[k] || '').length); i++) b[OFF.text + k * TEXT_LEN + i] = c.text[k].charCodeAt(i);
  v.setUint32(6, crc32(b.subarray(10)), true);
  return b;
}

// Converts a config to another chip, keeping every pin by its GPIO number. Returns { cfg, dropped } where dropped lists the GPIOs of used pins
// the target chip (or its BOOT / LED pins) cannot take. Settings that are not tied to a pin (name, mode, text) are kept.
export function convertConfig(src, toChip) {
  if (src.chip === toChip) return { cfg: src, dropped: [] };
  const from = geom(src.chip), to = geom(toChip), c = emptyConfig(toChip), dropped = [];
  c.name = src.name; c.gamepadMode = src.gamepadMode; c.text = src.text.slice(); c.mxMode = src.mxMode; c.mxDebounce = src.mxDebounce; c.oneKey = src.oneKey;
  // BOOT and the LED are properties of the board: the new chip keeps its own defaults (the blink choices stay)
  c.led.layer = src.led.layer; c.led.flash = src.led.flash; c.led.idle = src.led.idle;
  const map = from.gpios.map((g) => (g === c.boot || (c.led.type && g === c.led.gpio) ? -1 : to.gpios.indexOf(g)));
  const mapped = new Set();
  for (const k of ['irTx', 'irRx']) if (src[k] !== 255) { const q = to.gpios.indexOf(src[k]); if (q >= 0 && src[k] !== c.boot && !(c.led.type && src[k] === c.led.gpio) && !(k === 'irTx' && (to.C.pins[q][2] & PINF.INPUT_ONLY))) c[k] = src[k]; else dropped.push(src[k]); }
  for (let p = 0; p < from.npins; p++) {
    const q = map[p], used = src.pins[p].role !== ROLE.UNUSED;
    if (q < 0) { if (used) dropped.push(from.gpios[p]); continue; }
    c.pins[q] = { ...src.pins[p] }; mapped.add(q);
    c.analog[q] = { ...src.analog[p] }; c.holdMs[q] = src.holdMs[p]; c.analog2[q] = JSON.parse(JSON.stringify(src.analog2[p]));
    c.layout.pos[q] = src.layout.pos[p].slice();
    for (let l = 0; l < NPLANES; l++) c.hold[l][q] = { ...src.hold[l][p] };
    for (let k = 0; k < 3; k++) for (let l = 0; l < NPLANES; l++) c.keymap[l][k * to.npins + q] = { ...src.keymap[l][k * from.npins + p] };
  }
  // The matrix keys are not tied to a pin: they come along as they are (below, if the matrix itself survives).
  for (let k = 0; k < NMKEY; k++) {
    c.layout.pos[to.npins + k] = src.layout.pos[from.npins + k].slice(); c.holdMs[to.npins + k] = src.holdMs[from.npins + k];
    for (let l = 0; l < NPLANES; l++) { c.hold[l][to.npins + k] = { ...src.hold[l][from.npins + k] }; c.keymap[l][3 * to.npins + k] = { ...src.keymap[l][3 * from.npins + k] }; }
  }
  for (const q of mapped) {   // encoder partners and layout cells that pointed at pins which are gone
    const pr = c.pins[q];
    if (pr.role === ROLE.ENC_A || pr.role === ROLE.ENC_B) { const pq = map[pr.peer]; if (pq === undefined || pq < 0 || !mapped.has(pq)) { pr.role = ROLE.UNUSED; } else pr.peer = pq; }
    if (to.C.pins[q][2] & PINF.INPUT_ONLY) pr.pull = 0;
  }
  // A matrix with a missing row or column pin cannot work (the numbers must have no gap): it is dropped whole, with its pins.
  const mxLost = src.pins.some((q, p) => (q.role === ROLE.MROW || q.role === ROLE.MCOL) && (map[p] ?? -1) < 0);
  if (mxLost) for (const q of mapped) if (c.pins[q].role === ROLE.MROW || c.pins[q].role === ROLE.MCOL) { c.pins[q].role = ROLE.UNUSED; dropped.push(to.gpios[q]); }
  c.layout.cols = src.layout.cols; c.layout.rows = src.layout.rows;
  return { cfg: c, dropped };
}

// Backup files: JSON with the blob as hex, so they are readable, diffable and survive copy and paste.
export const toHex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, '0')).join('');
export const fromHex = (s) => Uint8Array.from(s.match(/../g) || [], (h) => parseInt(h, 16));
export function makeBackup(cfg, fw) { return JSON.stringify({ tapdeck: 1, firmware: fw, name: cfg.name, config: toHex(encodeConfig(cfg)) }, null, 1); }
// Restoring never changes the device name: that is what tells two boards apart.
export function parseBackup(text, keepName) {
  const j = JSON.parse(text);
  if (!j || j.tapdeck !== 1 || typeof j.config !== 'string') throw new Error('not a tapdeck backup file');
  const c = decodeConfig(fromHex(j.config));
  if (keepName !== undefined) c.name = keepName;
  return c;
}

// ---------- firmware image ----------
// Reads the headers every ESP-IDF app image starts with, so the page can say what a file is before sending it.
export function parseImage(b) {
  if (b.length < 0x120 || b[0] !== 0xE9) throw new Error('not an ESP32 firmware image');
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const chip = v.getUint16(12, true);
  if (!CHIPS[chip]) throw new Error('this image is for a chip tapdeck does not support');
  if (v.getUint32(0x20, true) !== 0xABCD5432) throw new Error('no application description in the image');
  const str = (o, n) => { let t = ''; for (let i = 0; i < n && b[o + i]; i++) t += String.fromCharCode(b[o + i]); return t; };
  return { chip, version: str(0x30, 32), project: str(0x50, 32), date: str(0x80, 16) + ' ' + str(0x70, 16), size: b.length };
}

// ---------- infrared signals ----------
export const IR_DRAFT = 255;
// A slot name: printable ASCII, at most 15 characters, padded with zeros to 16 bytes.
export const cleanIrName = (s) => String(s || '').replace(/[^\x20-\x7e]/g, '').slice(0, IR_NAMELEN - 1);
const nameBytes = (s) => { const t = cleanIrName(s), o = new Array(IR_NAMELEN).fill(0); for (let i = 0; i < t.length; i++) o[i] = t.charCodeAt(i); return o; };
const near = (v, ref) => v > ref * 0.7 && v < ref * 1.3;
// A short description of a captured signal: the common protocols are recognised by their timing; anything else is "RAW n".
export function irDescribe(raw) {
  const n = raw.length;
  if (n >= 66 && near(raw[0], 9000) && near(raw[1], 4500)) {   // NEC: 9 ms mark, 4.5 ms space, 32 bits (marks 560 us, spaces 560 / 1690 us)
    let w = 0, ok = true;
    for (let i = 0; i < 32 && ok; i++) { const m = raw[2 + 2 * i], sp = raw[3 + 2 * i]; if (!near(m, 560)) ok = false; else if (near(sp, 1690)) w += 2 ** i; else if (!near(sp, 560)) ok = false; }
    if (ok) { const a = w % 256, na = Math.floor(w / 256) % 256, c = Math.floor(w / 65536) % 256, nc = Math.floor(w / 16777216); const h = (x) => x.toString(16).toUpperCase().padStart(2, '0'); return `NEC a=${h(a)} c=${h(c)}${(na ^ a) === 255 && (nc ^ c) === 255 ? '' : ' (extended)'}`; }
  }
  if (n >= 2 && n <= 4 && near(raw[0], 9000) && near(raw[1], 2250)) return 'NEC repeat';
  if (n >= 24 && near(raw[0], 2400) && near(raw[1], 600)) {   // Sony SIRC: 2.4 ms header, marks 600 (0) / 1200 (1), spaces 600; 12, 15 or 20 bits
    const bits = Math.floor((n - 2) / 2) + 0; if ([12, 15, 20].includes(bits) || [12, 15, 20].includes(bits - 1)) return `Sony SIRC ${[12, 15, 20].includes(bits) ? bits : bits - 1} bits`;
  }
  return n >= 100 ? `RAW ${n} (long, air conditioner?)` : `RAW ${n}`;
}
// Signals from a file: tapdeck's own list { tapdeckIr: 1, signals: [{ name, carrier, raw }] } or the state export of IR Capsule { sig: [{ id, name, khz, n }], raw: { id: [...] } }.
export function parseIrFile(text) {
  const j = JSON.parse(text), out = [];
  const add = (name, carrier, raw) => {
    if (!Array.isArray(raw) || raw.length < 2 || raw.length > IR_MAXRAW || raw.some((x) => !Number.isInteger(x) || x < 1 || x > 65535)) return;
    out.push({ name: cleanIrName(name) || 'signal', carrier: carrier === 0 || (carrier >= 20 && carrier <= 60) ? carrier : 38, raw });
  };
  if (j && j.tapdeckIr === 1 && Array.isArray(j.signals)) for (const s of j.signals) add(s.name, s.carrier, s.raw);
  else if (j && Array.isArray(j.sig) && j.raw) for (const s of j.sig) if (s.st !== 0) add(s.name, s.khz, j.raw[s.id]);   // st 0 = an unnamed draft
  if (!out.length) throw new Error('no infrared signals in this file');
  return out;
}
export const makeIrFile = (list) => JSON.stringify({ tapdeckIr: 1, signals: list.map((s) => ({ name: s.name, carrier: s.carrier, raw: s.raw })) });

// ---------- protocol client ----------
export class ProtoError extends Error { constructor(status, msg) { super(msg); this.status = status; } }
const STATUS = ['ok', 'bad request', 'invalid config', 'storage error', 'wrong state'];

export function parseLive(f) {
  const v = new DataView(f.buffer, f.byteOffset, f.byteLength);
  const n = Math.max(0, (f.length - 19) >> 1);   // one value per ADC1 channel of the chip, then the matrix keys (64 bits)
  const mx = f.length >= 19 + 2 * n ? v.getBigUint64(11 + 2 * n, true) : 0n;
  return { levels: v.getUint32(2, true), pressed: v.getUint32(6, true), layers: f[10], adc: Array.from({ length: n }, (_, k) => v.getUint16(11 + 2 * k, true)), matrix: mx };
}

// transport: { write(Uint8Array): Promise, onNotify(cb(Uint8Array)), close() }
export class Device {
  constructor(transport) {
    this.t = transport; this.seq = 0; this.pending = null; this.chain = Promise.resolve(); this.multi = new Map(); this.onLive = null; this.info_ = null;
    transport.onNotify((b) => this._rx(b));
  }
  _rx(b) {
    if (b[0] === 0x40) { if (this.onLive && b.length >= 11) this.onLive(parseLive(b)); return; }
    if (this.multi.has(b[1])) { const r = this.multi.get(b[1]); this.multi.delete(b[1]); r(b); return; }
    if (this.pending && b[1] === this.pending.seq) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.resolve(b); }
  }
  request(op, payload = [], timeout = 5000) {
    const run = () => new Promise((resolve, reject) => {
      this.seq = (this.seq + 1) & 0xFF;
      const seq = this.seq, frame = Uint8Array.from([op, seq, ...payload]);
      const timer = setTimeout(() => { this.pending = null; reject(new Error('the device did not answer')); }, timeout);
      this.pending = { seq, resolve, timer };
      this.t.write(frame).catch((e) => { clearTimeout(timer); this.pending = null; reject(e); });
    }).then((r) => {
      if (r[0] !== (op | 0x80)) throw new Error('unexpected response');
      if (r[2] !== 0) throw new ProtoError(r[2], r.length > 3 ? new TextDecoder().decode(r.subarray(3)) : STATUS[r[2]] || `status ${r[2]}`);
      return r.subarray(3);
    });
    const p = this.chain.then(run, run);   // one request at a time, even after a failure
    this.chain = p.catch(() => {});
    return p;
  }
  async info() {
    const d = await this.request(OP.INFO), v = new DataView(d.buffer, d.byteOffset, d.byteLength);
    const fwlen = d[8], pins = [];
    for (let i = 0; i < d[3]; i++) { const o = 9 + fwlen + 3 * i; pins.push({ gpio: d[o], adc: d[o + 1] > 127 ? d[o + 1] - 256 : d[o + 1], flags: d[o + 2] }); }
    const po = 9 + fwlen + 3 * d[3];
    this.info_ = { proto: d[0], cfgSize: v.getUint16(1, true), npins: d[3], nlayers: d[4], nsrc: d[5], mtu: v.getUint16(6, true), fw: new TextDecoder().decode(d.subarray(9, 9 + fwlen)), pins, otaMax: d.length >= po + 4 ? v.getUint32(po, true) : 0, chip: d.length >= po + 7 ? v.getUint16(po + 4, true) : 5, nadc: d.length >= po + 7 ? d[po + 6] : 5,
      nir: d.length >= po + 10 ? d[po + 7] : 0, irMax: d.length >= po + 10 ? v.getUint16(po + 8, true) : 0 };   // infrared: slots (0 = none), longest signal
    return this.info_;
  }
  async readConfig() {
    const info = this.info_ || await this.info(), step = Math.max(20, Math.min(200, info.mtu - 6)), out = new Uint8Array(info.cfgSize);
    for (let off = 0; off < out.length; off += step) {
      const n = Math.min(step, out.length - off);
      out.set(await this.request(OP.READ, [off & 255, off >> 8, n]), off);
    }
    return decodeConfig(out);
  }
  async writeConfig(cfg) {
    const blob = encodeConfig(cfg), step = 180;
    await this.request(OP.WBEGIN, [blob.length & 255, blob.length >> 8]);
    for (let off = 0; off < blob.length; off += step) await this.request(OP.WCHUNK, [off & 255, off >> 8, ...blob.subarray(off, off + step)]);
    await this.request(OP.WCOMMIT);   // throws ProtoError(2, message) when the firmware rejects the config
  }
  // Firmware update. Chunks are streamed a few at a time without waiting for each answer (the board answers every one); a refused or lost
  // chunk makes the stream continue from what the board already has. `onProgress(done, total)`; `signal` (AbortSignal) cancels.
  async ota(image, { onProgress, signal, window = 6, stallMs = 3000 } = {}) {
    const info = this.info_ || await this.info(), total = image.length;
    if (!info.otaMax) throw new Error('this firmware cannot be updated over Bluetooth');
    if (total > info.otaMax) throw new Error('image too big');
    const chunk = Math.max(16, Math.min(238, info.mtu - 3 - 6));
    await this.request(OP.OBEGIN, [total & 255, (total >> 8) & 255, (total >> 16) & 255, total >>> 24]);
    let acked = 0, next = 0, rewinds = 0; const inflight = new Map();   // seq -> promise of the answer
    const u32 = (r, o) => (r[o] | (r[o + 1] << 8) | (r[o + 2] << 16) | (r[o + 3] << 24)) >>> 0;
    try {
      while (acked < total) {
        if (signal && signal.aborted) throw new Error('cancelled');
        while (next < total && inflight.size < window) {
          this.seq = (this.seq + 1) & 0xFF; const seq = this.seq, n = Math.min(chunk, total - next);
          const frame = new Uint8Array(6 + n); frame[0] = OP.OCHUNK; frame[1] = seq; new DataView(frame.buffer).setUint32(2, next, true); frame.set(image.subarray(next, next + n), 6);
          inflight.set(seq, new Promise((res) => this.multi.set(seq, res)));
          await this.t.write(frame, true);
          next += n;
        }
        let timer; const stall = new Promise((res) => { timer = setTimeout(() => res(null), stallMs); });
        const first = await Promise.race([stall, ...[...inflight.entries()].map(([seq, p]) => p.then((r) => ({ seq, r })))]);
        clearTimeout(timer);
        let rewind = !first;
        if (first) {
          inflight.delete(first.seq);
          const st = first.r[2];
          if (st === 0) acked = Math.max(acked, u32(first.r, 3));
          else if (st === 4 && first.r.length >= 7) { acked = Math.max(acked, u32(first.r, 3)); rewind = true; }
          else throw new ProtoError(st, st === 3 ? 'the board could not write the flash' : 'the board refused the update');
        }
        if (rewind) { for (const seq of inflight.keys()) this.multi.delete(seq); inflight.clear(); next = acked; rewinds++; if (rewinds > 50) throw new Error('too many lost chunks'); }
        if (onProgress) onProgress(acked, total);
      }
      await this.request(OP.OEND, [], 15000);   // the board checks the image, then restarts
    } catch (e) {
      for (const seq of inflight.keys()) this.multi.delete(seq);
      try { await this.request(OP.OABORT); } catch (x) { /* link may be gone */ }
      throw e;
    }
    return { rewinds };
  }
  // Drives a free pin for a while (docs/protocol.md LED_TEST): mode 1 = plain GPIO at level a (raw, no polarity), mode 2 = one WS2812 shows r g b with colour order a, mode 0 = stop.
  ledTest(mode, gpio, a = 0, r = 0, g = 0, b = 0, ms = 1000) { return this.request(OP.LED_TEST, [mode, gpio, a, r, g, b, ms & 255, ms >> 8]); }
  // ---- infrared signals (docs/protocol.md IR_*). slot IR_DRAFT = the signal learned last. A signal is { name, carrier (kHz, 0 = none), raw: [mark, space, ...] in microseconds }.
  async irMeta(slot) {
    const d = await this.request(OP.IR_META, [slot]);
    let name = ''; for (let i = 3; i < 3 + IR_NAMELEN && d[i]; i++) name += String.fromCharCode(d[i]);
    return { slot, n: d[0] | (d[1] << 8), carrier: d[2], name };
  }
  async irList() { const out = []; for (let s = 0; s < NIR; s++) out.push(await this.irMeta(s)); return out; }
  async irRead(slot, n) {
    const info = this.info_ || await this.info(), per = Math.max(10, Math.min(100, (info.mtu - 3 - 3) >> 1)), raw = [];
    for (let first = 0; first < n; first += per) {
      const k = Math.min(per, n - first), d = await this.request(OP.IR_READ, [slot, first & 255, first >> 8, k]);
      for (let i = 0; i < k; i++) raw.push(d[2 * i] | (d[2 * i + 1] << 8));
    }
    return raw;
  }
  async irGet(slot) { const m = await this.irMeta(slot); return { ...m, raw: m.n ? await this.irRead(slot, m.n) : [] }; }
  async irWrite(slot, name, carrier, raw) {
    const info = this.info_ || await this.info(), per = Math.max(10, Math.min(100, (info.mtu - 3 - 2 - 3) >> 1));
    await this.request(OP.IR_WBEGIN, [slot, raw.length & 255, raw.length >> 8, carrier, ...nameBytes(name)]);
    for (let first = 0; first < raw.length; first += per) {
      const part = raw.slice(first, first + per), pl = [];
      for (const v of part) pl.push(v & 255, v >> 8);
      await this.request(OP.IR_WCHUNK, [first & 255, first >> 8, ...pl]);
    }
    await this.request(OP.IR_WCOMMIT);
  }
  irDelete(slot) { return this.request(OP.IR_DELETE, [slot]); }
  irSend(slot) { return this.request(OP.IR_SEND, [slot]); }
  irLearn(on) { return this.request(OP.IR_LEARN, [on ? 1 : 0]); }
  async irPoll() { const d = await this.request(OP.IR_POLL); return { state: d[0], n: d[1] | (d[2] << 8), carrier: d[3] }; }   // state: 0 idle, 1 listening, 2 got a signal, 3 gave up
  irSave(slot, name) { return this.request(OP.IR_SAVE, [slot, ...nameBytes(name)]); }
  monitor(on, pull = 1) { return this.request(OP.MONITOR, [on ? 1 : 0, pull]); }
  factoryReset() { return this.request(OP.FACTORY); }
  reboot() { return this.request(OP.REBOOT); }
  forgetHosts() { return this.request(OP.FORGET); }
  close() { return this.t.close(); }
}

// Web Bluetooth transport. `bluetooth` is navigator.bluetooth.
export async function connectBle(bluetooth, onDisconnect) {
  const dev = await bluetooth.requestDevice({ filters: [{ services: [UUID.svc] }] });
  dev.addEventListener('gattserverdisconnected', () => onDisconnect && onDisconnect());
  const server = await dev.gatt.connect(), svc = await server.getPrimaryService(UUID.svc);
  const cmd = await svc.getCharacteristic(UUID.cmd), evt = await svc.getCharacteristic(UUID.evt);
  let cb = () => {};
  evt.addEventListener('characteristicvaluechanged', (e) => cb(new Uint8Array(e.target.value.buffer.slice(e.target.value.byteOffset, e.target.value.byteOffset + e.target.value.byteLength))));
  await evt.startNotifications();   // starting notifications opens the config session (HID output pauses)
  const t = { write: (b, noResponse) => (noResponse ? cmd.writeValueWithoutResponse(b) : cmd.writeValueWithResponse(b)), onNotify: (f) => { cb = f; }, close: async () => { try { await evt.stopNotifications(); } catch (e) { /* already gone */ } dev.gatt.disconnect(); }, name: dev.name };
  return new Device(t);
}
