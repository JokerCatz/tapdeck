# Releasing

Firmware versions are semantic-style numbers, starting at `0.1.0`. Pass the version to the script: `tools/release.sh 0.1.1 --publish`. Releases are meant to be rare; without an argument the script falls back to dates (`YYYY.MM.DD.N`), which is only for local test builds.

`tools/release.sh` does the whole preparation:

1. picks the next version (today's date; N continues from `web/firmware/latest.json`) and writes it into `main/proto.h`,
2. regenerates `web/boards.js`, runs the host tests, builds the firmware for **ESP32-C3, ESP32-S3 and ESP32** and copies the update images to `web/firmware/tapdeck-CHIP.bin` (the page sends one of these over Bluetooth),
3. writes `web/firmware/latest.json` (`version`, `date`, `images`: per chip `file`, `size`, `sha256`) and, outside the repo (`~/.cache/tapdeck/release`), one whole-flash factory image per chip (`tapdeck-CHIP-factory-VERSION.bin`, flash at address 0 with esptool on a blank board),
4. runs `tools/webtest.sh` (which also checks that `latest.json` matches every .bin and its chip).

`tools/release.sh --publish` additionally commits, tags `vVERSION`, pushes and creates the GitHub release with the three update images and the three factory images attached.

GitHub Pages serves `web/firmware/` from the same origin as the config page, so the page can read `latest.json` and download `tapdeck-CHIP.bin` for the connected board's chip (release assets on github.com cannot be fetched cross-origin by a page). After connecting, the page compares the board's version with `latest.json`; if the board is older it opens the Device tab with both versions and a "Download and update" button. A board whose settings format is too old for the page (config size differs) gets only the update card.
