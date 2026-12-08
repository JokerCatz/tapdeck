// tapdeck config library: the config blob codec (docs/config-format.md) and the protocol client (docs/protocol.md).
// No DOM and no dependencies. The transport is a tiny interface, so the same code runs over Web Bluetooth, a mock, or the node tests.

export const UUID = {
  svc: '7e4f0001-9b2a-4c3d-8e1f-746170646563',
  cmd: '7e4f0002-9b2a-4c3d-8e1f-746170646563',
  evt: '7e4f0003-9b2a-4c3d-8e1f-746170646563',
};
export const NPINS = 13, NLAYERS = 4, NPLANES = 5, FN_PLANE = 4, NSRC = 39, CFG_SIZE = 972;   // planes 0..3 are the layers, plane 4 holds the Fn hotkeys
// Firmware versions are dates: YYYY.MM.DD.N (N = 1, 2, ... for several builds in one day). Older "0.2" style numbers compare fine too.
export function cmpVersion(a, b) {
  const x = String(a).split('.').map((n) => parseInt(n, 10) || 0), y = String(b).split('.').map((n) => parseInt(n, 10) || 0);
  for (let i = 0; i < Math.max(x.length, y.length); i++) { const d = (x[i] || 0) - (y[i] || 0); if (d) return d < 0 ? -1 : 1; }
  return 0;
}
export const PIN_GPIO = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 21];
export const ROLE = { UNUSED: 0, BUTTON: 1, ENC_A: 2, ENC_B: 3, ANALOG: 4 };
export const ACT = { NONE: 0, RESERVED: 1, KEY: 2, MOUSE: 3, WHEEL: 4, HWHEEL: 5, CONSUMER: 6, GP_BTN: 7, GP_HAT: 8, GP_AXIS: 9, FN: 10, LAYER_GO: 11, LAYER_STEP: 12 };
const OP = { INFO: 1, READ: 2, WBEGIN: 3, WCHUNK: 4, WCOMMIT: 5, MONITOR: 6, FACTORY: 7, REBOOT: 8, FORGET: 9, OBEGIN: 10, OCHUNK: 11, OEND: 12, OABORT: 13 };

