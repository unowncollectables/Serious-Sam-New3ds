# Patch 18 — Build 12: texpad min-axis + FREEGUARD + state progress markers

Build 12 (UniqueId 0x53A0D, CTR-P-SAM13, title 0x00040000053A0D00).
Inputs: `crash-analysis-build11.md` (dump 26: _free_r walk off a
garbage chunk chain during ReadState's CTString frees; 315
C3D_TexInit failures on sub-8 axes), `hardware-verdict-build11.md`.
All markers rebranded B11 → B12; banner "Serious Sam 3DS Build 12"
(Console.cpp) and "SAM3DS BUILD 12 (texpad min-axis + freeguard)"
(BootMark3DS.cpp — the boot banner had lagged at BUILD 10 in
Build 11; fixed); engine log `build12.log`.

## 1. texpad — the proven texture bug (Gfx_wrapper_CTR.cpp)

citro3d's `C3D_TexInitWithParams` requires both axes to be powers
of two **and ≥ 8** (validation read out of the Build 11 ELF's
disassembly: `axis−8 ≤ 1016` plus a POT test, per axis). SE level
sets are full of sub-8 textures (1x1, 8x1, 1x4, …); Hatshepsut's
load failed 315 inits and dropped every one of those textures.

Fix, in `UploadTexture_CTR` immediately after the existing
NPOT→POT padding: raise any axis below 8 to 8, with a capped
(20) log line per padded texture:
`SAM3DS B12 texpad %dx%d -> %dx%d (citro3d min axis 8)`.
The per-level staging already edge-clamps the source into the
padded dims, and on a degenerate axis every padded row/column is a
copy of the single source row/column, so engine UVs in 0..1 sample
exactly what they sampled on GL. Level count, level walk and the
size cross-checks are untouched (citro3d clamps its own level dims
at 8 the same way, as the 512×512 lv7 upload in Build 11's log
already proved).

## 2. FREEGUARD — the crash, converted to evidence (Base/Memory.cpp)

Dump 26's mechanism (crash-analysis-build11.md §3): during
`CWorld::ReadState_new_t` → `CEntity::ReadProperties_t` →
`operator>>(CTStream&, CTString&)`, the `FreeMemory` of a string's
previous buffer walked a chunk chain whose headers were bulk
non-allocator data and faulted at FAR 0x8EAE41E8. The corrupting
write was **not** found in any audited path (texture upload,
swizzle, registry, staging ring, failed-texture aftermath — all
cleared with evidence). This patch does not claim to fix the
sprayer; it makes the next occurrence identify itself and survive:

`FreeMemory` now validates the dlmalloc chunk header before
freeing:
- pointer must lie in the application memory window
  [0x08000000, 0x20000000) and be 8-aligned — tested **before** any
  dereference;
- the size field (at mem−4) must not carry IS_MMAPPED (this
  toolchain's dlmalloc is sbrk-only), its masked size must be in
  [16, 256 MB], and the computed next-chunk address (chunk + size)
  must still lie inside the window — Build 11's wild address falls
  outside it.

An insane header is logged (first 10) as
`SAM3DS B12 FREEGUARD insane chunk mem=%p sizefield=0x%08x caller=%p -- free skipped`
and the free is **skipped** — a bounded leak instead of a dead heap
chain. Scope note: the guard covers the engine allocator
(FreeMemory users: CTString, entities, world). Raw `free()` call
sites (the wrapper's staging buffers) bypass it by design; their
buffers are canary-checked at the swizzle seam instead.

## 3. State progress markers (World/WorldIO.cpp)

`ReadState_new_t`'s deserialisation loop (the loop Build 11 died
in, previously uninstrumented) now prints
`SAM3DS B12 LOAD state begin entities=%d` before it and
`SAM3DS B12 LOAD state entity %d/%d` every 128 entities. The
patch 17 LOAD brackets (begin / brushes done / state done /
FAILED) are unchanged apart from the rebrand.

## 4. What success looks like

`LOAD begin` → texpad lines (no `C3D_TexInit … failed`) →
`LOAD brushes done` → `LOAD state begin entities=1585` → progress
stamps → `LOAD state done / game on` → the Hatshepsut spawn view.
A FREEGUARD line followed by `state done` is the second-best
outcome: the corruption recurs, is named with its caller, and the
load survives it — Build 13 then hunts the sprayer with an
entity-range and a caller address in hand.
