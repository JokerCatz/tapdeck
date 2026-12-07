// Tiny i18n: English is the source of truth, every other language falls back to it, then to the key itself.
import en from './lang/en.js';
import zhTW from './lang/zh-TW.js';

export const LANGS = { en, 'zh-TW': zhTW };
let lang = 'en';
export const getLang = () => lang;

// Choice order: ?lang=, a saved choice, the browser's language list (any Chinese gets Traditional: Simplified readers cope with it much
// better than with English), otherwise English.
export function detectLang(search = '', saved = null, navLangs = []) {
  const q = new URLSearchParams(search).get('lang');
  if (q && LANGS[q]) return q;
  if (saved && LANGS[saved]) return saved;
  for (const l of navLangs) {
    const x = String(l).toLowerCase();
    if (x.startsWith('en')) return 'en';
    if (x.startsWith('zh')) return 'zh-TW';
  }
  return 'en';
}

export function t(key, vars) {
  let s = LANGS[lang][key];
  if (s === undefined) { s = en[key]; if (s === undefined) { console.warn('i18n: missing key', key); return key; } }
  return vars ? s.replace(/\{(\w+)\}/g, (m, k) => (vars[k] !== undefined ? vars[k] : m)) : s;
}

export function setLang(l) {
  lang = LANGS[l] ? l : 'en';
  if (typeof document !== 'undefined') { document.documentElement.lang = lang === 'zh-TW' ? 'zh-Hant-TW' : 'en'; document.title = t('app.title'); }
}

// Static markup: data-i18n (text), data-i18n-html (dictionary text that contains tags, never user data), data-i18n-label (aria-label).
export function applyStatic(root = document) {
  for (const e of root.querySelectorAll('[data-i18n]')) e.textContent = t(e.dataset.i18n);
  for (const e of root.querySelectorAll('[data-i18n-html]')) e.innerHTML = t(e.dataset.i18nHtml);
  for (const e of root.querySelectorAll('[data-i18n-label]')) e.setAttribute('aria-label', t(e.dataset.i18nLabel));
}
