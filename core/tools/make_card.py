#!/usr/bin/env python3
"""Build a FAT16 memory card image from a folder, or list/extract one.
  make_card.py build FOLDER OUT.img [MiB, default 32]
  make_card.py blank MiB OUT.img [nem4|rh29]  exact native-format preset (default nem4)
  make_card.py presets                         list verified native presets
  make_card.py generic-blank MiB OUT.img       explicit generic FAT16 fixture
  make_card.py raw MiB OUT.img            erased, unformatted card (8/16/32/64/128)
  make_card.py list IMAGE
  make_card.py extract IMAGE FOLDER
Folder imports and generic fixtures are partitioned (MBR, one FAT16 volume).
Native presets are byte-for-byte copies of guest-formatted media.
A card mounts read-only by default; pass ITERUM_CARD_MODE=rw to let the phone write.
Read-only mode presents a write-protected ROM card, like retail game cards."""
import os, struct, sys, tempfile
from native_presets import clone as blank, catalog
S = 512; START = 32; ROOT = 512; DATE = (2004 - 1980) << 9 | 1 << 5 | 1

def short_name(name, used):
    base, dot, ext = name.rpartition('.')
    if not dot or not base: base, ext = name, ''
    ok = lambda t: ''.join(c for c in t.upper() if c.isascii() and (c.isalnum() or c in "_-~!#$%&'()@^`{}"))
    b, e = ok(base), ok(ext)[:3]
    plain = b.ljust(8)[:8] + e.ljust(3)
    exact = name == name.upper() and len(b) <= 8 and len(ext) <= 3 and b == base and e == ext
    if not exact or plain in used:
        for i in range(1, 100000):
            t = '~%d' % i; plain = (b[:8 - len(t)] + t).ljust(8) + e.ljust(3)
            if plain not in used: break
    used.add(plain)
    return plain.encode('ascii'), exact

def entries(name, attr, cluster, size, used):
    sn, exact = short_name(name, used); out = b''
    if not exact:
        c = 0
        for x in sn: c = ((c >> 1) | (c & 1) << 7) + x & 255
        u = name.encode('utf-16le'); n = len(u) // 2
        if n > 255: raise SystemExit('name too long: ' + name)
        if n % 13: u += b'\0\0' + b'\xff\xff' * (12 - n % 13)
        parts = [u[i:i + 26] for i in range(0, len(u), 26)]
        for i in range(len(parts), 0, -1):
            p = parts[i - 1]
            out += struct.pack('<B10sBBB12sH4s', i | (64 if i == len(parts) else 0), p[:10], 15, 0, c, p[10:22], 0, p[22:])
    return out + dirent(sn, attr, cluster, size)

def dirent(sn, attr, cluster, size):
    return struct.pack('<11sBBBHHHHHHHI', sn, attr, 0, 0, 0, DATE, DATE, 0, 0, DATE, cluster, size)

