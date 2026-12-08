# Web page: phone layout and languages

Design came from a Fable-model review (see ROADMAP step 8). Key decisions:

- Mobile first, one stylesheet (`web/style.css`), breakpoints at 720 px (tabs move to the top) and 900 px (pin rows open, key editor becomes a side column).
- Frame: sticky header + message (with ✕), fixed unsaved bar above a bottom tab bar. Pins are expandable rows (role select stays in the collapsed row); analog calibration lives in its pin row. Layout is tap-to-place (no drag, no select per cell). Key editor is a non-modal bottom sheet with no text inputs.
- Rule: nothing asynchronous calls `render()`; live frames only repaint classes.
- Languages: English (`web/lang/en.js`, source of truth), Traditional Chinese (`web/lang/zh-TW.js`) and Simplified Chinese (`web/lang/zh-CN.js`), picked from a dropdown (Hardware-less intro card and the Device tab). `?lang=` > saved choice > browser list (zh-TW / HK / MO / Hant → zh-TW, other zh incl. a bare `zh` → zh-CN) > English; `<html lang>` is set to zh-Hant-TW / zh-Hans-CN so the right glyph variants are drawn. Strings are whole sentences with `{name}` placeholders, never concatenated. Keycap names and grid-cell labels stay language neutral.
- zh-TW glossary (Taiwan wording): 韌體, 連線, 配對, 腳位, 開發板, 類比, 校正, 防彈跳, 捨棄變更, 寫入開發板, 遊戲手把, 滑鼠, 檔案, 設定/預設, 重新啟動. Avoid 固件, 默认, 设置, 連接, 信息, 文件, 鼠标, 手柄, 模擬, 校準, 設備, 保存, 重啟 (checked by `web/i18n.test.mjs`).
- zh-CN glossary (mainland wording): 固件, 连接, 配对, 引脚, 开发板, 模拟, 校准, 防抖, 放弃更改, 写入开发板, 游戏手柄, 鼠标, 文件, 设置/默认, 重新启动. The test bans the Taiwan wording and traditional-only characters in it. It was drafted from zh-TW with OpenCC (tw2sp) and is maintained by hand; keep both Chinese files in step with `en.js`.
- Tests: `tools/webtest.sh` runs the codec/protocol tests, the dictionary test and a click-through at 1000 px/en, 390 px/en, 390 px/zh-TW and 390 px/zh-CN (no sideways overflow, no raw keys).
- Not verified: a real phone (Chrome chooser, bonding prompt, file pickers, keyboard over inputs, gesture-bar inset).

## Layer model

Four independent layers A..D plus one plane of **Fn hotkeys** shared by all layers (config format v2, see config-format.md).

- The Fn key is one button, stored as the Fn action on layers 0..3; the page keeps it consistent. Alone it does nothing (like Alt). While held, other keys run their Fn-hotkey action, whatever the layer.
- No transparency: an empty key does nothing.
- Layer actions: go to layer, previous/next layer (wrapping). Put them in the Fn hotkeys for Fn+key layer switching, or on normal keys.
- "Copy here" and "Empty this layer" start a layer from another one or from scratch.
