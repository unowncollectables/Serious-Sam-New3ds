# Sam Build 11 — Luma crash analysis (dump 26), Dec 4, 2026

Analyst pass on `crash_dump_00000026.dmp` (3,260 B, from Nate's
hardware, Build 11 = sam3ds-BUILD11-178.cia, title ID
0x00040000053A0C00 / CTR-P-SAM12 — confirmed from the dump's
additional-data section: process "Serious ", title word 0x053A0C00).
Companion files: `build11-66c574db.log` (1,608 lines) and Nate's
photo of the run. Symbolicated against the preserved Build 11 ELF
(`phase2/runs/ssam-tfe-BUILD11.elf`). The fix is patch 18 (Build 12).

## 1. How far the run got (log + photo)

Further than any build before it. Nate copied the loose `Levels`
folder into `sdmc:/sam3ds/data/` (the Build 11 card's missing-data
fix), started New Game → Tourist, and the photo shows the Hatshepsut
**level-intro parchment on screen** ("HATSHEPSUT TEMPLE" + the
loading line) before the crash. The log agrees, stage by stage:

- `SAM3DS B11 LOAD begin world=Levels/01_Hatshepsut.wld` (line 1229)
- `SAM3DS B11 LOAD brushes done` (line 1436) — the world geometry
  parsed end to end
- 315 × `C3D_TexInit … failed` lines interleaved through the whole
  load window (lines 1231–1608)
- The log ends mid-burst. **No `LOAD state done`, no `LOAD FAILED`** —
  the process died inside `CWorld::Read_t`, in the entity-state phase
  after the brushes. WORLDCLIP never printed: no world frame was ever
  rendered.

## 2. Dump parse (Luma3DS exception dump, format v1.3)

Header: magic/version as before, processor 11, total 3,260 B,
register dump 92 B, code dump 96 B, stack dump 3,016 B, additional
16 B (40+92+96+3016+16 = 3,260 ✓). This is a genuine CPU exception
dump, not a svcBreak: the stack is 3 KB of live frames.

| Reg | Value | Note |
|-----|-------|------|
| r0 | 0x003C0000 | the freed chunk's size field, masked (see §3) |
| r1 | 0x08993000 | the pointer being freed (mem) |
| r2 | 0x00555158 | malloc internals (.bss) |
| r3 | 0x85D911EC | the "next chunk"'s size field — garbage |
| r4 | 0x08D52FF8 | computed next-chunk address (chunk + size) |
| r5 | 0x8EAE41E4 | computed chunk-after-next |
| r7/r8 | 0x004BAA40 / 0x004BAA5A | .rodata (type-name strings) |
| r9 | 0x005A49D4 | .bss |
| sp | 0x08007438 | |
| lr | 0x08992FF8 | = mem − 8: _free_r uses lr as the chunk pointer (scratch, not a return address) |
| pc | 0x004A1904 | **`_free_r + 0x258`** — see §3 |
| cpsr | 0x680F0010 | user mode |
| DFSR | 0x0000100E | translation fault, read |
| FAR | 0x8EAE41E8 | = r5 + 4 — unmapped |

The live call chain, read off the stack dump (return addresses,
deepest last): `_free_r` ← `FreeMemory` ← `operator>>(CTStream&,
CTString&)` (sp+20, 0x00127790) ← `CEntity::ReadProperties_t`
(sp+44, 0x0013A240) ← `CEntity::Read_t` (sp+156) ←
`CLiveEntity::Read_t` ← `CRationalEntity::Read_t` ←
`CWorld::ReadState_new_t` (sp+276) ← `CWorld::ReadState_t` ←
`CWorld::Read_t` ← `CWorld::Load_t` (sp+444) ←
`CNetworkLibrary::StartPeerToPeer_t` ← `CGame::NewGame` ← menu.
The stack also holds the stream chunk IDs in flight: "PRPS"
(sp+168) and "DTRS" (sp+24) — a property read, on the translatable-
string path, was in progress.

## 3. The fault, instruction by instruction

`_free_r` (newlib dlmalloc) at the fault, from the ELF disassembly:

```
4a18d0: ldr r0, [r1, #-4]    ; r0 = size field of the chunk at mem-8
4a18d8: sub lr, r1, #8       ; lr = chunk p = 0x08992FF8
4a18dc: bic ip, r0, #1       ; ip = size = 0x003C0000
4a18e0: add r4, lr, ip       ; r4 = next chunk = 0x08D52FF8
4a18e8: ldr r3, [r4, #4]     ; r3 = next chunk's size = 0x85D911EC
4a1900: add r5, r4, r3       ; r5 = 0x8EAE41E4
4a1904: ldr r5, [r5, #4]     ; FAULT — FAR 0x8EAE41E8, unmapped
```

