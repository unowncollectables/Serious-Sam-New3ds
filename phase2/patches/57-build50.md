# Patch 57 — SERIOUS SAM BUILD 50 (v1.50.0): SMALL-BLOCK POOL (LEVEL-2 LOAD), STYLUS LAG FIX, SHARP TURNING, BRUSH/RENDER RECEIPTS (Claude's commit, as-is)

Status: **BUILT + PACKAGED + GATED from Claude's PR #1 head
AS-IS** (Nate's hand-back rule, Dec 8: build Claude's changes
as they are; no diff audit, no edits to his code; the Azahar
gate runs alongside as additive reporting and does not hold
delivery). Source: PR #1 on Serious-Sam-New3ds, head
**81b814b3** — a single commit over B49's head: "Build 50
(patch 57): small-block pool for the level-2 load, stylus
lag fix, sharp turning, brush/render receipts". (Numbering:
Claude's patches and the local sequence agree again at 57 —
his B48 record, local 55's subject, closed the one-off
offset.) **Shipped CIA: builds/sam3ds-BUILD50-178.cia
(4,104,128 B, SHA1 7f07982ecc3317d987ecd8348bbdf34a825e49ba)**;
TMD parse-back verified (parser control-validated against
B47's CIA → raw 1776 = 1.47.0): title 0x00040000053A1300,
version raw 1824 = **1.50.0**. ELF banner "Serious Sam
3DS Build 50". No SD changes.

## 1. Fetch verification (the B45 lesson, applied in full)

All **18 files** in the PR's build50 subtree were fetched
via get_file_contents (text from resource.text) and
verified against head 81b814b3 by **git blob SHA-1 + size
+ md5: zero mismatches** (log:
phase2/build50/fetch-verify.log). The build tree is
build49's full Sources tree with the 16 PR Sources files
overlaid; every overlaid file re-md5'd in place after
copying — all match the verified PR bytes. The tree delta
vs B49's tree is exactly the 7 files Claude's record
names (Memory.cpp, BrushArchive.cpp, Sam3DSBuild.h,
Render.cpp, RendASER.cpp, Game.cpp, SeriousSam.cpp);
everything else carried byte-identical, including the
B45 draw validation and the B49 refill fix.

## 2. What B50 is (Claude's commit, as committed)

1. **Small-block pool (Memory.cpp) — the headline.** His
   suspect for the level-2 stalls (B45 stopped at 79%,
   B49 at 90%): the allocator degrading as level 1's
   leftover memory fragments. Every AllocMemory and
   operator new/new[] of 16 KB or less now comes from a
   pool — 36 size classes, 64 KB slabs cut from 1 MB
   memalign chunks (capped at 40 MB of the 64 MB heap),
   one free list per class, O(1) alloc/free, ownership by
   address so FreeMemory/delete/ResizeMemory route pool
   blocks to the pool and everything else to free/realloc.
   Safety receipts on every `B50 POOL` line (printed at
   each LOADTIMER mark): a double free is magic-checked
   and skipped (`double=`), a non-block-start free is
   leaked never linked (`bad=`), a corrupted free-list
   link drops the rest of the list (`cut=`); oversize or
   pool-full falls back to malloc (`fallback=`,
   `chunkfail=`). He states plainly the cause is
   **unproven** — the pool plus the brush timing below
   are built so the next log convicts or clears the
   theory.
2. **Brush-load receipts (BrushArchive.cpp).**
   `B50 BRUSHLOAD slow brush=i/n ms= bytes=` for any
   brush ≥500 ms (followed by a POOL line), and a
   `B50 BRUSHLOAD done brushes= ms= slow= max_ms=
   max_brush=` summary at the stage's end. His aim: the
   level-2 brush stage stops degrading; level 1's brush
   stage (29.5 s on B49 hardware) and the entity/pass2
   read (56.9 s of B49's 125 s load) should also drop.
3. **Stylus lag (Game.cpp).** He found the delay: the
   drag was re-applied on every frame until the next
   game tick, so the view overshot and snapped back.
   The drag is now consumed on every CreateAction call,
   the per-frame prescan included — applied once, in the
   frame it's made.
4. **Sharp turning on (SeriousSam.cpp).**
   PSF_SHARPTURNING set on all 8 profiles every boot and
   inp_bAllowPrescan=1 — sticks should feel quicker too.
   Receipt: `B50 SHARPTURN on (N profiles switched)`.
5. **RSPLIT2 (Render.cpp + RendASER.cpp).** After each
   RSPLIT line, `B50 RSPLIT2` splits the renderer's
   biggest cost — setting up the area you're standing in
   (~13 ms/frame on B49 hardware) — into sector geometry
   vs the entities standing in the sector vs the sky
   background, so the next build can cut the slowest
   part instead of guessing.
6. Sam3DSBuild.h: 50. Packaging renamed
   (build-cia-build50.sh, sam3ds-build50-178.rsf).
   **Not touched:** the texture-721 BADPOS draw (dropped
   safely since B45).

His falsifiers, for the hardware log: level 2 still
stalls with low `fallback` → the allocator was not the
cause, and the BRUSHLOAD slow lines then name the brush
and its size; high bad/double/cut or a crash in
free/malloc → pool mixing, revert the pool; stylus
overshoots or jitters → revert the drag change.

## 3. Build

Fresh engine-build configured exactly as B49's (devkitARM
toolchain file, Release, USE_SYSTEM_SDL2=OFF,
SAM3DS_SDL2_PREFIX=tools/SDL2-3ds-install, ECC=build34's
native ecc, TFE=ON — key cache entries diffed against
B49's: identical). `make -j2` exit 0, "[100%] Built
target ssam" (+ the class-77 destructor check OK).
Packaged with **his** script (build-cia-build50.sh,
unmodified): -ver 1824 derived from Sam3DSBuild.h.
Strings proof on the shipped .3dsx: **B50 POOL ×1,
B50 BRUSHLOAD ×2, B50 SHARPTURN ×1, B50 RSPLIT2 ×1,
B48 RSPLIT ×1, B45 BADIDX ×1** (both carried), and the
"Serious Sam 3DS Build 50" banner. (His record notes the
changed files compile for ARM11 but were not linked in
his environment; this build is the first full link —
it linked clean.)

## 4. Gate (CIA boot — summary; full report in
phase2/build50/gate-report.md)

Full visual path completed: selector PASS; menu PASS
(legible after the soak); load PASS (B50 bottom tag,
crisp text; **'LOAD state done / game on' after ~315 s
of polling vs B49's ~135 s and B47's ~330 s on this
gate** — host variance spans that range, so the number
is recorded, not read as a direction); intro cinematic
legible with the "AIM: STYLUS (R HAND)" bottom surface;
in-game Hatshepsut approach rendered textured with
healed HUD and the location caption. Log: LAYOUT v47
8/8 fired; **B50 POOL ×11 with fallback/chunkfail/bad/
double/cut all zero on every line** (final: live
11,787,104, allocs 735,887); **B50 BRUSHLOAD done**
(335 brushes, 25,275 ms, 1 slow — brush 1 at 2,802 ms,
Azahar numbers); **B50 SHARPTURN fired** (8 profiles);
**B50 RSPLIT2 ×12**; INFLATESPLIT at state-done decode
9,084 / refill 11,943 (the B49 refill fix holds);
FIRSTBEGIN 0 / HEAL 0 / MEMFAIL 0 / TexInit 0 /
CENSUS 0; BADIDX/BADPOS/HEAVY 0 in Azahar. The level-2
load time, the stylus feel and the stopwatch numbers
are the hardware run's questions — Claude's card (PR
builds/test-card-build50.md) names them and the log
lines to bring back (B50 POOL, B50 BRUSHLOAD, B50
SHARPTURN, B50 RSPLIT2).
