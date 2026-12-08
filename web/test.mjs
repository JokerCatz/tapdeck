// node web/test.mjs [blob.bin]: codec round trip and a cross-check against a blob produced by the firmware's own C code.
import fs from 'node:fs';
import { decodeConfig, encodeConfig, emptyConfig, makeBackup, parseBackup, crc32, CFG_SIZE, Device, ProtoError, ACT, parseImage } from './tapdeck.js';
let fail = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fail++; };
const eq = (a, b) => JSON.stringify(a) === JSON.stringify(b);

ok(crc32(new TextEncoder().encode('123456789')) === 0xCBF43926, 'crc32 check value');
const e = emptyConfig(); e.name = 'bench'; e.keymap[0][3] = { type: ACT.KEY, param: 0x0204 }; e.pins[9].role = 1;
const enc = encodeConfig(e);
ok(enc.length === CFG_SIZE, 'encoded size is 972');
ok(eq(decodeConfig(enc), e), 'encode -> decode round trip');
const bad = enc.slice(); bad[100] ^= 1;
ok((() => { try { decodeConfig(bad); } catch (x) { return /CRC/.test(x.message); } })(), 'a flipped bit is caught by the CRC');
const back = parseBackup(makeBackup(e, '0.1'), 'keepme');
ok(back.name === 'keepme' && back.keymap[0][3].param === 0x0204, 'restore keeps the device name and the rest');

if (process.argv[2]) {   // blob written by the C firmware code: the JS codec must read it and write the same bytes back
  const fw = new Uint8Array(fs.readFileSync(process.argv[2])), c = decodeConfig(fw);
  ok(c.name === 'jsxcheck' && c.keymap[1][3].type === ACT.KEY && c.keymap[1][3].param === 0x0205 && c.analog[2].max === 3000 && c.layout.cols === 3 && c.layout.pos[9][1] === 2 && c.pins[4].name === 'Vol', 'firmware blob decodes to the expected values');
  ok(Buffer.compare(Buffer.from(encodeConfig(c)), Buffer.from(fw)) === 0, 'JS re-encodes the firmware blob byte for byte');
}

// protocol client against a small in-memory fake of the firmware side
function fakeDevice() {
  let notify = () => {}, stage = null, got = 0, stored = encodeConfig(e), seen = [], ota = null, done = null, dropNext = 0;
  const reply = (op, seq, st, data = []) => setTimeout(() => notify(Uint8Array.from([op | 0x80, seq, st, ...data])), 0);
  const t = {
    onNotify: (f) => { notify = f; }, close: async () => {}, seen, drop: (n) => { dropNext = n; }, finished: () => done,
    write: async (f) => {
      const op = f[0], seq = f[1], p = f.subarray(2); seen.push(op);
      if (op === 1) { const fw = [...'0.1'].map((c) => c.charCodeAt(0)); reply(op, seq, 0, [1, CFG_SIZE & 255, CFG_SIZE >> 8, 13, 4, 39, 0, 1, fw.length, ...fw, ...Array.from({ length: 13 }, (_, i) => [i < 11 ? i : i === 11 ? 20 : 21, i < 5 ? i : 255, 0]).flat(), 0, 0x10, 0, 0]); }   // update slot: 4096 bytes
      else if (op === 2) reply(op, seq, 0, stored.subarray(p[0] | (p[1] << 8), (p[0] | (p[1] << 8)) + p[2]));
      else if (op === 3) { stage = new Uint8Array(p[0] | (p[1] << 8)); got = 0; reply(op, seq, 0); }
      else if (op === 4) { stage.set(p.subarray(2), p[0] | (p[1] << 8)); got += p.length - 2; reply(op, seq, 0); }
      else if (op === 5) { try { decodeConfig(stage); stored = stage; reply(op, seq, 0); } catch (x) { reply(op, seq, 2, [...new TextEncoder().encode(x.message)]); } }
      else if (op === 6) { reply(op, seq, 0); setTimeout(() => notify(Uint8Array.from([0x40, 0, 0xFF, 0x1F, 0x00, 0x00, 0x01, 0x00, 0x20, 0x01, 0x00, 0, 0, 0, 0, 0, 0])), 5); }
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
ok(live && live.levels === 0x1FFF && live.pressed === 0 && live.layers === 1 && live.adc[0] === 0x2000 && live.adc[1] === 1, 'live frame parsed');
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
  const w = b.slice(); w[12] = 9; let err = ''; try { parseImage(w); } catch (x) { err = x.message; }
  ok(/different chip/.test(err), 'an image for another chip is recognised');
  let e2 = ''; try { parseImage(new Uint8Array(500)); } catch (x) { e2 = x.message; }
  ok(/not an ESP32/.test(e2), 'a random file is recognised');
}


// the published firmware: latest.json must describe the .bin next to it (written by tools/release.sh)
import crypto from 'node:crypto'; import { cmpVersion } from './tapdeck.js';
if (fs.existsSync('firmware/latest.json')) {
  const j = JSON.parse(fs.readFileSync('firmware/latest.json')), bin = fs.readFileSync('firmware/' + j.file), img = parseImage(new Uint8Array(bin));
  ok(/^\d{4}\.\d{2}\.\d{2}\.\d+$/.test(j.version), 'published version looks like YYYY.MM.DD.N');
  ok(img.version === j.version && img.project === 'tapdeck' && bin.length === j.size && crypto.createHash('sha256').update(bin).digest('hex') === j.sha256, 'latest.json matches the .bin (version in the image, size, sha256)');
}
ok(cmpVersion('2026.12.08.2', '2026.12.08.10') === -1 && cmpVersion('2026.12.09.1', '2026.12.08.9') === 1 && cmpVersion('2026.12.08', '2026.12.08.1') === -1 && cmpVersion('0.2', '2026.12.08.1') === -1 && cmpVersion('1.2', '1.2') === 0, 'version compare: dates, several builds a day, old numbers');
console.log(fail ? `\n${fail} FAILED` : '\nALL PASS'); process.exit(fail ? 1 : 0);
