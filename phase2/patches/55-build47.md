# Patch 55 — SERIOUS SAM BUILD 47 (v1.47.0): PAD IN MENUS, NETRICSA LOOP, BUFFERED QUICK SAVE, FPS SPLIT (Claude's commit, as-is)

Status: **BUILT + PACKAGED + GATED from Claude's PR #1 commit
AS-IS** (Nate's hand-back rule, Dec 8: build Claude's changes as
they are; no diff audit, no edits to his code; the Azahar gate
runs alongside as additive reporting and does not hold
delivery). Source: PR #1 on Serious-Sam-New3ds, head
**1309edac** — one commit, 1309edac "Build 47 (patch 54): pad
in menus, NETRICSA loop, buffered quick save, FPS split" (his
patch numbering is one behind the local sequence, as with
B44/B45). **Shipped CIA: builds/sam3ds-BUILD47-178.cia
(4,098,496 B, SHA1 1619332d64a3897a8f050f6fb2704aa846e68d70)**;
TMD parse-back verified (parser control-validated against
B44's CIA → raw 1728 = 1.44.0, B45's → 1744 = 1.45.0, B46's →
1760 = 1.46.0): title 0x00040000053A1300, version raw 1776 =
**1.47.0**. ELF banner "Serious Sam 3DS Build 47". No SD
changes — layout v47 applies itself on first boot.

**Input (context):** Nate's B46 hardware run (his reports
relayed via Claude; the primary logs went to Claude): B46's
controls fixed the aim, and B46 took the same level-1 stretch
from ~16 to ~26 fps (Claude's B47 note; his test card cites
B46's in-game PHASE median of 39 ms). The B46 run's remaining
complaints are B47's items: the pad dead in the pause menu,
the NETRICSA loop, the quick-save freeze.

## 1. Fetch verification (the B45 lesson, applied in full)

All **14 files** in the PR's build47 subtree were fetched via
get_file_contents (text from resource.text) and verified
against head 1309edac by **git blob SHA-1 + size + md5**:
**zero mismatches** (log: phase2/build47/fetch-verify.log).
The build tree is build46's full Sources tree with the 12 PR
Sources files overlaid; every overlaid file re-md5'd in place
after copying — all match the verified PR bytes.

## 2. What B47 is (Claude's commit, as committed)

1. **Pad in the pause menu** — the game turned controller
   events off whenever a menu opened, and the 3DS menus run on
   those events; they now stay on, so the pad works in every
   menu (SDLInput.cpp in the changed set).
2. **NETRICSA loop fixed** — SELECT was doing two jobs
   (NETRICSA + touch keyboard); the keyboard swallowed the
   button release, so the game thought SELECT was still held.
   Now SELECT only toggles the keyboard; **tap X to use,
   double-tap X for NETRICSA** (the B47 LAYOUT, receipted
   `B47 LAYOUT ... v47 applied: 8/8`).
3. **Quick save** — was written to the SD card in thousands
   of tiny pieces and froze rather than crashed; now built in
   memory and written in one go, each step logged (`B47
   QSAVE` / `B47 SAVE` receipts; Stream.cpp/Stream.h in the
   changed set).
4. **FPS** — two more cuts to CPU work, plus **B47 RSPLIT**
   logging where each frame's time goes, so the next FPS
   round targets the biggest cost (Render.cpp in the changed
   set; his B46 baseline: ~16 → ~26 fps on the same stretch).

Changed files over B46's tree: SDLInput.cpp, SeriousSam.cpp
(LAYOUT v47 + PERF), Stream.cpp, Stream.h, Render.cpp,
Game.cpp, Network.cpp, Sam3DSBuild.h (47). Gfx_CTR.cpp,
Gfx_wrapper_CTR.cpp, Witness_CTR.h and TouchKB3DS.cpp are
byte-identical to build46's copies, as is the carried B45
draw validation.

## 3. Build

Fresh engine-build configured exactly as B46's (devkitARM
toolchain file, Release, USE_SYSTEM_SDL2=OFF,
SAM3DS_SDL2_PREFIX=tools/SDL2-3ds-install, ECC=build34's
native ecc, TFE=ON — final cache diffed against B46's:
identical). `make -j2` exit 0, "[100%] Built target ssam"
(+ the class-77 destructor check OK). Packaged with **his**
script (build-cia-build47.sh, unmodified): -ver 1776 derived
from Sam3DSBuild.h. Strings proof on the shipped .3dsx:
**B47 LAYOUT ×4, B47 PERF ×1, B47 QSAVE ×3, B47 SAVE ×2,
B47 RSPLIT ×1, B45 BADIDX ×1** (carried); B46 LAYOUT ×0
(superseded by v47).

## 4. Gate (CIA boot — summary; full report in
phase2/build47/gate-report.md)

Full visual path completed: selector PASS; menu PASS; load
PASS (B47 bottom tag, crisp text); intro cinematic legible;
in-game Hatshepsut approach rendered textured with healed
HUD and the location caption. Log: MEM receipt
linear=106,568 KB; **LAYOUT v47 8/8 fired; PERF fired;
RSPLIT ×10; QSAVE fired once end-to-end (done total=3122 ms,
no freeze, under emulation)**; VTXWIN ok; FIRSTBEGIN 0 /
HEAL 0 / MEMFAIL 0 / TexInit 0 / CENSUS 0; BADIDX/BADPOS/
HEAVY 0 in Azahar. The pad feel, the NETRICSA open/close
behaviour, the quick-save hitch and the FPS comparison vs
B46 are the hardware run's questions — Claude's card (PR
builds/test-card-build47.md) names them and the log lines to
bring back (B47 LAYOUT, B47 PERF, B47 QSAVE/SAVE, B47
RSPLIT, B28 PHASE meaneng vs B46 hardware's 39 ms median).
