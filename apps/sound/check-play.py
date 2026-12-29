#!/usr/bin/env python3
"""Test sounds for `play`, and a check of what the emulator recorded.

  check-play.py make DIR          write the test WAVs
  check-play.py check REC.wav SRC.wav
        compare a recording (icon-ci icon2-audio, 22050 Hz) with its source:
        where each quarter second of it is found, and so any gap or slip.
"""
import sys, wave
import numpy as np


def sound(rate, secs, seed=1):
    """a tune of random notes and noise: every moment of it is different"""
    rng = np.random.default_rng(seed)
    n = int(rate * secs)
    f = np.repeat(rng.uniform(200, min(2500, rate * 0.35), int(secs * 10) + 1), rate // 10 + 1)[:n]
    s = 0.5 * np.sin(2 * np.pi * np.cumsum(f) / rate)
    f = np.repeat(rng.uniform(100, 900, int(secs * 6) + 1), rate // 6 + 1)[:n]
    return s + 0.3 * np.sin(2 * np.pi * np.cumsum(f) / rate)


def write(path, s, rate, bits, stereo=False):
    if stereo:                              # both sides must be heard
        s = np.stack([s * 1.2, s * 0.8], 1).ravel()
    if bits == 8:
        data = (np.clip(s, -1, 1) * 127 + 128).round().astype(np.uint8)
    else:
        data = (np.clip(s, -1, 1) * 32767).round().astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setparams((2 if stereo else 1, bits // 8, rate, 0, 'NONE', ''))
        w.writeframes(data.tobytes())


def read(path):
    with wave.open(path) as w:
        d, c, r = w.readframes(w.getnframes()), w.getnchannels(), w.getframerate()
        s = (np.frombuffer(d, np.uint8) / 128.0 - 1) if w.getsampwidth() == 1 else np.frombuffer(d, '<i2') / 32768.0
    return s.reshape(-1, c).mean(1), r


def real_rate(hz):
    """the rate icon-dac.h's dac_rate() gets out of the 20 MHz clock"""
    total = (20000000 + hz // 2) // hz
    b = (total + 10) // 20
    if b <= 256 and abs(b * 20 - total) <= total // 400:
        return 1e6 / b
    best = min(((abs(a * b - total), a, b) for a in range(2, 257)
                for b in [(total + a // 2) // a] if 1 <= b <= 256))
    return 20e6 / best[1] / best[2]


def check(rec, src):
    r, rr = read(rec)
    s, sr = read(src)
    rate = real_rate(sr)
    n = int(len(s) / rate * rr)
    want = np.interp(np.arange(n) * rate / rr, np.arange(len(s)), s)
    want = want - want.mean()
    loud = np.nonzero(np.abs(r) > 0.02)[0]
    if not len(loud):
        print('FAIL: silence')
        return 1
    win = rr // 4
    norm = lambda x: x - x.mean()

    def find(w, lo, hi):                    # where w is best found in r[lo:hi]
        lo = max(0, lo)
        seg = r[lo:hi]
        if len(seg) < win:
            return 0, 0
        size = 1 << int(np.ceil(np.log2(len(seg) + win)))
        c = np.fft.irfft(np.fft.rfft(seg, size) * np.conj(np.fft.rfft(w, size)), size)[:len(seg) - win + 1]
        e = np.cumsum(np.concatenate([[0], seg ** 2]))
        q = c / np.sqrt((e[win:] - e[:-win]) * (w ** 2).sum() + 1e-9)
        return q.max(), lo + int(q.argmax())

    # A buffer started a sample or two late moves the rest by up to 0.3 ms,
    # which nobody hears; anything more counts as a slip.
    r = np.concatenate([r, np.zeros(win)])
    lag, worst, slips, heard = None, 1.0, [], 0
    for k in range(0, n - win, win):
        w = norm(want[k:k + win])
        if lag is None:
            q, i = find(w, loud[0] - 200, loud[0] + rr * 6)
        else:
            q, i = find(w, k + lag - 8, k + lag + 8 + win)
            if q < 0.7:                     # it may just have such a shift inside it
                w2 = norm(want[k + win:k + 2 * win])
                if len(w2) == win and find(w2, k + win + lag - 8, k + win + lag + 8 + win)[0] > 0.85:
                    heard = k + win
                    continue
                q, i = find(w, k + lag - 200, k + lag + win + 3 * rr)
        if q < 0.5:
            slips.append((k / rr, float('nan')))
            continue
        worst = min(worst, q)
        if lag is not None and abs(i - k - lag) > 8:
            slips.append((k / rr, (i - k - lag) * 1000 / rr))
        lag = i - k
        heard = k + win
    ok = heard >= n - 2 * win and not slips
    print('%s: %.2f of %.2f s heard, worst match %.3f, first sample at %.2f s, peak %.2f, %d slips%s' % (
        'PASS' if ok else 'FAIL', heard / rr, n / rr, worst, loud[0] / rr, np.abs(r).max(), len(slips),
        ''.join('\n  at %.2f s: %+.1f ms' % x for x in slips[:12])))
    return not ok


if __name__ == '__main__':
    if sys.argv[1:2] == ['make'] and len(sys.argv) == 3:
        d = sys.argv[2]
        write(d + '/m8.wav', sound(8000, 25), 8000, 8)
        write(d + '/m16.wav', sound(8000, 15, 2), 8000, 16)
        write(d + '/m11.wav', sound(11025, 15, 3), 11025, 16)
        write(d + '/s22.wav', sound(22050, 2, 4), 22050, 16, True)
        write(d + '/s22long.wav', sound(22050, 6, 5), 22050, 16, True)
        write(d + '/blip.wav', sound(8000, 0.4, 6), 8000, 8)
        open(d + '/bad.wav', 'w').write('this is not a WAV file at all\n')
    elif sys.argv[1:2] == ['check'] and len(sys.argv) == 4:
        sys.exit(check(*sys.argv[2:4]))
    else:
        sys.exit(__doc__)
