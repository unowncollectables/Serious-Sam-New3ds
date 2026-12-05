#!/usr/bin/env python3
"""Census of CDLLEntityClass structs in the shipped B23 ELF.

Decodes all 18 words of every *_DLLClass symbol (TFE + SAMMP_ flavours)
and flags NULLs in the function-pointer fields (words 10..17).
Also cross-references the classes referenced by 1_0_InTheLastEpisode.wld.
"""
import subprocess, struct, sys, re

ELF = sys.argv[1]
NM = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-nm"
READELF = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-readelf"

# section vaddr->file offset map
secs = []
out = subprocess.check_output([READELF, "-S", "-W", ELF]).decode()
for line in out.splitlines():
    m = re.search(r"\]\s+(\S+)\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)", line)
    if m:
        name, typ, addr, off, size = m.group(1), m.group(2), int(m.group(3), 16), int(m.group(4), 16), int(m.group(5), 16)
        if addr and size:
            secs.append((addr, off, size, name))

data = open(ELF, "rb").read()

def read_mem(vaddr, n):
    for addr, off, size, name in secs:
        if addr <= vaddr < addr + size:
            o = off + (vaddr - addr)
            return data[o:o + n]
    return None

def read_cstr(vaddr, maxlen=128):
    b = read_mem(vaddr, maxlen)
    if b is None:
        return None
    end = b.find(b"\0")
    if end < 0:
        end = len(b)
    try:
        return b[:end].decode("ascii", "replace")
    except Exception:
        return repr(b[:end])

FIELDS = ["aepProperties","ctProperties","aeheHandlers","ctHandlers",
          "aecComponents","ctComponents","strName","strIcon","iID","pdecBase",
          "New","OnInitClass","OnEndClass","OnPrecache","OnWorldInit",
          "OnWorldTick","OnWorldRender","OnWorldEnd"]
FN_FIELDS = FIELDS[10:]

syms = []
out = subprocess.check_output([NM, ELF]).decode()
for line in out.splitlines():
    parts = line.split()
    if len(parts) >= 3 and parts[2].endswith("_DLLClass"):
        syms.append((parts[2], int(parts[0], 16)))

print(f"total DLLClass symbols: {len(syms)}")
rows = {}
for name, addr in sorted(syms, key=lambda x: x[0]):
    raw = read_mem(addr, 72)
    if raw is None or len(raw) < 72:
        print(f"{name}: UNREADABLE at {addr:#x}")
        continue
    w = struct.unpack("<18I", raw)
    rows[name] = w
    nulls = [FN_FIELDS[i] for i in range(8) if w[10 + i] == 0]
    null_arrs = [FIELDS[i] for i in (0, 2, 4) if w[i] == 0 and w[i + 1] > 0]
    if nulls or null_arrs:
        print(f"{name} @{addr:#010x} strName={read_cstr(w[6])!r} NULL fn: {nulls} NULL arr w/ count>0: {null_arrs} counts(props/handlers/comps)={w[1]}/{w[3]}/{w[5]}")

level_classes = """BackgroundViewer BlendController Bouncer Camera CameraMarker CrateBus
Devil DevilMarker EffectMarker EnvironmentParticlesHolder Eruptor GradientMarker
Light Lightning Marker ModelHolder2 MovingBrush MovingBrushMarker MusicChanger
MusicHolder PhotoAlbum PlayerActionMarker PlayerMarker PyramidSpaceShip
PyramidSpaceShipMarker SoundHolder StormController Switch TextFXHolder
TimeController TouchField Trigger WorldBase WorldLink WorldSettingsController""".split()

print("\n--- level classes vs SAMMP_ (TSE) registration ---")
for cls in level_classes:
    for flavour, symname in (("TFE", f"C{cls}_DLLClass"), ("MP", f"SAMMP_C{cls}_DLLClass")):
        if symname in rows:
            w = rows[symname]
            nulls = [FN_FIELDS[i] for i in range(8) if w[10 + i] == 0]
            print(f"{cls:28s} {flavour}: present  fn-nulls={nulls} props={w[1]} handlers={w[3]} comps={w[5]} base={'set' if w[9] else 'NULL'}")
        else:
            print(f"{cls:28s} {flavour}: *** SYMBOL ABSENT ***")
