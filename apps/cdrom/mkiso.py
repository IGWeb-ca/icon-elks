#!/usr/bin/env python3
"""mkiso.py - make an ISO 9660 CD-ROM image from a folder (for the ICON2's
CD-ROM drive in icon-emu, or anything else that reads CDs).

    python3 mkiso.py [-V LABEL] [--plain] OUT.iso FOLDER

Names are kept with Rock Ridge (and ELKS shows them as they are); --plain
leaves Rock Ridge out, so a reader sees the ISO names (NAME.EXT, upper case).
Files keep their permission bits, so programs stay executable. Symbolic links,
devices and the like are left out.

Needs nothing beyond Python 3.
"""
import os
import sys
import time

SECTOR = 2048


def both16(v):
    return v.to_bytes(2, 'little') + v.to_bytes(2, 'big')


def both32(v):
    return v.to_bytes(4, 'little') + v.to_bytes(4, 'big')


def dir_date(t):
    g = time.gmtime(t)
    return bytes([g.tm_year - 1900, g.tm_mon, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec, 0])


def vol_date(t):
    return time.strftime('%Y%m%d%H%M%S00', time.gmtime(t)).encode() + b'\0'


def iso_name(name, is_dir, used):
    """An ISO 9660 level-2 name (d-characters, up to 30), unique in its folder."""
    keep = ''.join(c if c.isalnum() and c.isascii() else '_' for c in name.upper())
    if not is_dir and '.' in name:
        base, ext = name.upper().rsplit('.', 1)
        base = ''.join(c if c.isalnum() and c.isascii() else '_' for c in base)[:24] or '_'
        ext = ''.join(c if c.isalnum() and c.isascii() else '_' for c in ext)[:5]
        keep = base + '.' + ext
    keep = keep[:30] or '_'
    n, cand = 0, keep
    while cand in used:
        n += 1
        tail = '~%d' % n
        if '.' in keep:
            b, e = keep.rsplit('.', 1)
            cand = b[:30 - len(e) - 1 - len(tail)] + tail + '.' + e
        else:
            cand = keep[:30 - len(tail)] + tail
    used.add(cand)
    return cand if is_dir else cand + ';1'


class Node:
    def __init__(self, path, name, parent):
        self.path, self.name, self.parent = path, name, parent
        st = os.stat(path)
        self.mode, self.mtime = st.st_mode, st.st_mtime
        self.is_dir = os.path.isdir(path)
        self.size = 0 if self.is_dir else st.st_size
        self.children = []
        self.extent = 0
        self.iso = ''


def build_tree(root):
    top = Node(root, '', None)
    top.parent = top
    todo = [top]
    while todo:
        d = todo.pop(0)
        used = set()
        for name in sorted(os.listdir(d.path)):
            p = os.path.join(d.path, name)
            if os.path.islink(p) or not (os.path.isdir(p) or os.path.isfile(p)):
                continue
            n = Node(p, name, d)
            n.iso = iso_name(name, n.is_dir, used)
            d.children.append(n)
            if n.is_dir:
                todo.append(n)
        d.children.sort(key=lambda c: c.iso)
    return top


def susp(node, rr, kind, root):
    """Rock Ridge entries for a directory record (kind: '.', '..' or 'name')."""
    if not rr:
        return b''
    out = b''
    if kind == '.' and node is root:
        out += b'SP\x07\x01\xbe\xef\x00'
    out += b'RR\x05\x01' + bytes([0x81 if kind == 'name' else 0x01])
    out += b'PX\x24\x01' + both32(node.mode) + both32(2 if node.is_dir else 1) + both32(0) + both32(0)
    if kind == 'name':
        nm = node.name.encode('utf-8', 'replace')[:250 - 34 - len(node.iso) - len(out)]
        out += b'NM' + bytes([5 + len(nm), 1, 0]) + nm
    return out


def record(node, ident, extra, date_node=None):
    ident = ident if isinstance(ident, bytes) else ident.encode()
    pad = b'\0' if len(ident) % 2 == 0 else b''
    n = 33 + len(ident) + len(pad) + len(extra)
    n += n % 2
    flags = 2 if node.is_dir else 0
    size = node.dirsize if node.is_dir else node.size
    r = bytes([n, 0]) + both32(node.extent) + both32(size) + dir_date((date_node or node).mtime)
    r += bytes([flags, 0, 0]) + both16(1) + bytes([len(ident)]) + ident + pad + extra
    return r + b'\0' * (n - len(r))


