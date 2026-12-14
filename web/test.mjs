// node web/test.mjs [blob.bin]: codec round trip and a cross-check against a blob produced by the firmware's own C code.
import fs from 'node:fs';
import { MIGRATIONS, DEFAULT_TEXT, decodeConfig, encodeConfig, emptyConfig, makeBackup, parseBackup, crc32, CFG_SIZE, Device, ProtoError, ACT, ROLE, parseImage, CHIPS, geom, convertConfig, setChip, LED, irDescribe, parseIrFile, makeIrFile, cleanIrName, IR_DRAFT, NIR } from './tapdeck.js';
import { mockDevice } from './mock.js';
import { BOARDS } from './boards.js';
import { detectLang } from './i18n.js';
let fail = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fail++; };
const eq = (a, b) => JSON.stringify(a) === JSON.stringify(b);

ok(crc32(new TextEncoder().encode('123456789')) === 0xCBF43926, 'crc32 check value');
// A version 5 blob (before the matrix) made from a current one: the layout the older tests slice and the migration reads.
const toV5 = (b6) => {
  const g = geom(b6[3]), n = g.npins, nb = g.nbtn, O = g.off, ns5 = 3 * n, ns6 = g.nsrc;
  const keymap = 34 + 15 * n, analog = keymap + 5 * ns5 * 3, layout = analog + 10 * n, text = layout + 2 + 2 * n, hold = text + 256, holdMs = hold + 5 * n * 3, analog2 = holdMs + n, size = analog2 + 9 * n;
  const o = new Uint8Array(size); o.set(b6.subarray(0, 34)); o.set(b6.subarray(38, O.keymap), 34); o[31] &= 0x0F;
  for (let l = 0; l < 5; l++) o.set(b6.subarray(O.keymap + l * ns6 * 3, O.keymap + l * ns6 * 3 + ns5 * 3), keymap + l * ns5 * 3);
  o.set(b6.subarray(O.analog, O.layout), analog); o.set(b6.subarray(O.layout, O.layout + 2 + 2 * n), layout); o.set(b6.subarray(O.text, O.text + 256), text);
  for (let l = 0; l < 5; l++) o.set(b6.subarray(O.hold + l * nb * 3, O.hold + l * nb * 3 + n * 3), hold + l * n * 3);
  o.set(b6.subarray(O.holdMs, O.holdMs + n), holdMs); o.set(b6.subarray(O.analog2, O.analog2 + 9 * n), analog2);
  o[2] = 5; new DataView(o.buffer).setUint16(4, size, true); new DataView(o.buffer).setUint32(6, crc32(o.subarray(10)), true);
  return o;
};
const e = emptyConfig(); e.name = 'bench'; e.keymap[0][3] = { type: ACT.KEY, param: 0x0204 }; e.pins[9].role = 1;
const enc = encodeConfig(e);
ok(enc.length === CFG_SIZE && CFG_SIZE === 3670, 'encoded size is 3670');
ok(eq(decodeConfig(enc), e), 'encode -> decode round trip');
{ const t = emptyConfig(); t.text = ['Hello:/_(x)~', 'z'.repeat(127)]; t.keymap[4][3] = { type: ACT.TYPE_TEXT, param: 1 };
  ok(eq(decodeConfig(encodeConfig(t)), t), 'text slots survive a round trip');
  ok(decodeConfig(encodeConfig(emptyConfig())).text[0] === DEFAULT_TEXT, 'slot 0 starts as the page address');
  // a version 2 file (the blob without the text slots) is migrated: same settings, default text, new size, valid CRC
  const old = new Uint8Array(972); old.set(toV5(encodeConfig(emptyConfig())).subarray(0, 972)); old[2] = 2; new DataView(old.buffer).setUint16(4, 972, true);
  const m = decodeConfig(old);
  ok(m.text[0] === DEFAULT_TEXT && m.text[1] === '' && m.name === 'tapdeck', 'a version 2 blob is migrated to 3');
  // a version 3 blob (1228 bytes) is migrated: no long presses, 250 ms, default analog speed
  const v3 = new Uint8Array(1228); v3.set(toV5(encodeConfig(emptyConfig())).subarray(0, 1228)); v3[2] = 3; new DataView(v3.buffer).setUint16(4, 1228, true);
  const m3 = decodeConfig(v3);
  ok(m3.hold.every((pl) => pl.every((a) => a.type === 0)) && m3.holdMs.every((x) => x === 25) && m3.analog2.every((x) => x.rate === 600) && m3.text[0] === DEFAULT_TEXT, 'a version 3 blob is migrated to 4');
  { const t4 = emptyConfig(); t4.hold[0][9] = { type: ACT.FN, param: 0 }; t4.holdMs[9] = 60; t4.analog2[4] = { rate: 1200, curve: 1, neg: { type: ACT.KEY, param: 4 }, pos: { type: ACT.KEY, param: 7 } }; t4.keymap[4][2] = { type: ACT.HOST, param: 2 };
    ok(eq(decodeConfig(encodeConfig(t4)), t4), 'long presses, host and analog settings survive a round trip'); }
  let thrown = false; try { decodeConfig(Uint8Array.from([0x54, 0x4B, 1, 0, 0, 0, 0, 0, 0, 0])); } catch (x) { thrown = /too old/.test(x.message); }
  ok(thrown, 'a version without a migration step is refused'); }
