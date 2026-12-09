"""napwrite.py - write NAPLPS (Telidon) pictures from Python.

A small encoder for making the sample pictures: coordinates are fractions
of the unit screen (x 0..1, y 0..0.75 is what shows), colours are (r, g, b)
fractions 0..1. Output is 7-bit NAPLPS: PDIs are shifted in with SO, text
with SI.

    from napwrite import Nap
    p = Nap()
    p.reset(clear=True)
    p.color(1, 1, 0)
    p.circle((0.5, 0.4), 0.1, filled=True)
    p.text((0.3, 0.1), 'Hello')
    open('hello.nap', 'wb').write(p.data())
"""

# PDI opcodes
RESET, DOMAIN, TEXT, TEXTURE = 0x20, 0x21, 0x22, 0x23
POINT_SET_ABS, POINT_SET_REL, POINT_ABS, POINT_REL = 0x24, 0x25, 0x26, 0x27
LINE_ABS, LINE_REL, SET_LINE_ABS, SET_LINE_REL = 0x28, 0x29, 0x2A, 0x2B
ARC_OUT, ARC_FILL, SET_ARC_OUT, SET_ARC_FILL = 0x2C, 0x2D, 0x2E, 0x2F
RECT_OUT, RECT_FILL, SET_RECT_OUT, SET_RECT_FILL = 0x30, 0x31, 0x32, 0x33
POLY_OUT, POLY_FILL, SET_POLY_OUT, SET_POLY_FILL = 0x34, 0x35, 0x36, 0x37
FIELD, INCR_POINT, INCR_LINE, INCR_POLY = 0x38, 0x39, 0x3A, 0x3B
SET_COLOR, WAIT, SELECT_COLOR, BLINK = 0x3C, 0x3D, 0x3E, 0x3F

# C1 controls, 7-bit form (ESC + byte)
C1 = {'def_macro': 0x40, 'defp_macro': 0x41, 'deft_macro': 0x42, 'def_drcs': 0x43,
      'def_texture': 0x44, 'end': 0x45, 'repeat': 0x46, 'repeat_eol': 0x47,
      'reverse': 0x48, 'normal_video': 0x49, 'small': 0x4A, 'medium': 0x4B,
      'normal': 0x4C, 'double_height': 0x4D, 'double_size': 0x4F,
      'scroll_on': 0x57, 'scroll_off': 0x58, 'underline': 0x59, 'underline_off': 0x5A}

FILL = {'solid': 0, 'vertical': 1, 'horizontal': 2, 'cross': 3, 'A': 4, 'B': 5, 'C': 6, 'D': 7}
LINE = {'solid': 0, 'dotted': 1, 'dashed': 2, 'dotdash': 3}