def dir_records(d, rr, root):
    recs = [record(d, b'\0', susp(d, rr, '.', root)),
            record(d.parent, b'\1', susp(d.parent, rr, '..', root))]
    for c in d.children:
        recs.append(record(c, c.iso, susp(c, rr, 'name', root)))
    # records may not cross a sector: lay them out
    out, cur = b'', b''
    for r in recs:
        if len(cur) + len(r) > SECTOR:
            out += cur + b'\0' * (SECTOR - len(cur))
            cur = b''
        cur += r
    out += cur + b'\0' * (-len(cur) % SECTOR)
    return out


def main(argv):
    label, rr = 'CDROM', True
    args = []
    i = 0
    while i < len(argv):
        if argv[i] == '-V':
            label = argv[i + 1]
            i += 2
        elif argv[i] == '--plain':
            rr = False
            i += 1
        else:
            args.append(argv[i])
            i += 1
    if len(args) != 2:
        sys.exit(__doc__)
    out, folder = args
    label = ''.join(c if c.isalnum() else '_' for c in label.upper())[:32]

    root = build_tree(folder)
    dirs, todo = [], [root]
    while todo:                          # breadth first, as the path table wants
        d = todo.pop(0)
        dirs.append(d)
        todo += [c for c in d.children if c.is_dir]
    files = []
    for d in dirs:
        files += [c for c in d.children if not c.is_dir]

    # sizes of the directories: lay them out with extents of 0 first
    for d in dirs:
        d.dirsize = 0
    for d in dirs:
        d.dirsize = len(dir_records(d, rr, root))

    ptab_len = sum(8 + len(d.iso or '\0') + len(d.iso or '\0') % 2 for d in dirs)
    ptab_secs = (ptab_len + SECTOR - 1) // SECTOR
    lba = 18                             # 16 primary, 17 terminator
    l_table = lba
    m_table = lba + ptab_secs
    lba += 2 * ptab_secs
    for d in dirs:
        d.extent = lba
        lba += d.dirsize // SECTOR
    for f in files:
        f.extent = lba if f.size else 0
        lba += (f.size + SECTOR - 1) // SECTOR
    total = lba

    # path tables
    num = {id(d): i + 1 for i, d in enumerate(dirs)}
    lt, mt = b'', b''
    for d in dirs:
        ident = (d.iso or '\0').encode()
        pad = b'\0' * (len(ident) % 2)
        lt += bytes([len(ident), 0]) + d.extent.to_bytes(4, 'little') + num[id(d.parent)].to_bytes(2, 'little') + ident + pad
        mt += bytes([len(ident), 0]) + d.extent.to_bytes(4, 'big') + num[id(d.parent)].to_bytes(2, 'big') + ident + pad

    now = time.time()
    pvd = bytearray(SECTOR)
    pvd[0:8] = b'\x01CD001\x01\x00'
    pvd[8:40] = b' ' * 32
    pvd[40:72] = label.encode().ljust(32)
    pvd[80:88] = both32(total)
    pvd[120:124] = both16(1)
    pvd[124:128] = both16(1)
    pvd[128:132] = both16(SECTOR)
    pvd[132:140] = both32(ptab_len)
    pvd[140:144] = l_table.to_bytes(4, 'little')
    pvd[148:152] = m_table.to_bytes(4, 'big')
    pvd[156:190] = record(root, b'\0', b'')
    pvd[190:813] = b' ' * 623
    pvd[318:318 + 32] = b'ICON ELKS MKISO'.ljust(32)
    for at in (813, 830):
        pvd[at:at + 17] = vol_date(now)
    for at in (847, 864):
        pvd[at:at + 17] = b'0' * 16 + b'\0'
    pvd[881] = 1
    term = bytearray(SECTOR)
    term[0:7] = b'\xffCD001\x01'

    with open(out, 'wb') as o:
        o.write(b'\0' * 16 * SECTOR)
        o.write(pvd)
        o.write(term)
        o.write(lt.ljust(ptab_secs * SECTOR, b'\0'))
        o.write(mt.ljust(ptab_secs * SECTOR, b'\0'))
        for d in dirs:
            o.write(dir_records(d, rr, root))
        for f in files:
            if not f.size:
                continue
            with open(f.path, 'rb') as src:
                left = f.size
                while left:
                    b = src.read(min(left, 1 << 20))
                    if not b:
                        b = b'\0' * left
                    o.write(b)
                    left -= len(b)
            o.write(b'\0' * (-f.size % SECTOR))
    print('%s: %d sectors (%.1f MB), %d folders, %d files%s' %
          (out, total, total * SECTOR / 1048576, len(dirs), len(files), ', Rock Ridge' if rr else ''))


if __name__ == '__main__':
    main(sys.argv[1:])