const bad = enc.slice(); bad[100] ^= 1;
ok((() => { try { decodeConfig(bad); } catch (x) { return /CRC/.test(x.message); } })(), 'a flipped bit is caught by the CRC');
const back = parseBackup(makeBackup(e, '0.1'), 'keepme');
ok(back.name === 'keepme' && back.keymap[0][3].param === 0x0204, 'restore keeps the device name and the rest');

{ const d = (...l) => detectLang('', null, l);
  ok(d('zh-TW') === 'zh-TW' && d('zh-HK') === 'zh-TW' && d('zh-Hant-MO') === 'zh-TW' && d('zh-CN') === 'zh-CN' && d('zh-Hans-SG') === 'zh-CN' && d('zh') === 'zh-CN' && d('en-US', 'zh-TW') === 'en' && d('fr', 'zh-TW') === 'zh-TW' && d('fr') === 'en', 'browser language detection: Traditional, Simplified, English');
  ok(detectLang('?lang=zh-CN', 'zh-TW', ['en']) === 'zh-CN' && detectLang('', 'zh-CN', ['en']) === 'zh-CN' && detectLang('?lang=xx', null, []) === 'en', 'language: query beats saved beats browser'); }

if (process.argv[2]) {   // blob written by the C firmware code: the JS codec must read it and write the same bytes back
  const fw = new Uint8Array(fs.readFileSync(process.argv[2])), c = decodeConfig(fw);
  ok(c.name === 'jsxcheck' && c.keymap[1][3].type === ACT.KEY && c.keymap[1][3].param === 0x0205 && c.analog[2].max === 3000 && c.layout.cols === 3 && c.layout.pos[9][1] === 2 && c.pins[4].name === 'Vol', 'firmware blob decodes to the expected values');
  ok(Buffer.compare(Buffer.from(encodeConfig(c)), Buffer.from(fw)) === 0, 'JS re-encodes the firmware blob byte for byte');
}

