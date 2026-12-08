#!/usr/bin/env python3
"""Protocol conformance test of the config service against a real board (docs/protocol.md). Needs only a PC with BlueZ + bleak:

    ~/.cache/tapdeck/venv/bin/python tools/test_config_ble.py ADDRESS [--serial /dev/serial/by-id/...]

The board must be paired with this PC first (BlueZ connects the HID profile on every connection and would otherwise wait for pairing).
It changes the stored config and finishes by writing the original one back. With --serial it also resets the board over its USB port and
checks the boot message to prove the config survives a reboot (reconnecting a bonded HID device after a reboot is unreliable in BlueZ).
"""
import asyncio, os, struct, subprocess, sys
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from tapdeck_client import *

failed = []
def check(cond, what):
    print(("PASS " if cond else "FAIL ") + what)
    if not cond:
        failed.append(what)

async def reconnect(addr, tries=20):
    """After a reboot BlueZ also tries to reconnect the bonded HID device itself; clear its attempt and retry."""
    for _ in range(tries):
        await asyncio.sleep(2)
        try:
            t = Tapdeck(addr)
            await asyncio.wait_for(t.__aenter__(), 25)
            return t
        except Exception:
            subprocess.run(["bluetoothctl", "disconnect", addr], capture_output=True)
    raise RuntimeError("board did not come back")

