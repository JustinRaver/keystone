#!/usr/bin/env python3
"""split.py film.mp4 folder t1,t2,...   Cuts a film in fragments (one keyframe each) into complete files that keep their place on the time line."""

import os, struct, sys

src, out, cuts = sys.argv[1], sys.argv[2], [0.0] + [float(x) for x in sys.argv[3].split(',')]
b = open(src, 'rb').read()


def boxes(o, e):
    while o + 8 <= e:
        n, t = struct.unpack('>I4s', b[o : o + 8])
        h = 8
        if n == 1:
            n = struct.unpack('>Q', b[o + 8 : o + 16])[0]
            h = 16
        yield t.decode('latin1'), o, o + h, o + n
        o += n


def inside(a, e, *names):
    if not names:
        yield a, e
        return
    for t, _, x, y in boxes(a, e):
        if t == names[0]:
            yield from inside(x, y, *names[1:])


scale, video = {}, None
head = b''
pieces = [b'' for _ in cuts]
at = 0
for t, o, a, e in boxes(0, len(b)):
    if t in ('ftyp', 'moov'):
        head += b[o:e]
        if t == 'moov':
            for x, y in inside(a, e, 'trak'):
                tid = next(
                    struct.unpack('>I', b[p + (20 if b[p] else 12) : p + (24 if b[p] else 16)])[0]
                    for p, _ in inside(x, y, 'tkhd')
                )
                scale[tid] = next(
                    struct.unpack('>I', b[p + (20 if b[p] else 12) : p + (24 if b[p] else 16)])[0]
                    for p, _ in inside(x, y, 'mdia', 'mdhd')
                )
                if next(b[p + 8 : p + 12] for p, _ in inside(x, y, 'mdia', 'hdlr')) == b'vide':
                    video = tid
    elif t == 'moof':
        for x, y in inside(a, e, 'traf'):
            tid = next(struct.unpack('>I', b[p + 4 : p + 8])[0] for p, _ in inside(x, y, 'tfhd'))
            if tid == video:
                p = next(p for p, _ in inside(x, y, 'tfdt'))
                start = struct.unpack('>Q' if b[p] else '>I', b[p + 4 : p + (12 if b[p] else 8)])[0] / scale[tid]
                while at + 1 < len(cuts) and start > cuts[at + 1] - 0.05:
                    at += 1
        pieces[at] += b[o:e]
    elif t == 'mdat':
        pieces[at] += b[o:e]
os.makedirs(out, exist_ok=True)
for i, p in enumerate(pieces):
    open(f'{out}/{i:02d}.mp4', 'wb').write(head + p)
print(
    len(pieces),
    'files,',
    round(sum(map(len, pieces)) / 1e6, 1),
    'MB, largest',
    round(max(map(len, pieces)) / 1e6, 1),
    'MB',
)