// chips: sizes, tables, round trips, migration from version 4, conversion between chips
{
  ok(geom(5).size === 3670 && geom(9).size === 5416 && geom(0).size === 4737 && geom(13).size === 4543 && geom(23).size === 4349, 'config sizes per chip match the firmware (3670 / 5416 / 4737 / 4543 / 4349)');
  for (const id of [5, 9, 0]) {
    const c = emptyConfig(id); c.name = 'x'; c.boot = id === 5 ? 9 : 255; c.led = { type: LED.WS2812, gpio: CHIPS[id].pins[3][0], low: false, order: 5, layer: false, flash: true, idle: true }; c.board = 7; c.irTx = CHIPS[id].pins[4][0]; c.irRx = id === 5 ? 255 : CHIPS[id].pins[5][0];
    c.pins[1] = { role: ROLE.BUTTON, pull: 1, invert: 0, debounce: 5, peer: 0, detent: 1, name: 'k' }; c.keymap[2][1] = { type: ACT.KEY, param: 9 };
    c.keymap[4][2 * CHIPS[id].pins.length + 1] = { type: ACT.KEY, param: 4 }; c.keymap[1][0] = { type: ACT.IR, param: (12 << 8) | 3 }; c.pins[2] = { role: ROLE.SWITCH, pull: 1, invert: 0, debounce: 5, peer: 2, detent: 1, name: 'sw' };
    const back = decodeConfig(encodeConfig(c));
    ok(eq(back, c) && encodeConfig(c).length === geom(id).size, `${CHIPS[id].name}: round trip incl. boot/LED/board fields`);
  }
  // the page's tables must agree with the firmware's main/pins.c
  const src = fs.readFileSync(new URL('../main/pins.c', import.meta.url), 'utf8');
  const parse = (txt) => [...txt.matchAll(/\{ (\d+), (-?\d+), ([SIR0]) \}/g)].map((m) => [+m[1], +m[2], { S: 1, I: 2, R: 4, 0: 0 }[m[3]]]);
  const blockOf = (macro) => { const i = src.search(new RegExp(`#(?:el)?if TDK_CHIP == TDK_CHIP_${macro}\\b`)); return parse(src.slice(i, src.indexOf('tdk_chip_defaults', i))); };
  ok(Object.entries({ ESP32S3: 9, ESP32C6: 13, ESP32C5: 23, ESP32: 0 }).every(([m, id]) => eq(CHIPS[id].pins, blockOf(m))), 'web chip tables equal main/pins.c (S3, C6, C5, ESP32)');
  const c3 = parse(src.slice(src.indexOf('#else'), src.indexOf('#endif', src.indexOf('#else'))));
  ok(eq(CHIPS[5].pins, c3), 'web chip table of the C3 equals main/pins.c');
  // version 4 blob (C3): an unused BOOT / LED slot becomes BOOT / LED, a used one keeps working as a key
  const v4 = (used9, used8) => { const c = emptyConfig(5); if (used9) c.pins[9].role = ROLE.BUTTON; if (used8) c.pins[8].role = ROLE.BUTTON; const b = toV5(encodeConfig(c)); b[2] = 4; b[3] = 0; b[11] = b[12] = b[13] = b[31] = 0; new DataView(b.buffer).setUint32(6, crc32(b.subarray(10)), true); return b; };
  let m = decodeConfig(v4(false, false)); ok(m.chip === 5 && m.boot === 9 && m.led.type === LED.GPIO && m.led.gpio === 8 && m.led.low, 'version 4 -> 5: BOOT and LED slots become BOOT / LED');
  m = decodeConfig(v4(true, true)); ok(m.boot === 255 && m.led.type === LED.NONE && m.pins[9].role === ROLE.BUTTON && m.pins[8].role === ROLE.BUTTON, 'version 4 -> 5: slots in use stay keys, BOOT / LED role dropped');
  // conversion by GPIO number
  const c = emptyConfig(5);
  c.pins[3] = { role: ROLE.BUTTON, pull: 1, invert: 0, debounce: 5, peer: 0, detent: 1, name: 'b' }; c.keymap[0][3] = { type: ACT.KEY, param: 4 };
  c.pins[5] = { role: ROLE.ENC_A, pull: 1, invert: 0, debounce: 1, peer: 6, detent: 4, name: 'enc' }; c.pins[6] = { role: ROLE.ENC_B, pull: 1, invert: 0, debounce: 1, peer: 5, detent: 4, name: '' };
  c.keymap[0][13 + 5] = { type: ACT.KEY, param: 7 }; c.pins[11] = { role: ROLE.BUTTON, pull: 1, invert: 0, debounce: 5, peer: 0, detent: 1, name: 'g20' };
  let r = convertConfig(c, 9);
  const s3 = geom(9), i3 = s3.gpios.indexOf(3), i5 = s3.gpios.indexOf(5), i6 = s3.gpios.indexOf(6);
  ok(r.cfg.chip === 9 && r.dropped.join() === '20' && r.cfg.pins[i3].role === ROLE.BUTTON && r.cfg.keymap[0][i3].param === 4, 'C3 -> S3: keys follow their GPIO, GPIO20 (USB on the S3) is reported');
  ok(r.cfg.pins[i5].peer === i6 && r.cfg.pins[i6].peer === i5 && r.cfg.keymap[0][s3.npins + i5].param === 7, 'C3 -> S3: encoder partners and CW/CCW sources are remapped');
  ok(eq(decodeConfig(encodeConfig(r.cfg)), r.cfg), 'a converted config encodes and decodes');
  r = convertConfig(c, 0); ok(r.dropped.includes(3) && r.dropped.includes(20) && !r.dropped.includes(5), 'C3 -> ESP32: GPIO3 (console) and GPIO20 do not exist there');
  ok(r.cfg.pins[geom(0).gpios.indexOf(5)].role === ROLE.UNUSED || r.cfg.pins[geom(0).gpios.indexOf(5)].role === ROLE.ENC_A, 'C3 -> ESP32: an encoder whose partner is missing is not left half-configured');
  // board catalog
  const nfiles = fs.readdirSync(new URL('../docs/boards', import.meta.url)).filter((f) => f.endsWith('.json')).length;
  ok(BOARDS.length === nfiles + 1, 'web/boards.js is current (run tools/mkboards.mjs after editing docs/boards)');
  ok(BOARDS.every((b) => CHIPS[b.chip] && (b.boot === 255 || CHIPS[b.chip].pins.some((p) => p[0] === b.boot)) && (b.led.type === 0 || CHIPS[b.chip].pins.some((p) => p[0] === b.led.gpio))), 'every board names a known chip and puts BOOT / LED on pins of that chip');
}