// ---------- config blob ----------
let crcTable;
export function crc32(bytes) {
  if (!crcTable) { crcTable = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crcTable[n] = c >>> 0; } }
  let c = 0xFFFFFFFF;
  for (let i = 0; i < bytes.length; i++) c = crcTable[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

const OFF = { mode: 10, name: 14, pins: 34, keymap: 229, analog: 814, layout: 944 };

export function emptyConfig() {
  return {
    gamepadMode: 0, name: 'tapdeck',
    pins: Array.from({ length: NPINS }, () => ({ role: 0, pull: 0, invert: 0, debounce: 5, peer: 0, detent: 1, name: '' })),
    keymap: Array.from({ length: NPLANES }, () => Array.from({ length: NSRC }, () => ({ type: ACT.NONE, param: 0 }))),
    analog: Array.from({ length: NPINS }, () => ({ target: 0, axis: 0, min: 0, max: 4095, center: 2048, dead: 0 })),
    layout: { cols: 0, rows: 0, pos: Array.from({ length: NPINS }, () => [0xFF, 0xFF]) },
  };
}

// Older saved configs: MIGRATIONS[v] turns a blob of version v into version v + 1 (bytes in, bytes out, CRC and size fixed up by the step).
// Empty today: version 2 is the first released one. A format change adds its step here and bumps CFG_VERSION.
export const CFG_VERSION = 2;
export const MIGRATIONS = {};
export function migrateConfig(b) {
  while (b.length > 2 && b[2] < CFG_VERSION) {
    const step = MIGRATIONS[b[2]];
    if (!step) throw new Error(`config version ${b[2]} is too old to open`);
    b = step(b);
  }
  return b;
}

export function decodeConfig(b) {
  b = migrateConfig(b);
  if (b.length !== CFG_SIZE) throw new Error(`config must be ${CFG_SIZE} bytes, got ${b.length}`);
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  if (v.getUint16(0, true) !== 0x4B54) throw new Error('not a tapdeck config (bad magic)');
  if (b[2] !== CFG_VERSION) throw new Error(`unsupported config version ${b[2]}`);
  if (v.getUint16(4, true) !== CFG_SIZE) throw new Error('bad size field');
  if (v.getUint32(6, true) !== crc32(b.subarray(10))) throw new Error('CRC mismatch (file damaged)');
  const c = emptyConfig();
  c.gamepadMode = b[OFF.mode];
  let n = ''; for (let i = 0; i < 17 && b[OFF.name + i]; i++) n += String.fromCharCode(b[OFF.name + i]);
  c.name = n;
  for (let p = 0; p < NPINS; p++) {
    const o = OFF.pins + p * 15; let nm = '';
    for (let i = 0; i < 9 && b[o + 6 + i]; i++) nm += String.fromCharCode(b[o + 6 + i]);
    c.pins[p] = { role: b[o], pull: b[o + 1], invert: b[o + 2], debounce: b[o + 3], peer: b[o + 4], detent: b[o + 5], name: nm };
  }
  for (let l = 0; l < NPLANES; l++) for (let s = 0; s < NSRC; s++) {
    const o = OFF.keymap + (l * NSRC + s) * 3;
    c.keymap[l][s] = { type: b[o], param: v.getUint16(o + 1, true) };
  }
  for (let p = 0; p < NPINS; p++) {
    const o = OFF.analog + p * 10;
    c.analog[p] = { target: b[o], axis: b[o + 1], min: v.getUint16(o + 2, true), max: v.getUint16(o + 4, true), center: v.getUint16(o + 6, true), dead: v.getUint16(o + 8, true) };
  }
  c.layout.cols = b[OFF.layout]; c.layout.rows = b[OFF.layout + 1];
  for (let p = 0; p < NPINS; p++) c.layout.pos[p] = [b[OFF.layout + 2 + 2 * p], b[OFF.layout + 3 + 2 * p]];
  return c;
}

export function encodeConfig(c) {
  const b = new Uint8Array(CFG_SIZE), v = new DataView(b.buffer);
  v.setUint16(0, 0x4B54, true); b[2] = 2; v.setUint16(4, CFG_SIZE, true);
  b[OFF.mode] = c.gamepadMode;
  for (let i = 0; i < Math.min(16, c.name.length); i++) b[OFF.name + i] = c.name.charCodeAt(i);
  for (let p = 0; p < NPINS; p++) {
    const o = OFF.pins + p * 15, q = c.pins[p];
    b[o] = q.role; b[o + 1] = q.pull; b[o + 2] = q.invert; b[o + 3] = q.debounce; b[o + 4] = q.peer; b[o + 5] = q.detent;
    for (let i = 0; i < Math.min(8, q.name.length); i++) b[o + 6 + i] = q.name.charCodeAt(i);
  }
  for (let l = 0; l < NPLANES; l++) for (let s = 0; s < NSRC; s++) {
    const o = OFF.keymap + (l * NSRC + s) * 3, a = c.keymap[l][s];
    b[o] = a.type; v.setUint16(o + 1, a.param & 0xFFFF, true);
  }
  for (let p = 0; p < NPINS; p++) {
    const o = OFF.analog + p * 10, a = c.analog[p];
    b[o] = a.target; b[o + 1] = a.axis; v.setUint16(o + 2, a.min, true); v.setUint16(o + 4, a.max, true); v.setUint16(o + 6, a.center, true); v.setUint16(o + 8, a.dead, true);
  }
  b[OFF.layout] = c.layout.cols; b[OFF.layout + 1] = c.layout.rows;
  for (let p = 0; p < NPINS; p++) { b[OFF.layout + 2 + 2 * p] = c.layout.pos[p][0]; b[OFF.layout + 3 + 2 * p] = c.layout.pos[p][1]; }
  v.setUint32(6, crc32(b.subarray(10)), true);
  return b;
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
  if (v.getUint16(12, true) !== 5) throw new Error('this image is for a different chip (needs ESP32-C3)');
  if (v.getUint32(0x20, true) !== 0xABCD5432) throw new Error('no application description in the image');
  const str = (o, n) => { let t = ''; for (let i = 0; i < n && b[o + i]; i++) t += String.fromCharCode(b[o + i]); return t; };
  return { version: str(0x30, 32), project: str(0x50, 32), date: str(0x80, 16) + ' ' + str(0x70, 16), size: b.length };
}

// ---------- protocol client ----------
export class ProtoError extends Error { constructor(status, msg) { super(msg); this.status = status; } }
const STATUS = ['ok', 'bad request', 'invalid config', 'storage error', 'wrong state'];

export function parseLive(f) {
  const v = new DataView(f.buffer, f.byteOffset, f.byteLength);
  return { levels: v.getUint16(2, true), pressed: v.getUint16(4, true), layers: f[6], adc: [0, 1, 2, 3, 4].map((k) => v.getUint16(7 + 2 * k, true)) };
}

// transport: { write(Uint8Array): Promise, onNotify(cb(Uint8Array)), close() }
export class Device {
  constructor(transport) {
    this.t = transport; this.seq = 0; this.pending = null; this.chain = Promise.resolve(); this.multi = new Map(); this.onLive = null; this.info_ = null;
    transport.onNotify((b) => this._rx(b));
  }
  _rx(b) {
    if (b[0] === 0x40) { if (this.onLive && b.length >= 17) this.onLive(parseLive(b)); return; }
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
    this.info_ = { proto: d[0], cfgSize: v.getUint16(1, true), npins: d[3], nlayers: d[4], nsrc: d[5], mtu: v.getUint16(6, true), fw: new TextDecoder().decode(d.subarray(9, 9 + fwlen)), pins, otaMax: d.length >= po + 4 ? v.getUint32(po, true) : 0 };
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