def build(folder, out, mib):
    if mib not in (8, 16, 32, 64, 128, 256, 512, 1024): raise SystemExit('size must be a power of two from 8 to 1024 MiB')
    total = mib * 2048; vol = total - START; spc = max(1, mib // 32) if mib > 16 else (1 if mib == 8 else 1)
    while vol // spc > 65000: spc *= 2
    fatsz = 1
    while True:
        clusters = (vol - 1 - 2 * fatsz - ROOT * 32 // S) // spc
        need = ((clusters + 2) * 2 + S - 1) // S
        if need <= fatsz: break
        fatsz = need
    if not 4085 <= clusters < 65525: raise SystemExit('geometry is not FAT16')
    img = bytearray(total * S); fat = [0xfff8, 0xffff]; data0 = START + 1 + 2 * fatsz + ROOT * 32 // S; csize = spc * S
    def store(b):
        n = max(1, -(-len(b) // csize)); first = len(fat)
        if first + n > clusters + 2: raise SystemExit('folder does not fit on a %d MiB card' % mib)
        fat.extend(list(range(first + 1, first + n)) + [0xffff]); at = (data0 + (first - 2) * spc) * S; img[at:at + len(b)] = b; return first
    def walk(path, parent):
        used = set(); names = sorted(os.listdir(path)); body = b''
        if parent is None: own = 0; body = dirent(b'ITERUM     ', 8, 0, 0)
        else:
            count = 2 + sum(1 + (len(n) + 12) // 13 for n in names); own = store(bytes(count * 32))
            chain = -(-count * 32 // csize)
            body = dirent(b'.          ', 16, own, 0) + dirent(b'..         ', 16, parent, 0)
        for n in names:
            p = os.path.join(path, n)
            if os.path.islink(p): continue
            if os.path.isdir(p): body += entries(n, 16, walk(p, own), 0, used)
            elif os.path.isfile(p):
                b = open(p, 'rb').read(); body += entries(n, 32, store(b) if b else 0, len(b), used)
        if parent is None:
            if len(body) > ROOT * 32: raise SystemExit('too many files in the top folder')
            at = (START + 1 + 2 * fatsz) * S
        else:
            assert len(body) <= chain * csize; at = (data0 + (own - 2) * spc) * S
        img[at:at + len(body)] = body; return own
    walk(folder, None)
    boot = bytearray(S)
    struct.pack_into('<3s8sHBHBHHBHHHIIBBBI11s8s', boot, 0, b'\xeb\x3c\x90', b'ITERUM  ', S, spc, 1, 2, ROOT, vol if vol < 65536 else 0, 0xf8, fatsz, 32, 16, START, vol if vol >= 65536 else 0, 0x80, 0, 0x29, 1, b'ITERUM     ', b'FAT16   ')
    boot[510:] = b'\x55\xaa'; img[START * S:(START + 1) * S] = boot
    f = struct.pack('<%dH' % len(fat), *fat)
    for k in range(2): at = (START + 1 + k * fatsz) * S; img[at:at + len(f)] = f
    struct.pack_into('<B3sB3sII', img, 446, 0x80, b'\x01\x01\0', 6 if vol >= 65536 else 4, b'\xfe\xff\xff', START, vol); img[510:512] = b'\x55\xaa'
    open(out, 'wb').write(img)
    print('%s: %d MiB, %d KiB clusters, %d of %d used' % (out, mib, csize // 1024 or 1, len(fat) - 2, clusters))

def generic_blank(mib, out):
    if mib not in (8, 16, 32, 64, 128): raise SystemExit('blank card size must be 8, 16, 32, 64 or 128 MiB')
    with tempfile.TemporaryDirectory() as d: build(d, out, mib)

def raw(mib, out):
    # Exclusive creation: never erase or replace an existing image.
    if mib not in (8, 16, 32, 64, 128): raise SystemExit('raw card size must be 8, 16, 32, 64 or 128 MiB')
    chunk = b'\xff' * (1024 * 1024)
    with open(out, 'xb') as f:
        for _ in range(mib): f.write(chunk)
    print('%s: %d MiB erased, no partition, filesystem, label or directories' % (out, mib))

def tree(path):
    # The native Nokia formats may be FAT12 or FAT16 and superfloppy or
    # partitioned. Use the checked inspector for both listing and extraction.
    from inspect_card import Card
    with open(path, 'rb') as f:
        c = Card(f, os.path.getsize(path))
        report = c.report()
        for e in report['entries']:
            if e['type'] == 'directory':
                yield e['path'] + '/', None
            else:
                size = e['size']
                yield e['path'], b''.join(c.chain(e['first_cluster']))[:size] if size else b''

if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) in (3, 4) and a[0] == 'build': build(a[1], a[2], int(a[3]) if len(a) > 3 else 32)
    elif len(a) in (3, 4) and a[0] == 'blank':
        try: blank(int(a[1]), a[2], a[3] if len(a)==4 else 'nem4')
        except (OSError, ValueError, EOFError) as exc: raise SystemExit(str(exc))
    elif len(a)==1 and a[0]=='presets':
        for key, meta in sorted(catalog().items()):
            print(f"{key}: {meta['bytes']//1048576} MiB, {meta['firmware']}, {meta['sha256']}")
    elif len(a)==3 and a[0]=='generic-blank': generic_blank(int(a[1]), a[2])
    elif len(a) == 3 and a[0] == 'raw': raw(int(a[1]), a[2])
    elif len(a) == 2 and a[0] == 'list':
        for n, b in tree(a[1]): print('%10s %s' % ('' if b is None else len(b), n))
    elif len(a) == 3 and a[0] == 'extract':
        top = os.path.realpath(a[2])
        for n, b in tree(a[1]):
            p = os.path.realpath(os.path.join(top, n))
            if not p.startswith(top + os.sep): raise SystemExit('unsafe name in image: ' + n)
            os.makedirs(p if b is None else os.path.dirname(p), exist_ok=True)
            if b is not None: open(p, 'wb').write(b)
    else: raise SystemExit(__doc__)