// protocol client against a small in-memory fake of the firmware side
function fakeDevice() {
  let notify = () => {}, stage = null, got = 0, stored = encodeConfig(e), seen = [], ota = null, done = null, dropNext = 0;
  const reply = (op, seq, st, data = []) => setTimeout(() => notify(Uint8Array.from([op | 0x80, seq, st, ...data])), 0);
  const t = {
    onNotify: (f) => { notify = f; }, close: async () => {}, seen, drop: (n) => { dropNext = n; }, finished: () => done,
    write: async (f) => {
      const op = f[0], seq = f[1], p = f.subarray(2); seen.push(op);
      if (op === 1) { const fw = [...'0.1'].map((c) => c.charCodeAt(0)); reply(op, seq, 0, [1, CFG_SIZE & 255, CFG_SIZE >> 8, 13, 4, 39, 0, 1, fw.length, ...fw, ...Array.from({ length: 13 }, (_, i) => [i < 11 ? i : i === 11 ? 20 : 21, i < 5 ? i : 255, 0]).flat(), 0, 0x10, 0, 0, 5, 0, 5]); }   // update slot: 4096 bytes, chip 5 (C3), 5 ADC channels
      else if (op === 2) reply(op, seq, 0, stored.subarray(p[0] | (p[1] << 8), (p[0] | (p[1] << 8)) + p[2]));
      else if (op === 3) { stage = new Uint8Array(p[0] | (p[1] << 8)); got = 0; reply(op, seq, 0); }
      else if (op === 4) { stage.set(p.subarray(2), p[0] | (p[1] << 8)); got += p.length - 2; reply(op, seq, 0); }
      else if (op === 5) { try { decodeConfig(stage); stored = stage; reply(op, seq, 0); } catch (x) { reply(op, seq, 2, [...new TextEncoder().encode(x.message)]); } }
      else if (op === 6) { reply(op, seq, 0); setTimeout(() => notify(Uint8Array.from([0x40, 0, 0xFF, 0x1F, 0, 0, 0, 0, 0, 0, 0x01, 0x00, 0x20, 0x01, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0])), 5); }
      else if (op === 10) { const sz = p[0] | (p[1] << 8) | (p[2] << 16); if (!sz || sz > 4096) reply(op, seq, 1); else { ota = { size: sz, next: 0, data: new Uint8Array(sz) }; reply(op, seq, 0); } }
      else if (op === 11) {
        const off = p[0] | (p[1] << 8) | (p[2] << 16), n = p.length - 4, le = (v) => [v & 255, (v >> 8) & 255, (v >> 16) & 255, 0];
        if (dropNext > 0 && off > 0) { dropNext--; return; }   // a chunk that never arrives: no answer at all
        if (!ota) reply(op, seq, 4);
        else if (off !== ota.next) reply(op, seq, 4, le(ota.next));
        else { ota.data.set(p.subarray(4), off); ota.next += n; reply(op, seq, 0, le(ota.next)); }
      }
      else if (op === 12) { if (ota && ota.next === ota.size) { done = ota.data; ota = null; reply(op, seq, 0); } else reply(op, seq, 4); }
      else if (op === 13) { ota = null; reply(op, seq, 0); }
      else reply(op, seq, 0);
    },
  };
  const dev = new Device(t); dev.fake = t; return dev;
}
const d = fakeDevice();
const info = await d.info();
ok(info.fw === '0.1' && info.npins === 13 && info.pins[11].gpio === 20 && info.pins[5].adc === -1 && info.pins[3].adc === 3, 'INFO decoded');
const c1 = await d.readConfig();
ok(eq(c1, e), 'READ in chunks reassembles the config');
c1.name = 'changed'; c1.pins[0].role = 4;
await d.writeConfig(c1);
ok(eq(await d.readConfig(), c1), 'WRITE then READ returns what was written');
const invalid = fakeDevice(); await invalid.info();
let thrown = null; try { await invalid.request(5); } catch (x) { thrown = x; }
ok(thrown instanceof ProtoError && thrown.status === 2, 'a rejected commit surfaces as ProtoError with the message');
let live = null; d.onLive = (f) => { live = f; }; await d.monitor(true, 1); await new Promise((r) => setTimeout(r, 20));
ok(live && live.levels === 0x1FFF && live.pressed === 0 && live.layers === 1 && live.adc.length === 5 && live.matrix === 0n && live.adc[0] === 0x2000 && live.adc[1] === 1, 'live frame parsed (u32 masks, one value per ADC channel)');
ok(info.chip === 5 && info.nadc === 5, 'INFO carries the chip id and the ADC channel count');
const [r1, r2, r3] = await Promise.all([d.info(), d.info(), d.info()]);
ok(r1.fw === r2.fw && r3.npins === 13, 'concurrent requests are serialized');
// firmware update: streamed chunks, one lost on the way, refused when too big
{
  const img = Uint8Array.from({ length: 3000 }, (_, i) => (i * 13 + 5) & 255), dev = fakeDevice(); await dev.info();
  ok(dev.info_.otaMax === 4096, 'INFO tells the size of the update slot');
  let last = 0; const r = await dev.ota(img, { onProgress: (a) => { last = a; }, stallMs: 100 });
  ok(Buffer.compare(Buffer.from(dev.fake.finished()), Buffer.from(img)) === 0 && last === 3000 && r.rewinds === 0, 'update streams in order and the board ends up with the exact image');
  const lossy = fakeDevice(); await lossy.info(); lossy.fake.drop(1);
  const r2 = await lossy.ota(img, { stallMs: 100 });
  ok(Buffer.compare(Buffer.from(lossy.fake.finished()), Buffer.from(img)) === 0 && r2.rewinds >= 1, `a lost chunk is recovered by rewinding (${r2.rewinds} rewind)`);
  let big = null; try { await fakeDevice().ota(new Uint8Array(5000)); } catch (x) { big = x; }
  ok(big !== null, 'an image bigger than the slot is not sent');
}
// image headers: what the page shows before flashing
{
  const b = new Uint8Array(0x120); b[0] = 0xE9; b[12] = 5; new DataView(b.buffer).setUint32(0x20, 0xABCD5432, true);
  b.set([...'0.2'].map((c) => c.charCodeAt(0)), 0x30); b.set([...'tapdeck'].map((c) => c.charCodeAt(0)), 0x50);
  ok(parseImage(b).version === '0.2' && parseImage(b).project === 'tapdeck', 'image header is read');
  ok(parseImage(b).chip === 5, 'image header tells the chip (C3)'); const s3 = b.slice(); s3[12] = 9; ok(parseImage(s3).chip === 9, 'an S3 image is recognised');
  const w = b.slice(); w[12] = 7; let err = ''; try { parseImage(w); } catch (x) { err = x.message; }
  ok(/does not support/.test(err), 'an image for an unsupported chip is refused');
  let e2 = ''; try { parseImage(new Uint8Array(500)); } catch (x) { e2 = x.message; }
  ok(/not an ESP32/.test(e2), 'a random file is recognised');
}


