# Releasing

Firmware versions are dates: `YYYY.MM.DD.N` (N = 1, 2, ... for several builds on the same day).

`tools/release.sh` does the whole preparation:

1. picks the next version (today's date; N continues from `web/firmware/latest.json`) and writes it into `main/proto.h`,
2. runs the host tests, builds the firmware, copies it to `web/firmware/tapdeck.bin`,
3. writes `web/firmware/latest.json` (`version`, `date`, `file`, `size`, `sha256`),
4. runs `tools/webtest.sh` (which also checks that `latest.json` matches the .bin).

`tools/release.sh --publish` additionally commits, tags `vVERSION`, pushes and creates the GitHub release with the .bin attached.

GitHub Pages serves `web/firmware/` from the same origin as the config page, so the page can read `latest.json` and download `tapdeck.bin` (release assets on github.com cannot be fetched cross-origin by a page). After connecting, the page compares the board's version with `latest.json`; if the board is older it opens the Device tab with both versions and a "Download and update" button. A board whose settings format is too old for the page (config size differs) gets only the update card.
