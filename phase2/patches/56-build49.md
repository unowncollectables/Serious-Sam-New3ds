# Patch 56 — SERIOUS SAM BUILD 49 (v1.49.0): ZIP REFILL FIX (LOAD TIME), AIM STYLES, LEVEL-END FIX (Claude's commits, as-is)

Status: **BUILT + PACKAGED + GATED from Claude's PR #1 head
AS-IS** (Nate's hand-back rule, Dec 8: build Claude's changes
as they are; no diff audit, no edits to his code; the Azahar
gate runs alongside as additive reporting and does not hold
delivery). Source: PR #1 on Serious-Sam-New3ds, head
**0871b3c7** — four commits over B47's head: 484d586c
"Build 48: level-end quit fix, stylus aim toggle, VFP
RunFast, RSPLIT vis split", 78a665a0 "Build 49: aim styles
for either hand", f05a37a5 "Build 49: restore stock model
LOD", 0871b3c7 "Build 49: zip refills read only the entry's
remaining compressed bytes". B48 exists only as a stepping
stone in the branch's history; the head (B49) is what was
built. (Numbering: Claude's commits call B48/B49 his
patches 55/56; the local sequence records this as patch 56,
local 55 being B47 — the same one-off offset as B44/B45.)
**Shipped CIA: builds/sam3ds-BUILD49-178.cia (4,100,544 B,
SHA1 bd780eac11e9e214d1ed85e4dea29db86d267423)**; TMD
parse-back verified (parser control-validated against
B47's CIA → raw 1776 = 1.47.0): title 0x00040000053A1300,
version raw 1808 = **1.49.0**. ELF banner "Serious Sam
3DS Build 49". No SD changes.

## 1. Fetch verification (the B45 lesson, applied in full)

All **16 files** in the PR's build49 subtree were fetched
via get_file_contents (text from resource.text) and
verified against head 0871b3c7 by **git blob SHA-1 + size
+ md5: zero mismatches** (log:
phase2/build49/fetch-verify.log). The build tree is
build47's full Sources tree with the 14 PR Sources files
overlaid; every overlaid file re-md5'd in place after
copying — all match the verified PR bytes. (One process
note: the first tree copy's `cp -a` ownership warnings
aborted the overlay step in the same command chain; the
overlay was re-run separately and the re-md5 pass is what
caught it — verification before build, as designed.)

## 2. What B48+B49 are (Claude's commits, as committed)

1. **Load time — the headline (0871b3c7, Unzip.cpp).**
   Every zip refill read a full BUF_SIZE (128 KB) from the
   GRO archive whatever the entry's size; a level opens
   ~1,500 entries, most far smaller than 128 KB compressed
   (~190 MB read to use a fraction of it). His in-code
   comment prices B47: refill_ms=45,513 of the load,
   decode only 4,827. B49 reads only the entry's remaining
   compressed bytes. Claude's expectation: level 1 loads in
   well under half of B47's ~70 s, and the level-2 load
   that stalled at 78% in B45 speeds up a lot.
2. **Level-end quit fix (B48).** Finishing level 1 and
   pressing B on the stats screen closed the game; it now
   goes on to load level 2 (Sand Canyon).
3. **Aim styles (B48 toggle + B49 styles).** Stylus aim on
   the bottom screen; SELECT cycles three styles — AIM:
   STYLUS (R hand, the default), AIM: STYLUS (L hand),
   AIM: STICKS (the old C-stick layout) — with the bottom
   screen naming the active style and its bindings.
4. **FPS instrumentation + one restore (B48/B49).** B48
   RSPLIT now times the visibility code in three parts
   (init / portals / scan) so the next FPS build targets
   the slowest one instead of guessing — the vis code
   itself is unchanged; B48 also enables VFP RunFast. B49
   restores stock model LOD (mdl_fLODMul=1.0, receipted
   "B49 PERF mdl_fLODMul=1.0 (full-detail enemies)"),
   undoing B46's 2.0 LOD loosening now that the frame
   budget has room.

Changed files over B47's tree: Unzip.cpp (the refill fix),
SDLInput.cpp (aim styles), TouchKB3DS.cpp (touch aim +
AIMSTYLE receipt), SeriousSam.cpp (layout/styles), 
Render.cpp + RendASER.cpp (RSPLIT vis split), Game.cpp
(level-end), Sam3DSBuild.h (49). Byte-identical carried:
Stream.cpp/h, Gfx_CTR.cpp, Gfx_wrapper_CTR.cpp,
Witness_CTR.h, Network.cpp, and the B45 draw validation.

## 3. Build

Fresh engine-build configured exactly as B47's (devkitARM
toolchain file, Release, USE_SYSTEM_SDL2=OFF,
SAM3DS_SDL2_PREFIX=tools/SDL2-3ds-install, ECC=build34's
native ecc, TFE=ON — key cache entries diffed against
B47's: identical). `make -j2` exit 0, "[100%] Built target
ssam" (+ the class-77 destructor check OK). Packaged with
**his** script (build-cia-build49.sh, unmodified): -ver
1808 derived from Sam3DSBuild.h. Strings proof on the
shipped .3dsx: **B49 PERF ×1, SAM3DS B49 AIMSTYLE ×1,
B48 RSPLIT ×1, B48 FPSCR ×1, B45 BADIDX ×1** (carried),
the "AIM: STYLUS (R hand)" / "(L hand)" / "AIM: STICKS"
bottom-screen strings, and the "Serious Sam 3DS Build 49"
banner.

## 4. Gate (CIA boot — summary; full report in
phase2/build49/gate-report.md)

Full visual path completed: selector PASS; load PASS
(B49 bottom tag, crisp text; **'LOAD state done / game on'
after ~135 s of polling vs B47's ~330 s and B46's ~150 s
on this gate**); intro cinematic legible with the new
"AIM: STYLUS (R HAND)" bottom surface; in-game Hatshepsut
approach rendered textured with healed HUD and the
location caption. Log: LAYOUT v47 8/8 fired; B49 PERF
fired (LOD 1.0); RSPLIT ×6 with the three-part vis split;
INFLATESPLIT at state-done decode 8,949 / refill 11,829
(Azahar cumulative — refill now the same order as decode);
FIRSTBEGIN 0 / HEAL 0 / MEMFAIL 0 / TexInit 0 / CENSUS 0;
BADIDX/BADPOS/HEAVY 0 in Azahar. The stopwatch load time,
the aim-style feel, and the level-2 transition are the
hardware run's questions — Claude's cards (PR
builds/test-card-build48.md + test-card-build49.md) name
them and the log lines to bring back (B48 FPSCR, B48
RSPLIT, B49 AIMSTYLE, LOAD begin
world=Levels/02_SandCanyon.wld, B28 PHASE meaneng).