async def main(addr, serial):
    async with Tapdeck(addr) as t:
        inf = await t.info()
        G = geom(inf["npins"]); NSRC = G["nsrc"]; OFF_KEYMAP = G["keymap"]; OFF_LAYOUT = G["layout"]
        CHIPS = {  # chip id: (name, gpio table, adc channel count, boot gpio, led type, led gpio)
            5: ("ESP32-C3", [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 21], 5, 9, 1, 8),
            9: ("ESP32-S3", list(range(0, 19)) + [21] + list(range(38, 49)), 10, 0, 0, 0xFF),
            0: ("ESP32", [0, 2, 4, 5, 12, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33, 34, 35, 36, 39], 8, 0, 0, 0xFF),
        }
        name, gpios, nadc, bootg, ledt, ledg = CHIPS[inf["chip"]]
        print("chip:", name)
        check(inf["proto"] == 1 and inf["nlayers"] == NLAYERS and inf["nsrc"] == NSRC, f"INFO {inf['fw']} mtu={inf['mtu']}")
        check([p[0] for p in inf["pins"]] == gpios, "pin table gpio numbers")
        check(inf["nadc"] == nadc and all(p[1] < nadc for p in inf["pins"]), "ADC channels fit the chip's ADC1")
        cfg = await t.read_config()
        check(len(cfg) == inf["size"] and struct.unpack_from("<HBBH", cfg) == (0x4B54, 6, inf["chip"], inf["size"]) and inf["size"] == G["size"], f"config header (version 6, chip {name}, {inf['size']} bytes)")
        check(cfg[11] == bootg and cfg[12] == ledt and cfg[13] == ledg, "BOOT / LED defaults of the chip")
        check(struct.unpack_from("<I", cfg, OFF_CRC)[0] == zlib.crc32(bytes(cfg[10:])) & 0xFFFFFFFF, "stored CRC matches")
        orig = bytes(cfg)

        new = bytearray(cfg)
        new[OFF_NAME:OFF_NAME + 17] = b"bench1".ljust(17, b"\0")
        struct.pack_into("<BH", new, OFF_KEYMAP + (0 * NSRC + 3) * 3, 2, 0x0005)        # layer 0, source 3 = key 'b'
        new[OFF_LAYOUT] = 3; new[OFF_LAYOUT + 1] = 12                                    # a 3 x 12 grid
        new[OFF_LAYOUT + 2 + 2 * 9] = 1; new[OFF_LAYOUT + 3 + 2 * 9] = 0                  # BOOT key at col 1, row 0
        finalize(new)
        st, msg = await t.write_config(new)
        check(st == 0, f"valid config committed (status {st} {msg})")
        check(bytes(await t.read_config()) == bytes(new), "read back equals what was written")

        bad = bytearray(new); struct.pack_into("<BH", bad, OFF_KEYMAP, 99, 0); finalize(bad)
        st, msg = await t.write_config(bad)
        check(st == 2 and "bad action" in msg, f"invalid config rejected with a message ({st}: {msg})")
        check(bytes(await t.read_config()) == bytes(new), "a rejected write leaves the config alone")
        small = bytearray(new); small[OFF_CRC] ^= 1
        st, msg = await t.write_config(small)
        check(st == 2 and "crc" in msg, f"bad CRC rejected ({msg})")
        st, _ = await t.write_config(new, chunk=20)
        check(st == 0, "20-byte chunks work too")

        check(await t.monitor(True, 1) == 0, "monitor on (pull-up)")
        frames = []
        end = asyncio.get_running_loop().time() + 1.5
        while asyncio.get_running_loop().time() < end:
            try:
                frames.append(parse_live(await asyncio.wait_for(t.live.get(), 0.5)))
            except asyncio.TimeoutError:
                pass
        check(len(frames) >= 10, f"live frames at ~20 Hz ({len(frames)} in 1.5 s)")
        if frames:
            f = frames[-1]
            ix = gpios.index(bootg)
            check(f["levels"] >> ix & 1, f"monitor reads the BOOT pin too (idle high with the pull-up): levels={f['levels']:b}")
            check(len(f["adc"]) == nadc and all(0 <= a <= 4095 for a in f["adc"]) and f["layers"] == 1, f"adc in range {f['adc']}, layer mask {f['layers']}")
        await t.monitor(False)

        if serial:
            await t.__aexit__()
            py = os.path.expanduser("~/.espressif/tools/python/v6.1/venv/bin/python")
            out = subprocess.run([py, os.path.join(os.path.dirname(__file__), "serial_log.py"), serial, "6", "config:"], capture_output=True, text=True).stdout
            check('device name "bench1"' in out, f"config survived a reboot (boot message: {out.strip()[-60:]})")
            t = await reconnect(addr)
        # key matrix: 2 rows x 2 columns on four free pins; accepted, scanned (nothing pressed), and a bad numbering is refused
        free = [i for i, p in enumerate(inf["pins"]) if not p[2] & 3 and p[0] not in (bootg, ledg)][:4]
        mx = bytearray(orig)
        for k, pi in enumerate(free):
            o = G["pins"] + 15 * pi
            mx[o] = 5 if k < 2 else 6; mx[o + 1] = 0; mx[o + 2] = 0; mx[o + 3] = 5; mx[o + 4] = k % 2; mx[o + 5] = 1
        mx[34] = 0; mx[35] = 5
        finalize(mx)
        st, msg = await t.write_config(mx)
        check(st == 0, f"matrix 2 x 2 accepted (status {st} {msg})")
        await t.monitor(True, 1); await asyncio.sleep(0.5)
        fr = parse_live(await asyncio.wait_for(t.live.get(), 1))
        check(fr["matrix"] == 0, f"matrix scanning, nothing pressed (matrix bits {fr['matrix']:x}, levels {fr['levels']:b})")
        await t.monitor(False)
        gap = bytearray(mx); gap[G["pins"] + 15 * free[1] + 4] = 5; finalize(gap)   # row numbers 0 and 5
        st, msg = await t.write_config(gap)
        check(st == 2 and "matrix" in msg, f"a gap in the row numbers is refused ({st}: {msg})")
        st, msg = await t.write_config(orig)
        check(st == 0 and bytes(await t.read_config()) == orig, "original config restored")
        await t.__aexit__()
    print("\nALL PASS" if not failed else f"\n{len(failed)} FAILED: {failed}")
    sys.exit(1 if failed else 0)

asyncio.run(main(sys.argv[1], sys.argv[sys.argv.index('--serial') + 1] if '--serial' in sys.argv else None))
