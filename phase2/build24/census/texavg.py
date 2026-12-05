#!/usr/bin/env python3
"""Decode SE1 .tex (version 4) frame 0 level 0 and report average colour.
Format per Engine/Graphics/Texture.cpp Read_t: TVER<i32 ver> then chunks;
TDAT = flags,mexW,mexH,fineLevels,firstMip,frames (6 x i32 for v4);
FRMS = frames * pixW*pixH * (alpha?4:3) bytes, R,G,B(,A) order.
pixW = mexW >> firstMip."""
import struct, sys

def decode(path):
    d = open(path, "rb").read()
    assert d[:4] == b"TVER", path
    ver = struct.unpack("<i", d[4:8])[0]
    assert ver == 4, (path, ver)
    off = 8
    alpha = False
    while off + 4 <= len(d):
        cid = d[off:off + 4]
        off += 4
        if cid == b"TDAT":
            flags, mexW, mexH, fine, first, frames = struct.unpack("<6i", d[off:off + 24])
            off += 24
            alpha = bool(flags & 1)
            pixW, pixH = mexW >> first, mexH >> first
        elif cid == b"FRMS":
            bpp = 4 if alpha else 3
            n = pixW * pixH
            raw = d[off:off + n * bpp]
            assert len(raw) == n * bpp, (path, len(raw), n * bpp)
            sr = sg = sb = 0
            for i in range(n):
                sr += raw[i * bpp]; sg += raw[i * bpp + 1]; sb += raw[i * bpp + 2]
            # centre texel too
            ci = (pixH // 2) * pixW + pixW // 2
            cc = (raw[ci * bpp], raw[ci * bpp + 1], raw[ci * bpp + 2])
            return pixW, pixH, (sr // n, sg // n, sb // n), cc
        else:
            raise SystemExit(f"{path}: unexpected chunk {cid!r} at {off - 4}")
    raise SystemExit(f"{path}: no FRMS")

for p in sys.argv[1:]:
    w, h, avg, cc = decode(p)
    print(f"{p}: {w}x{h} avg RGB=({avg[0]},{avg[1]},{avg[2]}) #{avg[0]:02x}{avg[1]:02x}{avg[2]:02x} centre=({cc[0]},{cc[1]},{cc[2]})")
