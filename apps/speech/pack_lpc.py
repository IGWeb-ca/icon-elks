#!/usr/bin/env python3
"""Pack TMS5220 frame listings into the chip's Speak External bitstream.

Input: the text listing lpc_encode.py writes, one 25 ms frame per line:
    energy pitch k1 k2 ... k10      (parameter indices; energy 0 = silence)
Output: the bytes to write to the ICON's speech port FA01 after the Speak
External command (60h), ending with a stop frame (energy 15).

TMS5220 frame layout, each field sent most significant bit first:
    energy 4 bits; 0 = silent frame (nothing else), 15 = stop
    repeat 1 bit, pitch 6 bits (0 = unvoiced); a repeat frame ends here
    k1 5, k2 5, k3 4, k4 4 bits; voiced frames add k5-k7 4 bits, k8-k10 3 bits
The chip takes each byte's bits starting from bit 0.

usage: pack_lpc.py IN.txt OUT.lpc
"""
import sys

KBITS = [5, 5, 4, 4, 4, 4, 4, 3, 3, 3]


class Bits:
    def __init__(self):
        self.out = bytearray()
        self.n = 0                      # bits used in the last byte

    def put(self, value, width):
        for i in range(width - 1, -1, -1):
            if self.n == 0:
                self.out.append(0)
            if (value >> i) & 1:
                self.out[-1] |= 1 << self.n
            self.n = (self.n + 1) & 7


def pack(lines):
    b = Bits()
    prev = None
    for line in lines:
        f = [int(v) for v in line.split()]
        if len(f) != 12:
            continue
        e, p, ks = f[0], f[1], f[2:]
        if e == 0:
            b.put(0, 4)
            prev = None
            continue
        b.put(e, 4)
        cur = (p == 0, ks if p else ks[:4])
        if prev is not None and prev == cur:
            b.put(1, 1)                 # repeat: same filter as the last frame
            b.put(p, 6)
            continue
        b.put(0, 1)
        b.put(p, 6)
        for k, w in zip(ks if p else ks[:4], KBITS):
            b.put(k, w)
        prev = cur
    b.put(15, 4)                        # stop
    return bytes(b.out)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1]) as f:
        data = pack(f.read().splitlines())
    with open(sys.argv[2], "wb") as f:
        f.write(data)


if __name__ == "__main__":
    main()
