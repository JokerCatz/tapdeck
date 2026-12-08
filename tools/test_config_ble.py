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
        check(inf["proto"] == 1 and inf["size"] == CFG_SIZE and inf["npins"] == NPINS and inf["nlayers"] == NLAYERS and inf["nsrc"] == NSRC, f"INFO {inf['fw']} mtu={inf['mtu']}")
        check([p[0] for p in inf["pins"]] == [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 21], "pin table gpio numbers")
        check([p[1] for p in inf["pins"]] == [0, 1, 2, 3, 4, -1, -1, -1, -1, -1, -1, -1, -1], "ADC channels on GPIO0-4 only")
        cfg = await t.read_config()
        check(len(cfg) == CFG_SIZE and struct.unpack_from("<HBBH", cfg) == (0x4B54, 2, 0, CFG_SIZE), "config header")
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
            check(f["levels"] & (1 << 9), f"BOOT (pin 9) reads high, levels={f['levels']:013b}")
            check(all(0 <= a <= 4095 for a in f["adc"]) and f["layers"] == 1, f"adc in range {f['adc']}, layer mask {f['layers']}")
        await t.monitor(False)

        if serial:
            await t.__aexit__()
            py = os.path.expanduser("~/.espressif/tools/python/v6.1/venv/bin/python")
            out = subprocess.run([py, os.path.join(os.path.dirname(__file__), "serial_log.py"), serial, "6", "config:"], capture_output=True, text=True).stdout
            check('device name "bench1"' in out, f"config survived a reboot (boot message: {out.strip()[-60:]})")
            t = await reconnect(addr)
        st, msg = await t.write_config(orig)
        check(st == 0 and bytes(await t.read_config()) == orig, "original config restored")
        await t.__aexit__()
    print("\nALL PASS" if not failed else f"\n{len(failed)} FAILED: {failed}")
    sys.exit(1 if failed else 0)

asyncio.run(main(sys.argv[1], sys.argv[sys.argv.index('--serial') + 1] if '--serial' in sys.argv else None))
