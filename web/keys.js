// Names for the action editor: HID keyboard usages, consumer usages, gamepad axes, and short labels for the grid cells.
import { ACT } from './tapdeck.js';

export const KEYS = [];   // [usage, label]
const add = (u, l) => KEYS.push([u, l]);
for (let i = 0; i < 26; i++) add(4 + i, String.fromCharCode(65 + i));
'1234567890'.split('').forEach((c, i) => add(30 + i, c));
[[40, 'Enter'], [41, 'Esc'], [42, 'Bksp'], [43, 'Tab'], [44, 'Space'], [45, '-'], [46, '='], [47, '['], [48, ']'], [49, '\\'], [51, ';'], [52, "'"], [53, '`'], [54, ','], [55, '.'], [56, '/'], [57, 'Caps']].forEach(([u, l]) => add(u, l));
for (let i = 1; i <= 12; i++) add(57 + i, 'F' + i);
[[70, 'PrtSc'], [71, 'ScrLk'], [72, 'Pause'], [73, 'Ins'], [74, 'Home'], [75, 'PgUp'], [76, 'Del'], [77, 'End'], [78, 'PgDn'], [79, '→'], [80, '←'], [81, '↓'], [82, '↑'], [83, 'NumLk'], [101, 'Menu']].forEach(([u, l]) => add(u, l));
for (let i = 0; i < 10; i++) add(89 + i, 'KP' + ((i + 1) % 10));   // keypad 1..9, 0
[[88, 'KPEnter'], [99, 'KP.'], [87, 'KP+'], [86, 'KP-'], [85, 'KP*'], [84, 'KP/']].forEach(([u, l]) => add(u, l));
for (let i = 13; i <= 24; i++) add(104 + i - 13, 'F' + i);
[[224, 'LCtrl'], [225, 'LShift'], [226, 'LAlt'], [227, 'LGui'], [228, 'RCtrl'], [229, 'RShift'], [230, 'RAlt'], [231, 'RGui']].forEach(([u, l]) => add(u, l));
export const keyGroup = (u) => (u >= 4 && u <= 29 ? 'letters' : u >= 30 && u <= 39 ? 'digits' : u >= 58 && u <= 69 || u >= 104 && u <= 115 ? 'function' : u >= 70 && u <= 82 || u === 101 ? 'nav' : u >= 84 && u <= 99 ? 'keypad' : u >= 224 ? 'modifiers' : 'basic');
export const keyName = (u) => (KEYS.find((k) => k[0] === u) || [0, '0x' + u.toString(16)])[1];

export const MODS = [[1, 'Ctrl', '⌃'], [2, 'Shift', '⇧'], [4, 'Alt', '⌥'], [8, 'Gui', '⌘']];   // low nibble = left, +0x10 = the right-hand ones

// Media / system keys: [usage, id (dictionary key cons.<id>), short label for grid cells]
export const CONSUMER = [
  [0xCD, 'playpause', '⏯'], [0xB5, 'next', 'Next'], [0xB6, 'prev', 'Prev'], [0xB7, 'stop', 'Stop'], [0xB8, 'eject', 'Eject'],
  [0xE9, 'volup', 'Vol+'], [0xEA, 'voldown', 'Vol−'], [0xE2, 'mute', 'Mute'], [0x6F, 'brup', 'Bri+'], [0x70, 'brdown', 'Bri−'],
  [0x192, 'calc', 'Calc'], [0x18A, 'mail', 'Mail'], [0x183, 'media', 'Media'], [0x223, 'bhome', 'Home'], [0x224, 'bback', 'Back'],
  [0x225, 'bfwd', 'Fwd'], [0x227, 'brefresh', 'Refr'], [0x221, 'bsearch', 'Find'], [0x30, 'power', 'Power'],
];
export const AXES = ['lx', 'ly', 'rx', 'ry', 'lt', 'rt'];   // dictionary key axis.<id>
export const MOUSE_BTNS = [['left', 'L'], ['right', 'R'], ['middle', 'M'], ['back', 'B'], ['fwd', 'F']];   // [dictionary key mbtn.<id>, cell letter]
export const HAT = [[1, '↑'], [2, '→'], [4, '↓'], [8, '←']];
// Xbox names of gamepad buttons 1..11 (XInput mode); the rest have no place on that pad
export const XBOX_BUTTONS = ['A', 'B', 'X', 'Y', 'LB', 'RB', 'View', 'Menu', 'Xbox', 'LS', 'RS'];

export const ACTION_TYPES = [   // [type, id (dictionary key act.<id>)]
  [ACT.NONE, 'none'], [ACT.KEY, 'key'], [ACT.MOUSE, 'mouse'], [ACT.WHEEL, 'wheel'], [ACT.HWHEEL, 'hwheel'],
  [ACT.CONSUMER, 'consumer'], [ACT.GP_BTN, 'gpbtn'], [ACT.GP_HAT, 'gphat'], [ACT.GP_AXIS, 'gpaxis'], [ACT.LAYER_GO, 'go'], [ACT.LAYER_STEP, 'step'], [ACT.IR, 'ir'], [ACT.TYPE_TEXT, 'text'], [ACT.HOST, 'host'],   // 'ir' is offered when the board has an infrared transmit pin; 'text' and 'host' are offered in the Fn plane only
];

const s8 = (p) => ((p & 0xFF) << 24) >> 24;
// Short text for a grid cell.
export function actionLabel(a) {
  const p = a.param;
  switch (a.type) {
    case ACT.NONE: return '✕';
    case ACT.KEY: {
      const m = (p >> 8) & 0xFF, mods = MODS.map(([bit, , sym]) => (m & bit || m & (bit << 4) ? sym : '')).join('');
      return mods + ((p & 0xFF) ? keyName(p & 0xFF) : '');
    }
    case ACT.MOUSE: return 'M' + MOUSE_BTNS.map((n, i) => (p >> i) & 1 ? n[1] : '').join('');
    case ACT.WHEEL: return s8(p) > 0 ? 'Whl↑' : 'Whl↓';
    case ACT.HWHEEL: return s8(p) > 0 ? 'Whl→' : 'Whl←';
    case ACT.CONSUMER: return (CONSUMER.find((c) => c[0] === p) || [0, '', '0x' + p.toString(16)])[2];
    case ACT.GP_BTN: return 'GP' + p;
    case ACT.IR: return 'IR' + ((p & 0xFF) + 1) + (p >> 8 ? '⟳' : '');
    case ACT.GP_HAT: return 'Hat' + HAT.map(([b, c]) => (p & b ? c : '')).join('');
    case ACT.GP_AXIS: return ['LX', 'LY', 'RX', 'RY', 'LT', 'RT'][p >> 8] + (s8(p) < 0 ? '−' : '+');
    case ACT.FN: return 'Fn';
    case ACT.LAYER_STEP: return p ? '▶L' : 'L◀';
    case ACT.HOST: return 'PC' + ((p & 3) + 1);
    case ACT.TYPE_TEXT: return 'Txt' + ((p & 1) + 1);
    case ACT.LAYER_GO: return '→' + 'ABCD'[p & 3];
    default: return '?';
  }
}
