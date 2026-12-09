#!/usr/bin/env python3
"""make-samples.py - the sample NAPLPS pictures in samples/, drawn for this
project with napwrite.py (MIT licence, like the rest of icon-elks)."""
import math
import os

from napwrite import Nap

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'samples')


def save(name, p):
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, name), 'wb') as f:
        f.write(p.data())
    print(f'{name}: {len(p.data())} bytes')


def testcard():
    """every kind of drawing NAPLPS has, on one page"""
    p = Nap()
    p.reset()
    p.color(1, 1, 1)
    p.text((0.05, 0.665), 'NAPLPS ON THE ICON', size=(1 / 20, 5 / 64))
    p.textmode()

    # circles, an arc, a polygon, a hatched rectangle
    p.color(1, 1, 0)
    p.circle((0.15, 0.49), 0.07, filled=True)
    p.color(1, 0.5, 0)
    p.circle((0.15, 0.49), 0.10)
    p.color(0, 0.6, 1)
    p.arc((0.29, 0.42), (0.37, 0.50), (0.45, 0.42), filled=True)
    p.color(1, 0.2, 0.2)
    star = []
    for i in range(10):
        a = math.pi / 2 + i * math.pi / 5
        r = 0.095 if i % 2 == 0 else 0.038
        star.append((0.615 + r * math.cos(a), 0.475 + r * math.sin(a)))
    p.poly(star)
    p.color(0, 1, 0)
    p.domain(3, 1, (1 / 128, 1 / 128))
    p.texture('cross', outline=True)
    p.rect((0.76, 0.40), (0.19, 0.15))
    p.texture()
    p.domain(3, 1, (0, 0))

    # text with accents in a dashed box
    p.domain(3, 1, (1 / 256, 1 / 256))
    p.texture(line='dashed')
    p.color(0.6, 0.6, 1)
    p.rect((0.03, 0.215), (0.47, 0.14), filled=False)
    p.texture()
    p.domain(3, 1, (0, 0))
    p.color(1, 1, 1)
    p.text((0.05, 0.30), 'T{42}elidon {37} Ontario')
    p.color(1, 1, 0.5)
    p.text((0.05, 0.25), '{42}Et{42}e 25{30}C  {23}5  {3D}  gar{4B}con')

    # a scribble (INCREMENTAL LINE)
    p.color(0, 1, 1)
    wave = ''
    for k in range(6):
        wave += 'd' * 4 + 'Y' + 'd' * 4 + 'Y'
    p.scribble((0.55, 0.25), (1 / 128, 1 / 64), wave)

    # mosaics
    p.color(1, 0.5, 1)
    p.mosaic((0.05, 0.12), [0x3F, 0x15, 0x2A, 0x0F, 0x30, 0x21, 0x12, 0x33, 0x0C, 0x3F, 0x00, 0x2D])

    # a little bitmap (INCREMENTAL POINT): a red maple leaf
    leaf = ['....r....',
            '...rrr...',
            '.r.rrr.r.',
            'rrrrrrrrr',
            '.rrrrrrr.',
            '..rrrrr..',
            '.rrrrrrr.',
            '....r....',
            '....r....']
    p.bitmap((0.62, 0.18), (1 / 128, -1 / 128), leaf, {'.': (0, 0, 0), 'r': (1, 0, 0)})

    # colour bars
    bars = [(1, 0, 0), (1, 0.5, 0), (1, 1, 0), (0, 1, 0), (0, 1, 1), (0, 0, 1), (1, 0, 1), (1, 1, 1)]
    for i, c in enumerate(bars):
        p.color(*c)
        p.rect((i / 8, 0.0), (1 / 8, 0.07))
    save('testcard.nap', p)


def canada():
    """the flag of Canada"""
    p = Nap()
    p.reset()
    x0, x1, y0, y1 = 0.1, 0.9, 0.24, 0.64
    q = (x1 - x0) / 4
    p.color(1, 1, 1)
    p.rect((x0 + q, y0), (2 * q, y1 - y0))
    p.color(1, 0, 0)
    p.rect((x0, y0), (q, y1 - y0))
    p.rect((x1 - q, y0), (q, y1 - y0))
    half = [(0.00, 1.00), (0.13, 0.76), (0.30, 0.86), (0.24, 0.40), (0.52, 0.64),
            (0.58, 0.48), (0.88, 0.54), (0.76, 0.26), (0.92, 0.18), (0.50, -0.14),
            (0.56, -0.32), (0.07, -0.25), (0.07, -0.66)]
    leaf = half + [(-x, y) for (x, y) in reversed(half[1:])]
    cx, cy, sx, sy = 0.5, 0.425, 0.12, 0.125
    p.poly([(cx + x * sx, cy + y * sy) for (x, y) in leaf])
    p.color(1, 1, 1)
    p.text((0.35, 0.08), 'CANADA', size=(1 / 20, 5 / 64))
    save('canada.nap', p)


