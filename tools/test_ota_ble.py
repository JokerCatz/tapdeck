#!/usr/bin/env python3
"""Firmware update test against a real board over BLE (docs/protocol.md OTA). The board must be paired with this PC.

    ~/.cache/tapdeck/venv/bin/python tools/test_ota_ble.py ADDRESS --serial PORT --good good.bin --crash crash.bin

good.bin = a normal build, crash.bin = a build with TDK_TESTCRASH=1 (aborts 3 s after start, to prove the rollback).
The serial port is only used to read which slot the bootloader chose; reading it resets the board, so every read waits until a new
image has confirmed itself (10 s) first. Takes about 2 minutes. The board ends up on a normal image.
"""
import asyncio, os, re, struct, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from tapdeck_client import *

failed = []
def check(cond, what):
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond:
        failed.append(what)

def boot_slot(port):
    py = os.path.expanduser("~/.espressif/tools/python/v6.1/venv/bin/python")
    out = subprocess.run([py, os.path.join(os.path.dirname(__file__), "serial_log.py"), port, "6"], capture_output=True, text=True).stdout
    m = re.search(r"Loaded app from partition at offset (0x[0-9a-f]+)", out)
    return m.group(1) if m else None

async def connect(addr, tries=6):
    for _ in range(tries):
        subprocess.run(["bluetoothctl", "disconnect", addr], capture_output=True)
        await asyncio.sleep(2)
        try:
            t = Tapdeck(addr)
            await asyncio.wait_for(t.__aenter__(), 25)
            return t
        except Exception:
            pass
    raise RuntimeError("cannot connect (pair the board with this PC first; after reboots BlueZ sometimes needs bluetoothctl remove + pair)")

async def main(addr, port, good, crash):
    img = open(good, "rb").read(); bad = bytearray(img); bad[len(img) // 2] ^= 0xFF
    t = await connect(addr)
    inf = await t.info()
    check(inf["ota_max"] == 0x1E0000 and len(img) < inf["ota_max"], f"INFO reports the slot size ({inf['ota_max']:#x}), image is {len(img)} bytes")
    slot0 = boot_slot(port); await t.__aexit__(); t = await connect(addr)

    st, _ = await t.request(OP["OCHUNK"], struct.pack("<I", 0) + b"x" * 10) if False else (None, None)
    # refusals before any transfer
    async def raw(op, payload):
        try: return await t.request(op, payload)
        except Exception as e: return getattr(e, "status", None), str(e)
    st, _ = await raw(OP["OCHUNK"], struct.pack("<I", 0) + b"x" * 10); check(st == 4, "a chunk without OTA_BEGIN is refused")
    st, _ = await raw(OP["OBEGIN"], struct.pack("<I", 0x1E0001)); check(st == 1, "an image bigger than the slot is refused")
    st, _ = await raw(OP["OEND"], b""); check(st == 4, "OTA_END without a transfer is refused")

    # a chunk ahead of the expected one is refused and the answer says where to continue
    await t.request(OP["OBEGIN"], struct.pack("<I", len(img)))
    st, d = await raw(OP["OCHUNK"], struct.pack("<I", 238) + img[238:476])
    check(st == 4 and struct.unpack("<I", d)[0] == 0, "an out-of-order chunk is refused with the offset to continue from")
    st, d = await raw(OP["OCHUNK"], struct.pack("<I", 0) + img[0:238]); check(st == 0 and struct.unpack("<I", d)[0] == 238, "the expected chunk is accepted")
    st, d = await raw(OP["OEND"], b""); check(st == 4 and struct.unpack("<I", d)[0] == 238, "ending early is refused")
    st, _ = await raw(OP["OABORT"], b""); check(st == 0, "abort")

    # leaving in the middle of a transfer drops it; a full transfer afterwards still works
    await t.request(OP["OBEGIN"], struct.pack("<I", len(img))); await raw(OP["OCHUNK"], struct.pack("<I", 0) + img[0:238])
    await t.__aexit__(); t = await connect(addr)
    st, _ = await raw(OP["OCHUNK"], struct.pack("<I", 238) + img[238:476]); check(st == 4, "a new session starts without the old half transfer")

    # a damaged image is rejected at the end and the board keeps running
    sent, rew = await t.ota(bytes(bad)); st, msg = await raw(OP["OEND"], b"")
    check(st == 2, f"an image with a flipped byte is rejected ({msg})")
    check((await t.info())["fw"] == inf["fw"], "the board still answers after the rejection")

    # the crash image: the new slot boots, aborts, and the bootloader rolls back
    if crash:
        cimg = open(crash, "rb").read(); await t.ota(cimg); st, _ = await raw(OP["OEND"], b""); check(st == 0, "crash image accepted")
        await t.__aexit__(); await asyncio.sleep(45)
        s = boot_slot(port); check(s == slot0, f"rolled back to the previous image after the crashing update (slot {s}, before {slot0})")
        t = await connect(addr)

    # a good image: boots from the other slot and stays there
    t0 = time.time(); sent, rew = await t.ota(img); st, _ = await raw(OP["OEND"], b"")
    print(f"     {len(img)} bytes in {time.time() - t0:.1f} s, {sent} chunks, {rew} rewinds")
    check(st == 0, "good image accepted")
    await t.__aexit__(); await asyncio.sleep(30)
    s = boot_slot(port); check(s is not None and s != slot0, f"new image runs from the other slot ({s}, before {slot0})")
    await asyncio.sleep(1); s2 = boot_slot(port); check(s2 == s, "and it is still there after another reset (it confirmed itself)")
    print("\nALL PASS" if not failed else f"\n{len(failed)} FAILED: {failed}")
    sys.exit(1 if failed else 0)

a = sys.argv
asyncio.run(main(a[1], a[a.index("--serial") + 1], a[a.index("--good") + 1], a[a.index("--crash") + 1] if "--crash" in a else None))
