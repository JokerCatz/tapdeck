// A pretend board for trying the page without hardware (open index.html?demo). It speaks the real protocol through the same Device class.
import { Device, emptyConfig, encodeConfig, decodeConfig, CFG_SIZE, ACT } from './tapdeck.js';

export function mockDevice(fwVersion = '9999.01.01.1', cfgSize = CFG_SIZE) {   // default: a build newer than any release
  const cfg = emptyConfig();
  cfg.name = 'demo-pad';
  Object.assign(cfg.pins[9], { role: 1, name: 'BOOT' }); cfg.keymap[0][9] = { type: ACT.KEY, param: 0x04 };
  Object.assign(cfg.pins[0], { role: 4, name: 'Stick' }); cfg.analog[0] = { target: 1, axis: 4, min: 0, max: 4095, center: 2048, dead: 64 };
  let ota = null, stored = encodeConfig(cfg), stage = null, notify = () => {}, timer = null, tick = 0;
  const fw = [...fwVersion].map((c) => c.charCodeAt(0));
  const gpios = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 21];
  const reply = (op, seq, st, data = []) => setTimeout(() => notify(Uint8Array.from([op | 0x80, seq, st, ...data])), 5);
  const frame = () => {   // pin 9 "pressed" for a moment every few seconds, pin 0 slowly sweeping
    tick++;
    const down = (tick % 40) > 33, levels = 0x1FFF & ~(down ? 1 << 9 : 0), adc = [Math.round(2048 + 2000 * Math.sin(tick / 15)), 4095, 4095, 4095, 4095];
    const f = new Uint8Array(17), v = new DataView(f.buffer); f[0] = 0x40; v.setUint16(2, levels, true); v.setUint16(4, down ? 1 << 9 : 0, true); f[6] = 1;
    adc.forEach((a, k) => v.setUint16(7 + 2 * k, a, true)); notify(f);
  };
  const t = {
    onNotify: (f) => { notify = f; }, close: async () => clearInterval(timer),
    write: async (f) => {
      const op = f[0], seq = f[1], p = f.subarray(2);
      if (op === 1) reply(op, seq, 0, [1, cfgSize & 255, cfgSize >> 8, 13, 4, 39, 0, 1, fw.length, ...fw, ...gpios.flatMap((g, i) => [g, i < 5 ? i : 255, g === 8 ? 3 : g === 9 ? 5 : g === 2 ? 1 : 0]), 0, 0, 0x1E, 0]);
      else if (op === 2) { const o = p[0] | (p[1] << 8); reply(op, seq, 0, stored.subarray(o, o + p[2])); }
      else if (op === 3) { stage = new Uint8Array(p[0] | (p[1] << 8)); reply(op, seq, 0); }
      else if (op === 4) { stage.set(p.subarray(2), p[0] | (p[1] << 8)); reply(op, seq, 0); }
      else if (op === 5) { try { decodeConfig(stage); stored = stage; reply(op, seq, 0); } catch (e) { reply(op, seq, 2, [...new TextEncoder().encode(e.message)]); } }
      else if (op === 6) { reply(op, seq, 0); clearInterval(timer); if (p[0]) timer = setInterval(frame, 100); }
      else if (op === 10) { ota = { size: p[0] | (p[1] << 8) | (p[2] << 16), next: 0 }; reply(op, seq, 0); }
      else if (op === 11 && ota) { const off = p[0] | (p[1] << 8) | (p[2] << 16), le = (v) => [v & 255, (v >> 8) & 255, (v >> 16) & 255, 0];
        if (off !== ota.next) reply(op, seq, 4, le(ota.next)); else { ota.next += p.length - 4; reply(op, seq, 0, le(ota.next)); } }
      else if (op === 12) { reply(op, seq, ota && ota.next === ota.size ? 0 : 4); ota = null; }
      else reply(op, seq, 0);
    },
  };
  t.name = 'demo-pad';
  return new Device(t);
}