def lake():
    """a lake at sunset, with pine trees drawn by a macro"""
    p = Nap()
    p.reset()
    sky = [(0.05, 0.05, 0.35), (0.25, 0.1, 0.45), (0.55, 0.15, 0.45), (0.85, 0.3, 0.3),
           (1, 0.5, 0.2), (1, 0.75, 0.3)]
    top, horizon = 0.75, 0.32
    h = (top - horizon) / len(sky)
    for i, c in enumerate(sky):
        p.color(*c)
        p.rect((0, top - (i + 1) * h), (1, h))
    p.color(1, 1, 0.6)
    p.arc((0.40, horizon), (0.50, horizon + 0.10), (0.60, horizon), filled=True)
    p.color(0.1, 0.35, 0.15)
    p.arc((-0.1, horizon), (0.15, horizon + 0.08), (0.45, horizon), filled=True)
    p.arc((0.6, horizon), (0.85, horizon + 0.11), (1.1, horizon), filled=True)
    p.color(0.1, 0.2, 0.5)
    p.rect((0, 0), (1, horizon))
    p.color(1, 1, 0.6)
    for i, w in enumerate([0.09, 0.07, 0.06, 0.04, 0.03, 0.02]):
        y = horizon - 0.02 - i * 0.04
        p.line((0.5 - w, y), (0.5 + w, y))

    # macro 20h: a pine tree whose foot is at the drawing point
    m = Nap()
    m.color(0.0, 0.25, 0.1)
    m.poly_here([(0.035, 0.03), (0.012, 0.03), (0.03, 0.06), (0.01, 0.06), (0.02, 0.09),
                 (0.0, 0.12), (-0.02, 0.09), (-0.01, 0.06), (-0.03, 0.06), (-0.012, 0.03),
                 (-0.035, 0.03)])
    p.c1('def_macro', 0x20)
    p.raw(m.data())
    p.c1('end')
    p.shift = None
    p.raw(0x1B, 0x2F, 0x20, 0x7A)       # G3 = the macro set
    for x in [0.04, 0.10, 0.17, 0.25, 0.31, 0.72, 0.80, 0.86, 0.93]:
        p.moveto((x, horizon - 0.005))
        p.raw(0x1D, 0x20)               # SS3 + macro 20h
        p.shift = None
    p.color(1, 1, 1)
    p.text((0.33, 0.04), 'Sunset on the lake')
    save('lake.nap', p)


def telidon():
    """a videotex page in colour modes 1 and 2: palette, backgrounds,
    mosaics, DRCS, REPEAT TO EOL and a WAIT"""
    p = Nap()
    p.reset(colours=3)                  # colour mode 1, default palette
    pal = {1: (0, 0, 0.6), 2: (1, 1, 0), 3: (0, 0.8, 1), 4: (1, 0.3, 0.2), 5: (0.7, 0.7, 0.7)}
    for i, c in pal.items():
        p.select(i)
        p.color(*c)
    # header: white on blue, the whole line
    p.select(7, 1)
    p.text((0.0, 0.70), ' TELIDON  {37}  ICONET      101 ', size=(1 / 40, 5 / 128))
    p.raw(0x20)
    p.c1('repeat_eol')
    # title
    p.select(2, 0)
    p.c1('double_height')
    p.text((0.04, 0.58), 'WEATHER / M{42}ET{42}EO')
    p.c1('normal')
    # mosaic sun and cloud
    p.select(2)
    p.c1('double_size')
    p.mosaic((0.06, 0.42), [0x38, 0x3F, 0x34])
    p.mosaic((0.06, 0.34), [0x0B, 0x3F, 0x07])
    p.select(5)
    p.mosaic((0.13, 0.36), [0x38, 0x3F, 0x3F, 0x34])
    p.c1('normal')
    # DRCS 21h: a snowflake, drawn in the character field (unit = its height)
    d = Nap()
    d.select(7)
    d.line((0.32, 0.12), (0.32, 0.88))
    d.line((0.02, 0.30), (0.62, 0.70))
    d.line((0.02, 0.70), (0.62, 0.30))
    p.c1('def_drcs', 0x21)
    p.raw(d.data())
    p.c1('end')
    p.shift = None
    p.raw(0x1B, 0x2F, 0x20, 0x7B)       # G3 = DRCS
    cities = [('Toronto', -3), ('Ottawa', -8), ('Sudbury', -14), ('Thunder Bay', -21)]
    for i, (city, t) in enumerate(cities):
        y = 0.43 - i * 0.06
        p.select(3, 0)
        p.text((0.40, y), f'{city:<12}')
        p.select(7, 0)
        p.text(None, f'{t:>4}{{30}}C ')
        p.select(7)
        p.raw(0x1D, 0x21)               # SS3 + DRCS 21h
    p.wait(10)
    # footer: reversed text in mode 2
    p.select(4, 0)
    p.c1('reverse')
    p.text((0.0, 0.05), ' Bonne journ{42}ee!  Have a good day! ')
    p.c1('normal_video')
    save('telidon.nap', p)


if __name__ == '__main__':
    testcard()
    canada()
    lake()
    telidon()
