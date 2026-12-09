# Patch 54 — SERIOUS SAM BUILD 46 (v1.46.0): STICK AXES + C-STICK ×2, CONSOLE BUTTON LAYOUT, FPS PASS (Claude's commits, as-is)

Status: **BUILT + PACKAGED + GATED from Claude's PR #1 commits
AS-IS** (Nate's hand-back rule, Dec 8: build Claude's changes as
they are; no diff audit, no edits to his code; the Azahar gate
runs alongside as additive reporting and does not hold
delivery). Source: PR #1 on Serious-Sam-New3ds, head
**73a7698a**, phase2/build46/ subtree — two commits: 32da0644
("B45 hardware verdict + Build 46: stick axes fixed and C-stick
x2, one direct cache flush") and 73a7698a ("Build 46: console
button layout applied in code on first boot").
**Shipped CIA: builds/sam3ds-BUILD46-178.cia (4,095,936 B,
SHA1 83c5ecd5f1fe58f0976ad9590dc284ab8500ccd8)**; TMD
parse-back verified (parser control-validated against B44's
CIA → raw 1728 = 1.44.0 and B45's → 1744 = 1.45.0): title
0x00040000053A1300, version raw 1760 = **1.46.0**. ELF banner
"Serious Sam 3DS Build 46". No SD changes — the layout applies
itself on first boot.

## 1. Fetch verification (the B45 lesson, applied in full)

All **9 files** in the PR's build46 subtree were fetched via
get_file_contents (text from resource.text) and verified
against head 73a7698a by **git blob SHA-1 + size + md5**:
**zero mismatches** (log: phase2/build46/fetch-verify.log).
The build tree is build45's full Sources tree with the 7 PR
Sources files overlaid; every overlaid file re-md5'd in place
after copying — all match the verified PR bytes.

## 2. What B46 is (Claude's deltas over B45, as committed)

1. **SDLInput.cpp (17 diff lines)** — the stick fixes from
   Nate's B45 hardware verdicts: axes un-inverted (circle pad
   up = forward, right = strafe right; C-stick up = look up)
   and C-stick sensitivity ×2.
2. **SeriousSam.cpp (136 diff lines)** — the **B46 LAYOUT**:
   the console button layout applied in code on first boot
   (R/ZR fire, A/L jump, B/ZL crouch, X use, Y or D-pad right
   next weapon, D-pad left previous, D-pad down reload, D-pad
   up flip weapon, SELECT NETRICSA, START menu), receipted as
   `SAM3DS B46 LAYOUT ... 9/9 actions matched`; plus the
   **B46 PERF** render-budget application and its receipt.
3. **Gfx_wrapper_CTR.cpp (37 diff lines)** — the FPS change:
   one direct cache flush per frame in place of the previous
   path (per his commit message), alongside the PERF budget
   (dynamic shadows off, specular/reflection/detail off,
   LOD multiplier 2.0).
4. **Sam3DSBuild.h** — SAM3DS_BUILD_NUMBER 46.
   Gfx_CTR.cpp, Witness_CTR.h, TouchKB3DS.cpp and the carried
   B45 draw validation are byte-identical to build45's copies.

**Not in this build** (Claude, explicit): level 2's 78% brush
load — his next item.

## 3. Build

Fresh engine-build configured exactly as B45's (devkitARM
toolchain file, Release, USE_SYSTEM_SDL2=OFF,
SAM3DS_SDL2_PREFIX=tools/SDL2-3ds-install, ECC=build34's native
ecc, TFE=ON — final cache diffed against B45's: identical).
`make -j2` exit 0, "[100%] Built target ssam" (+ the class-77
destructor check OK). Packaged with **his** script
(build-cia-build46.sh, unmodified): -ver 1760 derived from
Sam3DSBuild.h. Strings proof on the shipped .3dsx:
**B46 LAYOUT ×3, B46 PERF ×1, B45 BADIDX ×1** (carried).

## 4. Gate (CIA boot — summary; full report in
phase2/build46/gate-report.md)

Full visual path completed: selector PASS; load PASS (B46
bottom tag, crisp text, brushes → entities); intro cinematic
legible; in-game Hatshepsut approach rendered textured with
healed HUD and the location caption. Log: MEM receipt
linear=106,568 KB; **LAYOUT 9/9 fired; PERF fired**; VTXWIN ok;
FIRSTBEGIN 0 / HEAL 0 / MEMFAIL 0 / TexInit 0 / CENSUS 0;
BADIDX/BADPOS/HEAVY 0 in Azahar. The stick directions, the ×2
feel and the FPS comparison are the hardware run's questions —
Claude's card (PR builds/test-card-build46.md) names them and
the log lines to bring back (LAYOUT, PERF, PHASE meaneng vs
B45 hardware's 49 ms median).