Every register in the dump matches this trace exactly (r4, r5, r3,
lr all check out arithmetically). **Verdict: free() was handed a
pointer whose chunk header is not allocator data.** The "size"
0x3C0000 (~3.75 MB) is not a size any CTString buffer ever had —
`operator>>` frees the string's previous buffer, and a constructed
CTString holds a `StringDuplicate("")` or a short property value.
The next chunk's "size" (0x85D911EC) is high-entropy garbage. So
either the CTString's `str_String` field was overwritten with a
non-allocation pointer (0x08993000, page-aligned, mid-buffer
looking), or the real chunk's header was overwritten in place. Both
readings agree on the operative fact: **heap metadata / a heap
pointer contained bulk non-allocator data by the time the state
phase freed it** — a corruption written earlier in the load, first
detected here.

## 4. The TexInit failures: a real bug, but not this crash

315 failures, every one with a sub-8 axis (1x1, 8x1, 4x1, 1x2, 1x4,
1x8, 2x1…). The rule is proven from citro3d's own code in the Build
11 ELF: `C3D_TexInitWithParams` (0x003E7BB0) validates each axis as
`axis−8 ≤ 1016` (i.e. 8 ≤ axis ≤ 1024) **and** power-of-two, and
returns false otherwise. PICA textures are 8×8 tiles; a 1- or
2-pixel axis cannot exist. SE's level sets are full of such textures
(tiny gradients, flares, markers) — on GL they are legal; here every
one was silently dropped (315 missing textures would have shown in
the spawn view even if the crash had not happened).

Are the failures the crash's cause? **No — exonerated by audit.**
On failure `UploadTexture_CTR` returns before any allocation or
upload; the registry entry stays `bAllocated = FALSE`, and every
consumer of a texture (bind in CTR_EmitState and the probe path,
MimicTexParams, delete, flush) is guarded on `bAllocated`. The
registry itself is a bounded static array (1024 entries,
NULL-on-full handled). The upload path's own heap traffic
(malloc/free of the linear + staging buffers) is canary-checked per
level — the log contains **zero** canary stomps, zero level-size
mismatches, zero malloc failures across the whole load. Whatever
sprayed the heap is not in the audited texture path.

## 5. What is NOT proven

The identity of the corrupting write. Candidates were audited and
cleared: the CTR texture upload/swizzle path (§4), the texture
registry, the staging ring (a dedicated linear buffer — an overflow
there wraps onto vertex data, not malloc metadata), and the failed-
texture aftermath. The corruption was already in place before the
state-phase string reads began freeing through it; the brush phase
(the only other heavy allocator user in the window) is engine stock
code that loads this same world on desktop. Build 12 therefore
ships (a) the proven texture fix, and (b) a guard that turns any
recurrence into evidence (patch 18 §2) — not a claimed root-cause
fix for the crash.

## 6. Build 12 (patch 18)

1. **texpad**: `UploadTexture_CTR` raises each padded axis to
   citro3d's 8px minimum (edge-clamped staging already makes the
   padded rows/columns copies of the source edge, so 0..1 UV
   sampling is unchanged). Capped `texpad` log lines prove it on
   hardware; the 315-failure spam should be gone.
2. **FREEGUARD**: `FreeMemory` validates the dlmalloc chunk header
   before freeing (pointer in the application window and 8-aligned,
   tested before any dereference; size field not-mmapped, masked
   size in [16, 256 MB], computed next-chunk address still inside
   the window — Build 11's wild 0x8EAE41E4 falls outside). An insane
   header is logged with pointer, size field and caller, and the
   free is skipped: a bounded leak instead of a dead heap chain.
3. **State progress markers**: `ReadState_new_t` brackets its
   entity-deserialisation loop and stamps every 128 entities, so a
   recurrence names its neighbourhood in the log.
4. LOAD brackets stay in; markers rebranded B12; engine log
   `build12.log`; banner "SAM3DS BUILD 12 (texpad min-axis +
   freeguard)".

Success on hardware looks like: `LOAD brushes done` →
`LOAD state begin entities=…` → progress stamps →
`LOAD state done / game on`, with zero `C3D_TexInit … failed` lines.
A FREEGUARD line instead of a dump is also a win: it names the
first insane free and the load continues past it.
