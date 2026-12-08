#!/usr/bin/env python3
"""Build the ICON's diphone set: every join between two speech sounds, as
TMS5220 frames, for text-to-speech on the ICON (tts.h).

For each pair of phones A B, flite (CMU's free synthesiser) speaks a
nonsense carrier such as "t aa A B aa t" from phones, and reports where
each phone ends. The recording is analysed into 25 ms TMS5220 frames with
the emulator's lpc_encode.py analysis, and the frames from the middle of A
to the middle of B are kept. On the ICON, a word's phones are joined by
playing the diphones in a row: "cat" = pau-k k-ae ae-t t-pau.

Output, diphones.dat (little-endian):
    "ICDP"  u8 nphones  u8 0  u16 nframes
    nphones x 4 bytes: phone names, NUL-padded
    nphones*nphones x { u16 first frame, u8 frame count }   (index [a][b])
    nframes x 7 bytes: one frame each, bits from bit 7 of byte 0:
        energy 4, pitch 6, k1 5, k2 5, k3-k7 4 each, k8-k10 3 each

usage: make-diphones.py OUT.dat [--voice rms] [--gain 0.45] [--jobs 8]
"""
import argparse
import importlib.util
import os
import struct
import subprocess
import sys
import tempfile
import wave
from concurrent.futures import ProcessPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ENC = os.path.join(HERE, "..", "..", "tools", "src", "icon-emu-main", "scripts", "lpc_encode.py")
spec = importlib.util.spec_from_file_location("lpc_encode", ENC)
lpc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lpc)

PHONES = ["pau", "aa", "ae", "ah", "ao", "aw", "ax", "ay", "b", "ch", "d", "dh", "eh", "er",
          "ey", "f", "g", "hh", "ih", "iy", "jh", "k", "l", "m", "n", "ng", "ow", "oy", "p",
          "r", "s", "sh", "t", "th", "uh", "uw", "v", "w", "y", "z", "zh"]
VOWELS = {"aa", "ae", "ah", "ao", "aw", "ax", "ay", "eh", "er", "ey", "ih", "iy", "ow", "oy", "uh", "uw"}
FRAME = lpc.FRAME           # 200 samples = 25 ms at 8 kHz
RATE = lpc.RATE
REF_RMS = 6000.0            # flite's loud vowels; maps to energy 114 * gain


def analyse(s, gain):
    """Frames of (energy, pitch, k1..k10) indices for the whole recording, unclipped in time."""
    pre = np.append(s[0], s[1:] - 0.9373 * s[:-1])
    n = len(s) // FRAME
    frames = []
    for i in range(n):
        rms = np.sqrt(np.mean(s[i * FRAME:(i + 1) * FRAME] ** 2))
        e = min(14, lpc.nearest(lpc.ENERGY, min(114, 114 * gain * rms / REF_RMS)))
        if e == 0:
            frames.append([0] * 12)
            continue
        a, b = max(0, i * FRAME - FRAME // 2), min(len(s), i * FRAME + FRAME + FRAME // 2)
        seg = pre[a:b]
        k = lpc.reflection_coeffs(seg * np.hamming(len(seg)))
        lag, strength = lpc.pitch_period(s[a:b])
        voiced = strength > 0.35
        p = lpc.nearest(lpc.PITCH[1:], lag) + 1 if voiced else 0
        ks = [lpc.nearest(lpc.K[j], 512 * k[j]) for j in range(10)]
        if not voiced:
            ks[4:] = [0] * 6
        frames.append([e, p] + ks)
    return frames


def carrier(a, b):
    left = ["pau"] if a == "pau" else ["pau", "t", "aa", a]
    right = ["pau"] if b == "pau" else [b, "aa", "t", "pau"]
    if a == "pau":
        left = ["pau"]
    return left + right, len(left) - 1        # phones, index of A


def diphone(args):
    a, b, voice, gain = args
    phones, ia = carrier(a, b)
    with tempfile.TemporaryDirectory() as t:
        raw, w8 = os.path.join(t, "r.wav"), os.path.join(t, "w.wav")
        out = subprocess.run(["flite", "-voice", voice, "-p", " ".join(phones), "-psdur", "-o", raw],
                             capture_output=True, text=True, check=True).stdout.split()
        subprocess.run(["sox", "-q", raw, "-r", str(RATE), "-c", "1", "-b", "16", w8, "highpass", "80"], check=True)
        with wave.open(w8) as w:
            s = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(float)
    ends = [float(x.split(":")[1]) for x in out]
    starts = [0.0] + ends[:-1]
    if len(ends) != len(phones):
        raise RuntimeError(f"{a}-{b}: flite gave {out}")
    ib = ia + 1
    mid_a = (starts[ia] + ends[ia]) / 2
    mid_b = (starts[ib] + ends[ib]) / 2
    if a == "pau":
        mid_a = max(starts[ib] - 0.025, 0)          # one frame of silence before
    if b == "pau":
        mid_b = ends[ia] + 0.025                    # and after
    frames = analyse(s, gain)
    f0 = int(round(mid_a / 0.025))
    f1 = max(f0 + 1, int(round(mid_b / 0.025)))
    return a, b, frames[f0:f1]


def pack_frame(f):
    e, p, ks = f[0], f[1], f[2:]
    v, n = 0, 0
    for val, w in zip([e, p] + ks, [4, 6, 5, 5, 4, 4, 4, 4, 4, 3, 3, 3]):
        v = (v << w) | (val & ((1 << w) - 1))
        n += w
    v <<= 56 - n
    return v.to_bytes(7, "big")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("--voice", default="rms")
    ap.add_argument("--gain", type=float, default=0.45)
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    args = ap.parse_args()

    jobs = [(a, b, args.voice, args.gain) for a in PHONES for b in PHONES if not (a == "pau" and b == "pau")]
    table = {}
    with ProcessPoolExecutor(args.jobs) as ex:
        for i, (a, b, fr) in enumerate(ex.map(diphone, jobs, chunksize=8)):
            table[(a, b)] = fr
            if i % 200 == 0:
                print(f"{i}/{len(jobs)}", file=sys.stderr)
    table[("pau", "pau")] = [[0] * 12]

    n = len(PHONES)
    frames, index = bytearray(), bytearray()
    count = 0
    for a in PHONES:
        for b in PHONES:
            fr = table[(a, b)][:255]
            index += struct.pack("<HB", count, len(fr))
            for f in fr:
                frames += pack_frame(f)
            count += len(fr)
    if count > 0xFFFF:
        sys.exit("too many frames")
    out = bytearray(b"ICDP" + struct.pack("<BBH", n, 0, count))
    for p in PHONES:
        out += p.encode().ljust(4, b"\0")
    out += index + frames
    with open(args.out, "wb") as f:
        f.write(out)
    print(f"wrote {args.out}: {n} phones, {count} frames, {len(out)} bytes")


if __name__ == "__main__":
    main()
