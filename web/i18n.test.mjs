// Dictionary checks: same keys and placeholders in both languages, every key used by the page exists, no mainland wording in zh-TW.
import fs from 'node:fs';
import en from './lang/en.js';
import zhTW from './lang/zh-TW.js';
import zhCN from './lang/zh-CN.js';
let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const ph = (s) => [...s.matchAll(/\{(\w+)\}/g)].map((m) => m[1]).sort().join(',');
// Words of the other Chinese (and mainland / Taiwan glossary) that must not leak into a dictionary.
const BANNED = {
  'zh-TW': ['固件', '默认', '设置', '連接', '信息', '文件', '鼠标', '手柄', '模擬', '校準', '設備', '保存', '重啟'],
  'zh-CN': ['韌體', '滑鼠', '檔案', '預設', '腳位', '連線', '體', '設', '啟', '檔', '儲存', '藍牙', '裝置'],
};
for (const [name, zh] of [['zh-TW', zhTW], ['zh-CN', zhCN]]) {
  const miss = Object.keys(en).filter((k) => !(k in zh)), extra = Object.keys(zh).filter((k) => !(k in en));
  ok(!miss.length, `${name} has every English key` + (miss.length ? ': ' + miss.join(' ') : ''));
  ok(!extra.length, `${name} has no extra keys` + (extra.length ? ': ' + extra.join(' ') : ''));
  ok(Object.entries(zh).every(([k, v]) => v.trim()), `no empty ${name} values`);
  const badPh = Object.keys(en).filter((k) => k in zh && ph(en[k]) !== ph(zh[k]));
  ok(!badPh.length, `${name} placeholders match` + (badPh.length ? ': ' + badPh.join(' ') : ''));
  const hit = Object.entries(zh).filter(([, v]) => BANNED[name].some((b) => v.includes(b)));
  ok(!hit.length, `no foreign wording in ${name}` + (hit.length ? ': ' + hit.map((x) => x[0]).join(' ') : ''));
}
const src = fs.readFileSync('app.js', 'utf8') + fs.readFileSync('index.html', 'utf8');
const used = new Set([...src.matchAll(/\bt\('([\w.]+)'/g)].map((m) => m[1]).concat([...src.matchAll(/data-i18n(?:-html|-label)?="([^"]+)"/g)].map((m) => m[1])));
const dyn = ['act.', 'axis.', 'cons.', 'keygroup.', 'mbtn.', 'tab.', 'err.status.'];
const unknown = [...used].filter((k) => !k.endsWith('.') && !(k in en));
ok(!unknown.length, 'every key the page uses exists' + (unknown.length ? ': ' + unknown.join(' ') : ''));
const unused = Object.keys(en).filter((k) => !used.has(k) && !dyn.some((p) => k.startsWith(p)) && k !== 'app.title');
ok(!unused.length, 'every English key is used' + (unused.length ? ': ' + unused.join(' ') : ''));
const dynNeeded = [['act.', ['none','key','mouse','wheel','hwheel','consumer','gpbtn','gphat','gpaxis','go','step','ir']], ['axis.', ['lx','ly','rx','ry','lt','rt']]];
for (const [p, ids] of dynNeeded) ok(ids.every((i) => (p + i) in en), `dictionary covers ${p}*`);
process.exit(fails ? 1 : 0);
