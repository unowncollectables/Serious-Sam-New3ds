# Patch 58 — SERIOUS SAM BUILD 51 (v1.51.0): ONE-BLOCK POOL RESERVATION, READAHEAD CAP FROM THE REAL HEAP, PORTAL-CACHE SKY FIX, B51 MEM CENSUS (Claude's commit, as-is)

Status: **BUILT + PACKAGED + GATED from Claude's PR #1 head
AS-IS** (Nate's hand-back rule, Dec 8: build Claude's changes
as they are; no diff audit, no edits to his code; the Azahar
gate runs alongside as additive reporting and does not hold
delivery). Source: PR #1 on Serious-Sam-New3ds, head
**ec4f69a5** — "Build 51 (patch 58)". **Shipped CIA:
builds/sam3ds-BUILD51-178.cia (4,104,640 B, SHA1
5dcfe16ed0910b4d9f2009174748be35867f659d)**; TMD parse-back
verified (parser control-validated against B47's CIA → raw
1776 = 1.47.0): title 0x00040000053A1300, version raw 1840 =
**1.51.0**. ELF banner "Serious Sam 3DS Build 51". No SD
changes. **Gate headline: the run DIED IN THE LEVEL-1 LOAD
— see §4.**

## 1. Fetch verification (the B45 lesson, applied in full)

