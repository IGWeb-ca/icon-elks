#!/usr/bin/env python3
"""img2imd.py IN.img OUT.imd: a sector image (360, 640, 720 or 800 KB) as an IMD
image, which icon-emu (2.4.0 and later) opens as a write-protected diskette."""
import sys

data = open(sys.argv[1], 'rb').read()
cyls, spt = {368640: (40, 9), 655360: (80, 8), 737280: (80, 9), 819200: (80, 10)}[len(data)]
out = bytearray(b'IMD 1.18: 01/01/2026 00:00:00\r\nicon-elks test\r\n\x1a')
at = 0
for c in range(cyls):
    for h in range(2):
        out += bytes([5, c, h, spt, 2]) + bytes(range(1, spt + 1))
        for s in range(spt):
            out += b'\x01' + data[at:at + 512]
            at += 512
open(sys.argv[2], 'wb').write(out)
