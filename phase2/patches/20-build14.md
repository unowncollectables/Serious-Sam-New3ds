# Patch 20 — Build 14: FREEGUARD v3 + allocation registry + REGROW

Build 14 (UniqueId 0x53A0F, CTR-P-SAM15, title
0x00040000053A0F00). Inputs: `crash-analysis-build13.md`
(dump 28: FREEGUARD caught 25 insane frees and the load
survived Build 12's killer entity #141, then died at entity
#1145 on a header — size field 0x14, prev_size 0x13 — that
passed every patch-19 check), `build14/lane-a-verify.md`
(independent verification of the dump trace, zero refutations;
realloc() identified as an unguarded header-trusting path),
`build14/lane-b-pattern-hunt.md` (catch census + sprayer
pattern). All markers rebranded B13 → B14; banner "SAM3DS
BUILD 14 (freeguard v3 + alloc registry + state markers/32)";
engine log `build14.log`.

## 1. Why Build 13's guard passed the killing free

The freed block (mem 0x08C89C00) carried size field **0x14**
and prev_size **0x13**. Patch 19's guard masked the size with
~7 → 16: legal-looking, break-bounded, 8-aligned. `_free_r`
masks only bit 0 → 20: not a multiple of 8, never a dlmalloc
chunk size. The guard tested flag bit 1 (IS_MMAPPED) but not
bit 2 (NON_MAIN_ARENA) — set in 0x14, and impossible in this
sbrk-only single-arena dlmalloc. prev_size was never read by
the guard; it is the word _free_r died on (backward
consolidation to p−0x13, fd/bk = 0x11000000/0x12000000, write
fault at 0x1100000C). The 25-line log cap was **not** a
factor: source inspection shows it gates only the CPrintF;
the skip is unconditional.

## 2. FREEGUARD v3 (Engine/Base/Memory.cpp)

Validation factored into `Sam3DSHeaderInsane()`, used by both
FreeMemory and ResizeMemory. It reads only the block's own
two header words, after the pointer is proven in-window and
8-aligned, and judges the header **as _free_r will**:

- flag bits 1 and 2 both clear (IS_MMAPPED, NON_MAIN_ARENA);
- size-with-bit-0-masked in [16, 256 MB], **8-aligned**, and
  chunk + size ≤ current sbrk break, chunk ≥
  `__malloc_sbrk_base` (patch-19 break bounds retained);
- when PREV_INUSE is clear, prev_size must be a legal chunk
  size: 8-aligned, ≥ 16, ≤ heap bytes below this chunk.

Dump 28's header fails three checks independently. The log
line gains the prevsize word; the print cap rises 25 → 64;
**every** skipped free is counted (`Sam3DSFreeGuardSkipped`)
and the total prints in WorldIO's `state done` line.

## 3. Allocation registry (the sprayer tripwire)

While `CWorld::Load_t` runs (window opened/closed in
WorldIO.cpp, covering brushes, dictionary preload, entity
creation and the state read), `AllocMemory` tags each block
in a static 65,536-entry side table: pointer, size field as
malloc wrote it (& ~1), requested size, allocating caller.
Pointers are unchanged; outside the window the allocator is
stock. At `FreeMemory`:

- **Hit + field unchanged** → normal free (entry removed).
- **Hit + field changed** → the header was overwritten after
  allocation: free skipped, entry removed, `REGSIZE` line
  names mem, registered vs current field, allocating and
  freeing callers (32 printed, all counted).
- **Miss** → pre-window block; v3 header checks alone decide;
  counted, first 8 printed (`REGMISS`) for visibility.

Table pressure degrades honestly: past 90% live or a
256-probe exhaustion, `REGFULL` prints once and the registry
falls back to header-only checks. Window close prints
live/peak/hit/miss/mismatch/regrow/overflow stats. Known
limits, stated plainly: direct `realloc` outside
ResizeMemory would stale an entry (a later free of the new
pointer is then a miss — safe direction); blocks allocated
in-window but freed after close are never cross-checked;
payload overwrites are invisible to it.

## 4. REGROW (ResizeMemory hardening)

Lane A-verify: `GrowMemory`/`ResizeMemory` reaches CTString
buffers (CTString.cpp:91 operator+=, :560 InsertChar) and
the stream buffer (Stream.cpp:1202) during the state read,
and realloc() trusts the old header exactly like free(). In
the window, an insane or registry-mismatched old block is
never handed to realloc(): a fresh buffer is allocated via
AllocMemory, the registered payload copied (for an
unregistered insane block, slSize bytes — in-heap in
practice, and strictly safer than realloc's walk), the
poisoned block leaked, and the save logged as `REGROW`
(16 printed, all counted). Sane blocks take the stock
realloc path, with the registry entry moved to the new
pointer.

## 5. What success looks like

`REGWINDOW open` → `LOAD begin` → … → `LOAD state done /
game on (freeguard skipped=N)` → `REGWINDOW close: …` → the
Hatshepsut spawn view. A run that prints REGSIZE/REGROW lines
and still finishes is the second-best outcome: the sprayer
struck, its victims are named with allocation sites, and the
load survived. If it still dies in the loop, the registry
stats + markers bracket the neighbourhood, and any REGSIZE
line is the first direct evidence of *which* block the
sprayer touched and *who allocated it*.
