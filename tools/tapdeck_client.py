#!/usr/bin/env python3
"""PC client for the tapdeck config protocol (docs/protocol.md) over BLE, using bleak. The web page speaks the same protocol.

    ~/.cache/tapdeck/venv/bin/python tools/tapdeck_client.py ADDRESS info|dump|monitor [SECONDS]|factory|reboot|ota IMAGE.bin
"""
import asyncio, struct, sys, zlib
from bleak import BleakClient

SVC = "7e4f0001-9b2a-4c3d-8e1f-746170646563"
CMD = "7e4f0002-9b2a-4c3d-8e1f-746170646563"
EVT = "7e4f0003-9b2a-4c3d-8e1f-746170646563"
OP = dict(INFO=1, READ=2, WBEGIN=3, WCHUNK=4, WCOMMIT=5, MONITOR=6, FACTORY=7, REBOOT=8, FORGET=9, OBEGIN=10, OCHUNK=11, OEND=12, OABORT=13, LEDTEST=14)
# blob offsets (docs/config-format.md)
OFF_CRC, OFF_MODE, OFF_NAME = 6, 10, 14
NLAYERS = 4


def geom(npins):
    """Offsets that depend on the chip's pin count (config v8): 38 header bytes, pins 15 bytes each, 5 planes x NSRC sources x 3 bytes
    (NSRC = 3 per pin + 64 matrix keys), analog 10 bytes per pin, layout 2 + 2 per button, text, long presses per button."""
    nsrc, nbtn = 3 * npins + 64, npins + 64
    pins = 38
    keymap = pins + 15 * npins
    analog = keymap + 5 * nsrc * 3
    layout = analog + 10 * npins
    text = layout + 2 + 2 * nbtn
    hold = text + 256
    hold_ms = hold + 5 * nbtn * 3
    analog2 = hold_ms + nbtn
    return dict(nsrc=nsrc, pins=pins, keymap=keymap, analog=analog, layout=layout, text=text, hold=hold, hold_ms=hold_ms, analog2=analog2, size=analog2 + 9 * npins + 1)


def finalize(blob: bytearray) -> bytearray:
    """Recompute the CRC32 over bytes 10.. and store it at offset 6."""
    struct.pack_into("<I", blob, OFF_CRC, zlib.crc32(bytes(blob[10:])) & 0xFFFFFFFF)
    return blob


