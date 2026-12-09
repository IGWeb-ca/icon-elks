#!/usr/bin/env python3
"""make-font.py - supp-font.txt (the NAPLPS supplementary set) -> napfont.h.

Rows are stored as the ICON ROM font stores them: 10 bytes a character,
bottom line first, bit 0 = the left pixel.
"""
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
glyphs = {}
code = None
for line in open(os.path.join(here, 'supp-font.txt'), encoding='ascii'):
    line = line.rstrip('\n')
    if line.startswith('#') and not set(line) <= set('.#'):
        continue
    if line.startswith('@'):
        code = int(line[1:3], 16)
        glyphs[code] = []
        continue
    if code is not None and line and set(line) <= set('.#'):
        if len(line) != 8 or len(glyphs[code]) >= 10:
            sys.exit(f'bad row for {code:02X}: {line!r}')
        glyphs[code].append(sum(1 << i for i, ch in enumerate(line) if ch == '#'))

out = ['/* napfont.h - made by make-font.py from supp-font.txt; do not edit */',
       '/* the NAPLPS supplementary set, 20h-7Fh: 10 bytes each, bottom line',
       ' * first, bit 0 = left */',
       'static const unsigned char nap_supp_font[96][10] = {']
for c in range(0x20, 0x80):
    rows = glyphs.get(c, []) + [0] * (10 - len(glyphs.get(c, [])))
    out.append('    { ' + ', '.join(f'0x{b:02X}' for b in reversed(rows)) + f' }},  /* {c:02X} */')
out.append('};')
open(os.path.join(here, 'napfont.h'), 'w', newline='\n').write('\n'.join(out) + '\n')
print(f'napfont.h: {len(glyphs)} glyphs')