class Nap:
    def __init__(self):
        self.out = bytearray()
        self.shift = None           # 'pdi' (SO) or 'text' (SI)
        self.mv = 3                 # multi-value operand bytes
        self.sv = 1                 # single-value operand bytes
        self.pos = (0.0, 0.0)       # the drawing point, as the decoder will have it

    # ---- low level ----
    def raw(self, *b):
        for x in b:
            if isinstance(x, (bytes, bytearray)):
                self.out += x
            else:
                self.out.append(x)

    def pdi(self, op, *operands):
        if self.shift != 'pdi':
            self.raw(0x0E)
            self.shift = 'pdi'
        self.raw(op)
        for o in operands:
            self.raw(o)

    def c1(self, name, *after):
        self.raw(0x1B, C1[name], *after)

    def q(self, v):
        """a coordinate as the integer the decoder will see"""
        bits = 3 * self.mv
        return max(-(1 << (bits - 1)), min((1 << (bits - 1)) - 1, round(v * (1 << (bits - 1)))))

    def mvi(self, ix, iy):
        """encode integer x, y (two's complement in 3*mv bits)"""
        bits = 3 * self.mv
        ix &= (1 << bits) - 1
        iy &= (1 << bits) - 1
        b = bytearray()
        for i in range(self.mv):
            sh = bits - 3 * (i + 1)
            b.append(0x40 | (((ix >> sh) & 7) << 3) | ((iy >> sh) & 7))
        return bytes(b)

    def xy(self, x, y):
        return self.mvi(self.q(x), self.q(y))

    def unq(self, ix):
        return ix / (1 << (3 * self.mv - 1))

    def rel(self, pts, start):
        """displacements between quantised points; returns bytes and the end"""
        b = bytearray()
        cx, cy = self.q(start[0]), self.q(start[1])
        for (x, y) in pts:
            nx, ny = self.q(x), self.q(y)
            b += self.mvi(nx - cx, ny - cy)
            cx, cy = nx, ny
        return bytes(b), (self.unq(cx), self.unq(cy))

    def rgb(self, r, g, b):
        bits = 2 * self.mv
        top = (1 << bits) - 1
        r, g, b = (max(0, min(top, round(v * top))) for v in (r, g, b))
        out = bytearray()
        for i in range(self.mv):
            sh = bits - 2 * (i + 1)
            gg, rr, bb = (g >> sh) & 3, (r >> sh) & 3, (b >> sh) & 3
            out.append(0x40 | ((gg >> 1) << 5) | ((rr >> 1) << 4) | ((bb >> 1) << 3)
                       | ((gg & 1) << 2) | ((rr & 1) << 1) | (bb & 1))
        return bytes(out)

    def svi(self, v, bits=None):
        """a colour number (4 bits) as a single-value operand"""
        b = bytearray()
        val = v << (6 * self.sv - 4)
        for i in range(self.sv):
            b.append(0x40 | ((val >> (6 * (self.sv - 1 - i))) & 0x3F))
        return bytes(b)

    # ---- environment ----
    def reset(self, clear=True, colours=1, text=True, texture=True, domain=True):
        """RESET: by default clear to black, default palette, colour mode 0
        (colours: 0 leave, 1 mode 0 + palette, 3 mode 1 + palette)"""
        a = 0x40 | (1 if domain else 0) | (colours << 1) | ((1 if clear else 0) << 3)
        b = 0x40 | (1 if text else 0) | (8 if texture else 0)
        self.pdi(RESET, a, b)
        if domain:
            self.mv, self.sv = 3, 1

    def domain(self, mv=3, sv=1, pel=None):
        b = bytearray([0x40 | ((mv - 1) << 2) | (sv - 1)])
        self.mv, self.sv = mv, sv
        if pel is not None:
            b += self.xy(*pel)
        self.pdi(DOMAIN, b)

    def textmode(self, size=(1 / 40, 5 / 128), path=0, rot=0, spacing=0, interrow=0):
        self.pdi(TEXT, 0x40 | (spacing << 4) | (path << 2) | rot, 0x40 | interrow, self.xy(*size))

    def texture(self, fill='solid', outline=False, line='solid', mask=None):
        b = bytearray([0x40 | (FILL[fill] << 3) | (4 if outline else 0) | LINE[line]])
        if mask:
            b += self.xy(*mask)
        self.pdi(TEXTURE, b)

    def color(self, r, g, b):
        """SET COLOR: in colour mode 0 the drawing colour, else the palette entry"""
        self.pdi(SET_COLOR, self.rgb(r, g, b))

    def palette(self, first, colours):
        """mode 1/2: SELECT COLOR first, then SET COLOR fills entries from there
        (in NAPLPS order: the entry number counts with its bits reversed)"""
        self.select(first)
        self.pdi(SET_COLOR, b''.join(self.rgb(*c) for c in colours))

    def select(self, fg=None, bg=None):
        if fg is None:
            self.pdi(SELECT_COLOR)
        elif bg is None:
            self.pdi(SELECT_COLOR, self.svi(fg))
        else:
            self.pdi(SELECT_COLOR, self.svi(fg), self.svi(bg))

    def wait(self, tenths):
        b = bytearray([0x5C])
        while tenths > 0:
            b.append(0x40 | min(63, tenths))
            tenths -= min(63, tenths)
        self.pdi(WAIT, b)

    # ---- drawing ----
    def moveto(self, p):
        self.pdi(POINT_SET_ABS, self.xy(*p))
        self.pos = (self.unq(self.q(p[0])), self.unq(self.q(p[1])))

    def point(self, p):
        self.pdi(POINT_ABS, self.xy(*p))
        self.pos = p

    def line(self, *pts):
        """a polyline through absolute points"""
        self.pdi(SET_LINE_ABS, b''.join(self.xy(*p) for p in pts))
        self.pos = pts[-1]

    def polyline_rel(self, start, pts):
        b, self.pos = self.rel(pts, start)
        self.pdi(SET_LINE_REL, self.xy(*start), b)

    def rect(self, p, size, filled=True):
        self.pdi(SET_RECT_FILL if filled else SET_RECT_OUT, self.xy(*p), self.xy(*size))
        self.pos = (p[0] + size[0], p[1])

    def bars(self, p, sizes, filled=True):
        """rectangles side by side along a base line (a bar chart)"""
        self.pdi(SET_RECT_FILL if filled else SET_RECT_OUT, self.xy(*p), b''.join(self.xy(*s) for s in sizes))

    def poly(self, pts, filled=True):
        b, _ = self.rel(pts[1:], pts[0])
        self.pdi(SET_POLY_FILL if filled else SET_POLY_OUT, self.xy(*pts[0]), b)
        self.pos = pts[0]

    def poly_here(self, rel_pts, filled=True):
        """a polygon from the current drawing point, vertices given relative
        to that point (for macros)"""
        b = bytearray()
        cx = cy = 0
        for (x, y) in rel_pts:
            nx, ny = self.q(x), self.q(y)
            b += self.mvi(nx - cx, ny - cy)
            cx, cy = nx, ny
        self.pdi(POLY_FILL if filled else POLY_OUT, bytes(b))

    def arc(self, start, mid, end=None, filled=False):
        pts = [mid] + ([end] if end is not None else [])
        b, end_q = self.rel(pts, start)
        self.pdi(SET_ARC_FILL if filled else SET_ARC_OUT, self.xy(*start), b)
        self.pos = end_q if end is not None else start

    def circle(self, c, r, filled=False):
        self.arc((c[0] - r, c[1]), (c[0] + r, c[1]), None, filled)

    def spline(self, pts, filled=False):
        b, _ = self.rel(pts[1:], pts[0])
        self.pdi(SET_ARC_FILL if filled else SET_ARC_OUT, self.xy(*pts[0]), b)

    def field(self, origin=None, size=None):
        if origin is None and size is None:
            self.pdi(FIELD)
        else:
            self.pdi(FIELD, self.xy(*origin), self.xy(*size))

    def scribble(self, start, step, codes, filled=False):
        """INCREMENTAL LINE/POLY FILLED: codes is a string of moves:
        'x' dx, 'y' dy, 'd' both, 'X'/'Y'/'D' reverse dx/dy/both, 'p' pen up/down"""
        self.moveto(start)
        bits = []
        for ch in codes:
            bits += {'x': [1], 'y': [2], 'd': [3], 'p': [0, 0],
                     'X': [0, 1], 'Y': [0, 2], 'D': [0, 3]}[ch]
        while len(bits) % 3:            # padding: a prefix or pen toggle at the end
            bits.append(0)
        b = bytearray()
        for i in range(0, len(bits), 3):
            b.append(0x40 | (bits[i] << 4) | (bits[i + 1] << 2) | bits[i + 2])
        self.pdi(INCR_POLY if filled else INCR_LINE, self.xy(*step), bytes(b))

    def bitmap(self, origin, pel, rows, colours, bits=3):
        """INCREMENTAL POINT in colour mode 0: rows of characters, each a
        key into colours {char: (r,g,b)}; pel = (w, h) of one pixel (h < 0
        to go down the screen). Sets the field and pel size."""
        w = len(rows[0])
        h = len(rows)
        self.field(origin, (pel[0] * w, pel[1] * h))
        self.domain(self.mv, self.sv, pel)
        stream = []
        for row in rows:
            rowbits = []
            for ch in row:
                r, g, b = colours[ch]
                v = [round(g), round(r), round(b)]          # one bit each: G R B
                rowbits += v[:bits]
            while len(rowbits) % 6:                         # a row ends a byte
                rowbits.append(0)
            stream += rowbits
        data = bytearray()
        for i in range(0, len(stream), 6):
            v = 0
            for k in range(6):
                v = (v << 1) | stream[i + k]
            data.append(0x40 | v)
        self.pdi(INCR_POINT, 0x40 | bits, bytes(data))
        self.domain(self.mv, self.sv, (0, 0))
        self.field()

    # ---- text ----
    def text(self, p, s, size=None):
        """text with its first character's field at p (bottom left).
        In s: {x} is a supplementary character (SS2 + code x, hex), e.g.
        {42}e = e acute, {30} = degree sign."""
        if size:
            self.textmode(size)
        if p is not None:
            self.moveto(p)
        self.raw(0x0F)
        self.shift = 'text'
        i = 0
        while i < len(s):
            if s[i] == '{':
                j = s.index('}', i)
                self.raw(0x19, int(s[i + 1:j], 16))
                i = j + 1
            else:
                self.raw(ord(s[i]))
                i += 1

    def mosaic(self, p, codes):
        """mosaic characters (SS3 + code), codes: list of bit patterns 0-63:
        1 2 / 4 8 / 16 32 (top left, top right, ... bottom right)"""
        if p is not None:
            self.moveto(p)
        self.raw(0x0F)
        self.shift = 'text'
        for m in codes:
            v = (m & 0x1F) | (0x40 if m & 0x20 else 0) | 0x20
            self.raw(0x1D, v)

    def data(self):
        return bytes(self.out)
