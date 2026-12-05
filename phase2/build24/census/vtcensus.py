#!/usr/bin/env python3
"""Vtable census: for every _ZTV* (vtable) symbol in the B23 ELF, check the
deleting-destructor slot (vptr+0x44, the slot CEntity::Destroy's inlined
RemReference tail-jumps through) and report any NULL virtual slots."""
import subprocess, struct, sys, re

ELF = sys.argv[1]
NM = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-nm"
READELF = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-readelf"

secs = []
out = subprocess.check_output([READELF, "-S", "-W", ELF]).decode()
for line in out.splitlines():
    m = re.search(r"\]\s+(\S+)\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)", line)
    if m:
        addr, off, size = int(m.group(3), 16), int(m.group(4), 16), int(m.group(5), 16)
        if addr and size:
            secs.append((addr, off, size))
data = open(ELF, "rb").read()

def read_mem(vaddr, n):
    for addr, off, size in secs:
        if addr <= vaddr < addr + size:
            o = off + (vaddr - addr)
            return data[o:o + n]
    return None

syms = {}
out = subprocess.check_output([NM, ELF]).decode()
for line in out.splitlines():
    p = line.split()
    if len(p) >= 3:
        syms[p[2]] = int(p[0], 16)

vtables = {n: a for n, a in syms.items() if n.startswith("_ZTV") or "_ZTV" in n}
print(f"vtables: {len(vtables)}")
bad = []
for name, addr in sorted(vtables.items()):
    # vtable object: [offset-to-top][typeinfo][fn0][fn1]... ; vptr = addr+8
    raw = read_mem(addr + 8, 0x60)
    if raw is None or len(raw) < 0x48:
        continue
    w = struct.unpack("<24I", raw)
    d0 = w[0x44 // 4]
    zeros = [i for i, v in enumerate(w) if v == 0]
    if d0 == 0 or zeros:
        bad.append((name, addr, d0, zeros))
        print(f"{name} @{addr:#010x}: D0(vptr+0x44)={d0:#x} zero slots(idx from vptr)={zeros}")
print(f"\nvtables with NULL D0 or any NULL slot: {len(bad)}")

# focus: level classes, MP flavour
level = """BackgroundViewer BlendController Bouncer Camera CameraMarker CrateBus
Devil DevilMarker EffectMarker EnvironmentParticlesHolder Eruptor GradientMarker
Light Lightning Marker ModelHolder2 MovingBrush MovingBrushMarker MusicChanger
MusicHolder PhotoAlbum PlayerActionMarker PlayerMarker PyramidSpaceShip
PyramidSpaceShipMarker SoundHolder StormController Switch TextFXHolder
TimeController TouchField Trigger WorldBase WorldLink WorldSettingsController""".split()
print("\n--- level classes: vtable D0 slot ---")
for cls in level:
    for pre in ("SAMMP__ZTV", "_ZTV"):
        # vtable symbol for class C<cls>: _ZTV<len>C<cls>  (with SAMMP_ prefix variant)
        cname = f"C{cls}"
        sym = f"{pre}{len(cname)}{cname}"
        if sym in vtables:
            addr = vtables[sym]
            raw = read_mem(addr + 8, 0x48)
            w = struct.unpack("<18I", raw)
            print(f"{cls:28s} {sym:45s} D0={w[0x44//4]:#010x}")
