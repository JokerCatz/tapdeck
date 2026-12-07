#!/usr/bin/env python3
"""Reset a board over its USB-Serial-JTAG port and print the console for N seconds. Usage: serial_log.py PORT [SECONDS] [GREP]"""
import sys, time, serial
port = sys.argv[1]; secs = float(sys.argv[2]) if len(sys.argv) > 2 else 6; pat = sys.argv[3] if len(sys.argv) > 3 else ""
s = serial.Serial(); s.port = port; s.baudrate = 115200; s.timeout = 0.3; s.dtr = False; s.rts = False; s.open()
for d, r in ((False, True), (False, False)): s.dtr = d; s.rts = r; time.sleep(0.15)
end = time.time() + secs; b = b""
while time.time() < end: b += s.read(4096)
for l in b.decode(errors="replace").splitlines():
    if pat in l: print(l)