// the published firmware: latest.json must describe the .bin next to it (written by tools/release.sh)
// ---- version 7: infrared pins, selector switch, LED blink flags; infrared signals ----
{
  // v6 -> v7: a version 6 blob (no infrared bytes) opens with the pins and keys intact, no infrared pins, the new LED defaults
  const c = emptyConfig(5); c.name = 'old'; c.pins[1] = { role: ROLE.BUTTON, pull: 1, invert: 0, debounce: 5, peer: 0, detent: 1, name: 'k' }; c.keymap[0][1] = { type: ACT.KEY, param: 4 };
  const b7 = encodeConfig(c), g = geom(5), b6 = new Uint8Array(b7.length - 3); b6.set(b7.subarray(0, 36)); b6.set(b7.subarray(38, b7.length - 1), 36); b6[2] = 6; b6[31] &= 0x0F;
  new DataView(b6.buffer).setUint16(4, b6.length, true); new DataView(b6.buffer).setUint32(6, crc32(b6.subarray(10)), true);
  const m = decodeConfig(b6);
  ok(m.name === 'old' && m.irTx === 255 && m.irRx === 255 && m.led.layer && m.led.flash && !m.led.idle && m.pins[1].role === ROLE.BUTTON && m.keymap[0][1].param === 4, 'version 6 -> 7: infrared pins none, LED blink choices on, the rest intact');
  // the new fields round trip, and a chip change keeps the infrared pins that exist on the other chip
  const x = emptyConfig(5); x.irTx = 5; x.irRx = 6; x.led.idle = true; x.led.layer = false; x.keymap[0][1] = { type: ACT.IR, param: (20 << 8) | 7 }; x.pins[2] = { role: ROLE.SWITCH, pull: 1, invert: 0, debounce: 5, peer: 3, detent: 1, name: '' };
  ok(eq(decodeConfig(encodeConfig(x)), x), 'infrared pins, an IR action, a switch pin and the LED blink flags survive a round trip');
  const cv = convertConfig(x, 9);
  ok(cv.cfg.irTx === 5 && cv.cfg.irRx === 6 && cv.cfg.led.idle === true && cv.cfg.led.layer === false && cv.cfg.pins[geom(9).gpios.indexOf(2)].role === ROLE.SWITCH && cv.cfg.pins[geom(9).gpios.indexOf(2)].peer === 3, 'a chip change keeps the infrared pins, the LED choices and a switch position');
  const x2 = emptyConfig(5); x2.irTx = 20; const cv2 = convertConfig(x2, 0);
  ok(cv2.cfg.irTx === 255 && cv2.dropped.includes(20), 'an infrared pin the other chip does not have is dropped and reported');
  // infrared helpers
  const nec = (a, cmd) => { const r = [9000, 4500], w = (a | ((a ^ 255) << 8) | (cmd << 16) | ((cmd ^ 255) << 24)) >>> 0; for (let i = 0; i < 32; i++) r.push(560, (w >>> i) & 1 ? 1690 : 560); r.push(560); return r; };
  ok(irDescribe(nec(0x04, 0x08)) === 'NEC a=04 c=08' && irDescribe([9000, 2250, 560]) === 'NEC repeat' && irDescribe([1, 2, 3]) === 'RAW 3' && /long/.test(irDescribe(new Array(200).fill(500))), 'irDescribe: NEC, NEC repeat, raw');
  ok(cleanIrName('TV épower\x07 123456789012345678') === 'TV power 123456', 'signal names: printable ASCII, 15 characters');
  const file = makeIrFile([{ name: 'A', carrier: 38, raw: nec(1, 2) }]), got = parseIrFile(file);
  ok(got.length === 1 && got[0].name === 'A' && got[0].carrier === 38 && got[0].raw.length === 67, 'a tapdeck signals file is read back');
  const capsule = JSON.stringify({ sig: [{ id: 104, st: 1, khz: 38, n: 4, name: 'Left' }, { id: 105, st: 0, khz: 38, n: 4, name: '' }, { id: 106, st: 1, khz: 36, n: 4, name: 'Bad' }], raw: { 104: [9000, 4500, 560, 560], 105: [1, 2, 3, 4], 106: [9000, 4500, 70000, 560] }, rule: [] });
  const cap = parseIrFile(capsule);
  ok(cap.length === 1 && cap[0].name === 'Left' && cap[0].carrier === 38, 'the IR Capsule state file imports named signals only (drafts and unusable ones skipped)');
  let bad = false; try { parseIrFile('{"a":1}'); } catch (x) { bad = /no infrared/.test(x.message); }
  ok(bad, 'a file without signals is refused');
  // the protocol client against the demo board
  const dev = mockDevice(); const inf = await dev.info();
  ok(inf.nir === NIR && inf.irMax === 1200, 'INFO reports the infrared slots');
  let e5 = null; try { await dev.irLearn(true); } catch (x) { e5 = x; }
  ok(e5 instanceof ProtoError && e5.status === 4, 'learning without a receiver pin is refused (wrong state)');
  const cfg = await dev.readConfig(); cfg.irTx = 5; cfg.irRx = 6; await dev.writeConfig(cfg);
  await dev.irLearn(true);
  let st = await dev.irPoll(); ok(st.state === 1, 'learning: listening');
  await new Promise((r) => setTimeout(r, 800)); st = await dev.irPoll();
  ok(st.state === 2 && st.n === 67, 'learning: a signal was heard');
  const draft = await dev.irGet(IR_DRAFT); ok(irDescribe(draft.raw) === 'NEC a=04 c=08', 'the draft can be read back');
  await dev.irSave(3, 'TV power');
  const m3 = await dev.irMeta(3); ok(m3.name === 'TV power' && m3.n === 67 && (await dev.irRead(3, 67)).length === 67, 'saved into slot 4');
  await dev.irWrite(5, 'Imported', 36, nec(9, 9)); const m5 = await dev.irGet(5);
  ok(m5.name === 'Imported' && m5.carrier === 36 && eq(m5.raw, nec(9, 9)), 'a signal written in chunks reads back the same');
  await dev.irDelete(3); ok((await dev.irMeta(3)).n === 0, 'a deleted slot is empty');
  let e6 = null; try { await dev.irSend(3); } catch (x) { e6 = x; } ok(e6 instanceof ProtoError, 'sending an empty slot fails');
  await dev.irSend(5);
}
import crypto from 'node:crypto'; import { cmpVersion } from './tapdeck.js';
if (fs.existsSync('firmware/latest.json')) {
  const j = JSON.parse(fs.readFileSync('firmware/latest.json'));
  ok(/^\d+(\.\d+)*$/.test(j.version), 'published version is a dotted number');
  for (const [key, im] of Object.entries(j.images || {})) {
    const bin = fs.readFileSync('firmware/' + im.file), img = parseImage(new Uint8Array(bin)), chip = Object.values(CHIPS).find((c) => c.key === key);
    ok(chip && img.chip === chip.id && img.version === j.version && img.project === 'tapdeck' && bin.length === im.size && crypto.createHash('sha256').update(bin).digest('hex') === im.sha256, `latest.json matches ${im.file} (chip ${key}, version in the image, size, sha256)`);
  }
  ok(Object.keys(j.images || {}).length === Object.keys(CHIPS).length, 'latest.json lists an image for every supported chip');
}
ok(cmpVersion('2026.12.08.2', '2026.12.08.10') === -1 && cmpVersion('2026.12.09.1', '2026.12.08.9') === 1 && cmpVersion('2026.12.08', '2026.12.08.1') === -1 && cmpVersion('0.2', '2026.12.08.1') === -1 && cmpVersion('1.2', '1.2') === 0, 'version compare: dates, several builds a day, old numbers');

