// A pretend board for trying the page without hardware (open index.html?demo). It speaks the real protocol through the same Device class.
import { Device, emptyConfig, encodeConfig, decodeConfig, geom, ACT, NIR, IR_MAXRAW } from './tapdeck.js';

export function mockDevice(fwVersion = '9999.01.01.1', cfgSizeOverride = 0, chip = 5) {   // default: a build newer than any release, on an ESP32-C3
  const G = geom(chip), cfgSize = cfgSizeOverride || G.size, NP = G.npins, cfg = emptyConfig(chip);
  cfg.name = 'demo-pad';
  const bi = G.gpios.indexOf(chip === 5 ? 3 : 4);   // a key on a free pin (BOOT is not a key)
  Object.assign(cfg.pins[bi], { role: 1, name: 'Key' }); cfg.keymap[0][bi] = { type: ACT.KEY, param: 0x04 };
  Object.assign(cfg.pins[0], { role: 4, name: 'Stick' }); cfg.analog[0] = { target: 1, axis: 4, min: 0, max: 4095, center: 2048, dead: 64 };
  // infrared slots (and the draft in slot 255): name, carrier, raw timings; a learn request "hears" a NEC frame after a moment
  const irs = {}, nec = (a, c) => { const r = [9000, 4500], bits = (a | ((a ^ 255) << 8) | (c << 16) | ((c ^ 255) << 24)) >>> 0; for (let i = 0; i < 32; i++) r.push(560, (bits >>> i) & 1 ? 1690 : 560); r.push(560); return r; };
  let irState = 0, irTimer = null, irStage = null;
  let ota = null, stored = encodeConfig(cfg), stage = null, notify = () => {}, timer = null, tick = 0;
  const fw = [...fwVersion].map((c) => c.charCodeAt(0));
  const pinTable = G.C.pins;
  const reply = (op, seq, st, data = []) => setTimeout(() => notify(Uint8Array.from([op | 0x80, seq, st, ...data])), 5);
  const frame = () => {   // the key "pressed" for a moment every few seconds, pin 0 slowly sweeping
    tick++;
    const down = (tick % 40) > 33, all = NP >= 32 ? 0xFFFFFFFF : (2 ** NP) - 1, levels = (all - (down ? 2 ** bi : 0)) >>> 0, nadc = G.C.nadc;
    const f = new Uint8Array(19 + 2 * nadc), v = new DataView(f.buffer); f[0] = 0x40; v.setUint32(2, levels, true); v.setUint32(6, down ? 2 ** bi : 0, true); f[10] = 1;
    for (let k = 0; k < nadc; k++) v.setUint16(11 + 2 * k, k === 0 ? Math.round(2048 + 2000 * Math.sin(tick / 15)) : 4095, true);
    // a key matrix, if the stored config has one: the keys are pressed one after another, like a person testing them
    const mc = decodeConfig(stored), nr = mc.pins.filter((q) => q.role === 5).length, nc = mc.pins.filter((q) => q.role === 6).length;
    if (nr && nc && (tick % 40) > 33) { const n = Math.floor(tick / 40) % (nr * nc), k = Math.floor(n / nc) * 8 + (n % nc); v.setBigUint64(11 + 2 * nadc, 1n << BigInt(k), true); }
    notify(f);
  };
  const t = {
    onNotify: (f) => { notify = f; }, close: async () => clearInterval(timer),
    write: async (f) => {
      const op = f[0], seq = f[1], p = f.subarray(2);
      if (op === 1) reply(op, seq, 0, [1, cfgSize & 255, cfgSize >> 8, NP, 4, G.nsrc, 0, 1, fw.length, ...fw, ...pinTable.flatMap(([g, adc, fl]) => [g, adc & 255, fl]), 0, 0, 0x1E, 0, chip & 255, chip >> 8, G.C.nadc, NIR, IR_MAXRAW & 255, IR_MAXRAW >> 8]);
      else if (op === 2) { const o = p[0] | (p[1] << 8); reply(op, seq, 0, stored.subarray(o, o + p[2])); }
      else if (op === 3) { stage = new Uint8Array(p[0] | (p[1] << 8)); reply(op, seq, 0); }
      else if (op === 4) { stage.set(p.subarray(2), p[0] | (p[1] << 8)); reply(op, seq, 0); }
      else if (op === 5) { try { decodeConfig(stage); stored = stage; reply(op, seq, 0); } catch (e) { reply(op, seq, 2, [...new TextEncoder().encode(e.message)]); } }
      else if (op === 6) { reply(op, seq, 0); clearInterval(timer); if (p[0]) timer = setInterval(frame, 100); }
      else if (op === 14) reply(op, seq, p[0] > 2 || p[1] > 48 ? 1 : 0);
      else if (op === 10) { ota = { size: p[0] | (p[1] << 8) | (p[2] << 16), next: 0 }; reply(op, seq, 0); }
      else if (op === 11 && ota) { const off = p[0] | (p[1] << 8) | (p[2] << 16), le = (v) => [v & 255, (v >> 8) & 255, (v >> 16) & 255, 0];
        if (off !== ota.next) reply(op, seq, 4, le(ota.next)); else { ota.next += p.length - 4; reply(op, seq, 0, le(ota.next)); } }
      else if (op === 12) { reply(op, seq, ota && ota.next === ota.size ? 0 : 4); ota = null; }
      else if (op === 15) { const e = irs[p[0]], nm = [...(e ? e.name : '')].map((c) => c.charCodeAt(0)); reply(op, seq, p[0] > 15 && p[0] !== 255 ? 1 : 0, [e ? e.raw.length & 255 : 0, e ? e.raw.length >> 8 : 0, e ? e.carrier : 0, ...nm, ...new Array(16 - nm.length).fill(0)]); }
      else if (op === 16) { const e = irs[p[0]], first = p[1] | (p[2] << 8), n = p[3]; if (!e || first + n > e.raw.length) reply(op, seq, 1); else reply(op, seq, 0, e.raw.slice(first, first + n).flatMap((v) => [v & 255, v >> 8])); }
      else if (op === 17) { irStage = { slot: p[0], n: p[1] | (p[2] << 8), carrier: p[3], name: new TextDecoder().decode(p.subarray(4, 20)).replace(/\0.*$/, ''), raw: [] }; reply(op, seq, 0); }
      else if (op === 18) { for (let i = 2; i + 1 < p.length; i += 2) irStage.raw.push(p[i] | (p[i + 1] << 8)); reply(op, seq, 0); }
      else if (op === 19) { irs[irStage.slot] = { name: irStage.name, carrier: irStage.carrier, raw: irStage.raw }; reply(op, seq, irStage.raw.length === irStage.n ? 0 : 4); }
      else if (op === 20) { delete irs[p[0]]; reply(op, seq, 0); }
      else if (op === 21) reply(op, seq, irs[p[0]] ? 0 : 4);
      else if (op === 22) { clearTimeout(irTimer); if (p[0]) { if (decodeConfig(stored).irRx === 255) reply(op, seq, 4); else { irState = 1; irTimer = setTimeout(() => { irs[255] = { name: '', carrier: 38, raw: nec(0x04, 0x08) }; irState = 2; }, 600); reply(op, seq, 0); } } else { irState = 0; reply(op, seq, 0); } }
      else if (op === 23) reply(op, seq, 0, [irState, irs[255] ? irs[255].raw.length & 255 : 0, irs[255] ? irs[255].raw.length >> 8 : 0, 38]);
      else if (op === 24) { if (!irs[255]) reply(op, seq, 4); else { irs[p[0]] = { ...irs[255], name: new TextDecoder().decode(p.subarray(1, 17)).replace(/\0.*$/, '') }; reply(op, seq, 0); } }
      else reply(op, seq, 0);
    },
  };
  t.name = 'demo-pad';
  return new Device(t);
}
