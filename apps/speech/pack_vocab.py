#!/usr/bin/env python3
"""Join the phrase files of a directory into one speech library for the ICON.

The workstations' 1.44 MB disk has few free inodes, so the vocabulary is
one file, /lib/speech.dat:
    "ICSP"  u16 count  u16 0
    count x { name[12] (NUL-padded), u16 offset, u16 length }
    the phrases' bitstreams, offsets counted from the start of the file
All numbers little-endian.

usage: pack_vocab.py DIR OUT.dat
"""
import os
import struct
import sys


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    d = sys.argv[1]
    names = sorted(n for n in os.listdir(d) if not n.startswith("."))
    blobs = []
    for n in names:
        if len(n) > 12:
            sys.exit(f"{n}: names can be at most 12 characters")
        with open(os.path.join(d, n), "rb") as f:
            blobs.append(f.read())
    off = 8 + 16 * len(names)
    out = bytearray(b"ICSP" + struct.pack("<HH", len(names), 0))
    for n, b in zip(names, blobs):
        out += n.encode().ljust(12, b"\0") + struct.pack("<HH", off, len(b))
        off += len(b)
    if off > 0xFFFF:
        sys.exit("library over 64 KB")
    for b in blobs:
        out += b
    with open(sys.argv[2], "wb") as f:
        f.write(out)
    print(f"wrote {sys.argv[2]}: {len(names)} phrases, {len(out)} bytes")


if __name__ == "__main__":
    main()