// ---- version 8: one key at a time ----
{
  const c = emptyConfig(5); c.name = 'v7'; c.pins[1] = { role: ROLE.BUTTON, pull: 1, invert: 0, debounce: 5, peer: 0, detent: 1, name: 'k' }; c.keymap[0][1] = { type: ACT.KEY, param: 4 };
  const b8 = encodeConfig(c), b7 = b8.slice(0, b8.length - 1); b7[2] = 7;
  new DataView(b7.buffer).setUint16(4, b7.length, true); new DataView(b7.buffer).setUint32(6, crc32(b7.subarray(10)), true);
  const m = decodeConfig(b7);
  ok(m.oneKey === false && m.name === 'v7' && m.keymap[0][1].param === 4, 'version 7 -> 8: one-key-at-a-time off, the rest intact');
  const x = emptyConfig(5); x.oneKey = true; const y = decodeConfig(encodeConfig(x));
  ok(y.oneKey === true && encodeConfig(x)[geom(5).off.flags] === 1 && encodeConfig(x).length === geom(5).size, 'the flag round trips and sits in the last byte');
  const z = emptyConfig(9); z.oneKey = true; ok(convertConfig(z, 5).cfg.oneKey === true, 'a chip change keeps the choice');
}
console.log(fail ? `\n${fail} FAILED` : '\nALL PASS'); process.exit(fail ? 1 : 0);
