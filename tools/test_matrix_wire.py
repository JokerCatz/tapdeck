#!/usr/bin/env python3
"""Interactive matrix check with one jumper wire (docs/testing.md, "Key matrix"):

    ~/.cache/tapdeck/venv/bin/python tools/test_matrix_wire.py ADDRESS ROW_GPIO COL_GPIO [mode 0|1|2]

Makes ROW_GPIO the only row and COL_GPIO the only column, then prints "R1C1 DOWN / UP" whenever you touch the two pins together with a wire
(with the wire in place it is a key press). Runs 40 s, then writes the original config back. The board must be paired with this PC.
"""
import asyncio, sys, time
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from tapdeck_client import *

async def main(addr, row, col, mode):
    async with Tapdeck(addr) as t:
        inf = await t.info()
        G = geom(inf["npins"]); gp = [p[0] for p in inf["pins"]]
        orig = bytes(await t.read_config()); cfg = bytearray(orig)
        for g, role in ((row, 5), (col, 6)):
            o = G["pins"] + 15 * gp.index(g)
            cfg[o:o + 6] = bytes([role, 0, 0, 5, 0, 1])
        cfg[34] = mode; cfg[35] = 5
        finalize(cfg)
        st, msg = await t.write_config(cfg)
        print("config written:", st, msg)
        if st:
            return
        await t.monitor(True, 1)
        print(f"touch GPIO{row} and GPIO{col} together for 40 s (Ctrl-C to stop)")
        last, end = 0, time.time() + 40
        try:
            while time.time() < end:
                try:
                    f = parse_live(await asyncio.wait_for(t.live.get(), 1))
                except asyncio.TimeoutError:
                    continue
                if f["matrix"] != last:
                    print("R1C1", "DOWN" if f["matrix"] & 1 else "UP"); last = f["matrix"]
        finally:
            await t.monitor(False)
            print("restored:", (await t.write_config(orig))[0] == 0)

a = sys.argv
asyncio.run(main(a[1], int(a[2]), int(a[3]), int(a[4]) if len(a) > 4 else 0))
