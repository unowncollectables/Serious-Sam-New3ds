# Sam Build 12 hardware verdict — Nate's run + log + dump 27, Dec 4, 2026

Nate: "ALMOST THERE". The run (build12.log, 1,476 lines;
crash_dump_00000027.dmp; boot-e9b88a9f.log):

- `LOAD begin world=Levels/01_Hatshepsut.wld` → texpad lines (the
  315 `C3D_TexInit … failed` lines of Build 11 are GONE — texpad
  is hardware-proven) → `LOAD brushes done`
- `LOAD state begin entities=1585` → markers for entities 0 and
  128 → **death before the 256 marker**. No FREEGUARD line fired.

Dump 27 (full analysis: crash-analysis-build12.md): the same
`_free_r` death as Build 11 — pc `_free_r + 0x3C`,
`ldr r3, [r4, #4]`, FAR 0x11DD589C; identical call chain
(FreeMemory ← operator>>(CTStream&, CTString&) ←
CEntity::ReadProperties_t ← CWorld::ReadState_new_t), identical
sp (0x08007438), DTRS/PRPS chunk IDs in flight again.

Why FREEGUARD stayed silent: the freed chunk's size field was
0x08EEABA0 — pointer-shaped garbage (~142.9 MiB, 8-aligned, flag
bits clear) that passed all three window-relative checks, and
the computed next chunk (0x11DD5898) was inside the app window
but unmapped. Lane DUMP's ground truth from the dump's own
registers: dlmalloc's top chunk sat at 0x091CF430, leaving only
3,032,888 B of heap above the freed chunk — the claimed size is
~49× the entire remaining heap. The guard validated the header;
the header was plausible-looking garbage.

Offline .wld forensics (build13/wld-entity-window.md) closed the
file-content branch: the retail stream parses in exact lockstep,
1585/1585 entities, and the crashing entity is confirmed as #141
(Trigger, uid 2216) — its dying read is a length-0 DTRS string
property, byte-identical to a read entity #78 survived. The
corruption predates the read; the DTRS free is merely where it
gets detected (Build 11 detected it at #103, same signature).

Build 13 (patch 19) answers with break-relative FREEGUARD bounds
(size ≤ sbrk(0) − chunk — dump 27's free fails by ~49× before any
dereference) and state markers every 32 entities.