class Tapdeck:
    def __init__(self, address):
        self.c = BleakClient(address)
        self.seq = 0
        self.waiting = {}
        self.live = asyncio.Queue()

    async def __aenter__(self):
        await self.c.connect()
        await self.c.start_notify(EVT, self._on_evt)
        return self

    async def __aexit__(self, *a):
        try:
            await self.c.disconnect()
        except Exception:
            pass

    def _on_evt(self, _, data: bytearray):
        if data[0] == 0x40:
            self.live.put_nowait(bytes(data))
        elif data[1] in self.waiting:
            self.waiting.pop(data[1]).set_result(bytes(data))

    async def request(self, op, payload=b"", timeout=5.0):
        self.seq = (self.seq + 1) & 0xFF
        fut = asyncio.get_running_loop().create_future()
        self.waiting[self.seq] = fut
        await self.c.write_gatt_char(CMD, bytes([op, self.seq]) + payload, response=True)
        r = await asyncio.wait_for(fut, timeout)
        assert r[0] == (op | 0x80), r
        return r[2], r[3:]

    async def info(self):
        st, d = await self.request(OP["INFO"])
        assert st == 0
        proto, size, npins, nl, nsrc, mtu, fwlen = struct.unpack_from("<BHBBBHB", d)
        fw = d[9:9 + fwlen].decode()
        pins = [struct.unpack_from("<BbB", d, 9 + fwlen + 3 * i) for i in range(npins)]
        o = 9 + fwlen + 3 * npins
        ota_max = struct.unpack_from("<I", d, o)[0] if len(d) >= o + 4 else 0
        chip, nadc = (struct.unpack_from("<HB", d, o + 4) if len(d) >= o + 7 else (0, 5))
        self.size = size
        return dict(proto=proto, size=size, npins=npins, nlayers=nl, nsrc=nsrc, mtu=mtu, fw=fw, pins=pins, ota_max=ota_max, chip=chip, nadc=nadc)

    async def led_test(self, mode, gpio, a=0, r=0, g=0, b=0, ms=1000):
        st, _ = await self.request(OP["LEDTEST"], struct.pack("<BBBBBBH", mode, gpio, a, r, g, b, ms))
        return st

    async def read_config(self, chunk=180):
        out = bytearray()
        while len(out) < self.size:
            n = min(chunk, self.size - len(out))
            st, d = await self.request(OP["READ"], struct.pack("<HB", len(out), n))
            assert st == 0, st
            out += d
        return out

    async def write_config(self, blob, chunk=180):
        """Returns (status, message). Status 0 = stored and applied."""
        st, _ = await self.request(OP["WBEGIN"], struct.pack("<H", len(blob)))
        if st:
            return st, ""
        for off in range(0, len(blob), chunk):
            st, _ = await self.request(OP["WCHUNK"], struct.pack("<H", off) + bytes(blob[off:off + chunk]))
            if st:
                return st, ""
        st, d = await self.request(OP["WCOMMIT"])
        return st, d.decode(errors="replace")

    async def ota(self, image, chunk=238, window=6, stall=3.0, progress=None):
        """Firmware update (docs/protocol.md OTA): chunks are streamed without waiting for each answer; a refused chunk says where to continue.
        Returns (chunks_sent, rewinds). Raises on a status other than ok/ordering."""
        total = len(image)
        st, _ = await self.request(OP["OBEGIN"], struct.pack("<I", total))
        if st:
            raise RuntimeError(f"OTA_BEGIN refused ({st})")
        acked = nxt = sent = rewinds = 0
        inflight = {}   # seq -> future
        loop = asyncio.get_running_loop()
        while acked < total:
            while nxt < total and len(inflight) < window:
                self.seq = (self.seq + 1) & 0xFF
                fut = loop.create_future(); self.waiting[self.seq] = fut; inflight[self.seq] = fut
                n = min(chunk, total - nxt)
                await self.c.write_gatt_char(CMD, bytes([OP["OCHUNK"], self.seq]) + struct.pack("<I", nxt) + bytes(image[nxt:nxt + n]), response=False)
                nxt += n; sent += 1
            done, _ = await asyncio.wait(list(inflight.values()), timeout=stall, return_when=asyncio.FIRST_COMPLETED)
            rewind = not done
            for seq, fut in list(inflight.items()):
                if not fut.done():
                    continue
                del inflight[seq]
                r = fut.result()
                status, nextoff = r[2], struct.unpack_from("<I", r, 3)[0] if len(r) >= 7 else None
                if status == 0:
                    acked = max(acked, nextoff)
                elif status == 4 and nextoff is not None:
                    acked = max(acked, nextoff) if nextoff >= acked else acked
                    rewind = True
                else:
                    raise RuntimeError(f"OTA chunk refused, status {status}")
            if rewind:   # a chunk was lost or arrived out of order: continue from what the board has
                for seq in inflight:
                    self.waiting.pop(seq, None)
                inflight.clear(); nxt = acked; rewinds += 1
            if progress:
                progress(acked, total)
        return sent, rewinds

    async def monitor(self, on=True, pull=1):
        st, _ = await self.request(OP["MONITOR"], bytes([1 if on else 0, pull]))
        return st


def parse_live(f):
    levels, pressed, layers = struct.unpack_from("<IIB", f, 2)
    n = (len(f) - 19) // 2
    return dict(levels=levels, pressed=pressed, layers=layers, adc=list(struct.unpack_from("<%dH" % n, f, 11)), matrix=struct.unpack_from("<Q", f, 11 + 2 * n)[0])


async def main():
    addr, cmd = sys.argv[1], sys.argv[2]
    async with Tapdeck(addr) as t:
        if cmd == "info":
            print(await t.info())
        elif cmd == "dump":
            b = await t.read_config()
            print(b.hex())
        elif cmd == "ota":
            img = open(sys.argv[3], "rb").read()
            import time
            t0 = time.time()
            sent, rew = await t.ota(img, progress=lambda a, n: print(f"\r{a * 100 // n}%", end="", flush=True))
            st, _ = await t.request(OP["OEND"])
            print(f"\n{len(img)} bytes in {time.time() - t0:.1f} s, {sent} chunks, {rew} rewinds, end status {st}")
        elif cmd in ("factory", "reboot"):
            print(await t.request(OP[cmd.upper()]))
        elif cmd == "monitor":
            await t.monitor(True, 1)
            end = asyncio.get_running_loop().time() + (float(sys.argv[3]) if len(sys.argv) > 3 else 5)
            while asyncio.get_running_loop().time() < end:
                try:
                    f = await asyncio.wait_for(t.live.get(), 1)
                except asyncio.TimeoutError:
                    continue
                d = parse_live(f)
                print(f"levels={d['levels']:013b} pressed={d['pressed']:013b} layers={d['layers']:x} adc={d['adc']}")
            await t.monitor(False)

if __name__ == "__main__":
    asyncio.run(main())