All **20 files** in the PR's build51 subtree were fetched
via get_file_contents (text from resource.text) and
verified against head ec4f69a5 by **git blob SHA-1 + size
+ md5: zero mismatches** (log:
phase2/build51/fetch-verify.log). His patch record
(phase2/patches/58-build51.md in the PR) and test card
(builds/test-card-build51.md) were fetched and verified
the same way (record 2,126 B; card blob matches the
listed SHA). The build tree is build50's full Sources
tree with the 18 PR Sources files overlaid; every
overlaid file re-md5'd in place after copying — all
match the verified PR bytes. The tree delta vs B50's
tree is exactly 4 files: **Memory.cpp,
ParallelPreload.cpp, Sam3DSBuild.h, RenderAdding.cpp**
(Render.cpp rides byte-identical — the portal change
lives in RenderAdding.cpp, which Render.cpp #includes);
everything else carried byte-identical, including the
B45 draw validation, the B49 refill fix and the B50
pool/brush/stylus/sharp-turn code B51 modifies.

## 2. What B51 is (Claude's commit, as committed)

From Nate's B50 hardware run: level 2 **crashed**
out-of-memory loading its textures — 22 MB free, all in
small pieces, one 349 KB block needed. Claude convicts
his own B50 change: the pool grabbed memory in 1 MB
pieces at random times, splitting the free space up.

1. **Pool in one piece (Memory.cpp).** The pool now
   reserves a **single 24 MB region at its first
   allocation** (static init, empty heap), so it sits
   at the bottom of the heap. No more memalign chunks
   during play; once the region is full, small blocks
   go to malloc. Classes, free lists, guards and
   receipts unchanged — `chunks=` in the POOL line now
   reads 24, and `chunkfail=1` would mean the
   reservation failed and the pool is off.
2. **Readahead sized from the real heap
   (ParallelPreload.cpp).** The texture preloader's cap
   is now a third of the actual free heap (mallinfo
   free plus heap not yet grown into, of 64 MiB),
   clamped **between 2 and 12 MB**. It used to be
   (178 MB grant − highwater)/4, which always clamped
   to 32 MB of a 64 MB pool. (B49's level-2 window
   peaked at 11.5 MB.)
3. **Per-sector portal lists (RenderAdding.cpp).**
   B50's timing found the sky background costing
   ~11 ms on every frame (RSPLIT2 bg=11.3, a third of
   the frame). `AddZoningSectorsAroundEntity` now
   walks a cached list of each sector's portal
   polygons instead of every polygon in the sector;
   the cache is rebuilt at every world-load mark and
   each entry is checked against the sector's polygon
   array and count. Aim: bg= drops from 11.3 ms
   toward ~1 ms, and RSPLIT init with it. **His
   stated tell: if the sky or anything seen through a
   doorway goes missing, the fix is misbehaving.**
4. **B51 MEM census (Memory.cpp).** `B51 MEM tag=
   linfree= heapfree= heapinuse=` at every LOADTIMER
   mark — linear-memory headroom data before anyone
   moves the 64/114 heap/linear split.
5. Sam3DSBuild.h: 51. Packaging renamed
   (build-cia-build51.sh, sam3ds-build51-178.rsf).
   **Not touched:** the texture-721 BADPOS draw
   (dropped safely since B45).

His falsifiers: an ALLOCFAIL again → memory, not
fragmentation — read B51 MEM before changing the
split; bg= unchanged → the cost is not the polygon
scan (TestSphere and the sectors' BSP trees are next);
missing sky or missing areas through portals → the
portal cache is wrong, revert item 3. **Open question
carried:** the B50 crash hit before level 2's map
geometry loaded, so that part's fix state is still
unknown — his ask is to time the level-2 load again.

## 3. Build

Fresh engine-build configured exactly as B50's (devkitARM
toolchain file, Release, USE_SYSTEM_SDL2=OFF,
SAM3DS_SDL2_PREFIX=tools/SDL2-3ds-install, ECC=build34's
native ecc, TFE=ON — key cache entries diffed against
B50's: identical). `make -j2` exit 0, "[100%] Built
target ssam" (+ the class-77 destructor check OK).
Packaged with **his** script (build-cia-build51.sh,
unmodified): -ver 1840 derived from Sam3DSBuild.h.
Strings proof on the shipped .3dsx: **B50 POOL ×1,
B51 MEM ×1, B50 RSPLIT2 ×1, B48 RSPLIT ×1, B50
SHARPTURN ×1, B50 BRUSHLOAD ×2, B45 BADIDX ×1**
(carried), and the "Serious Sam 3DS Build 51" banner.
(His record notes the changed files compile for ARM11
but were not linked in his environment; this build is
the first full link — it linked clean.)

## 4. Gate (CIA boot — summary; full report in
phase2/build51/gate-report.md)

Selector PASS; menu PASS (legible after the soak).
**The load FAILED: the game died during
preload-textures with `ALLOCFAIL site=AllocMemory
size=699048 caller=0x185c44 … freearena=9157040` →
`FatalError: Not enough memory (699048 bytes
needed)!`, and Azahar returned to its title list.**
'LOAD state done / game on' never appeared — no gate
L1 load time this run (B50: ~315 s of polling to
game-on on this same gate; B50's gate log ALLOCFAIL 0,
full path). The reservation receipts fired exactly as
designed — **POOL chunks=24 on all four marks,
chunkfail=0, safety counters all zero** — and **B51
MEM fired at every mark** (load-begin: linfree=89,997
KB, heapfree=6,180 KB, heapinuse=26,915 KB): the heap
entered the texture preload with ~6 MB free outside
the 24 MB reservation and in-use blocks, and the
preload then had no contiguous 699 KB. RSPLIT2 and
BRUSHLOAD never printed (the death preceded brushes
and any in-world frame), so **the sky fix has no gate
read this run**. Carried systems live: VTXWIN present,
LAYOUT v47 8/8, SHARPTURN fired, INFLATESPLIT at
load-begin decode 1,199 / refill 1,876; FIRSTBEGIN /
HEAL / TexInit / CENSUS / MEMFAIL all 0. The hardware
run is the verdict that counts (Claude's card 51:
level 2 timed again; sky and doorways watched; level
1 smoothness vs B50) — if hardware's level-1 load
completes, Azahar's heap pressure is the divergence;
if it dies the same way, the B51 MEM lines in the
gate report are the data Claude asked for before
anyone moves the heap/linear split.
