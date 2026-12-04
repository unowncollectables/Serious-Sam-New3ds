# Patch 27 — Build 20: the combined title (TFE + TSE, one install)

Status: SHIPPED Dec 4, 2026 (CIA + test card in builds/). Base: the
Build 19 tree; every B19 fix carries (mip clamp, bounded ring sync,
class-44 exit, bottom loading bar, LOADTIMER). Design:
phase2/advance/combined/combined-design.md (§1–§8) + the spike proof
(phase2/advance/combined/spike/combined-boot-proof.md). Production
tree: phase2/build20/Sources; build dir phase2/build20/engine-build.

## 1. The combined layer

- **CMake flag-day.** Both library sets build in one tree:
  `Entities`/`Game` (TFE flavour, per-target `FIRST_ENCOUNTER=1`)
  and `EntitiesMP`/`GameMP` (no define). The executable becomes an
  OBJECT library (`ssamobj`, also TFE-flavoured) + `ssam`; the TSE
  probe's alias registrations do NOT exist here — registrations stay
  distinct (`Entities`/`Game` vs `EntitiesMP`/`GameMP`).
- **Prefix step as a build rule** (`cmake/sam3ds-prefix-combined.sh`):
  harvests E from the executable objects + Shaders + safemath,
  M from the MP archives, renames P = M − E (8,758 symbols) with the
  `SAMMP_` prefix via ar-extract + `ld -r` + `objcopy
  --redefine-syms`, and sanity-checks itself (SAMMP_GAME_Create
  present, no unprefixed GAME_Create, every leftover shared symbol
  weak — 17, by design). Numbers match the spike exactly:
  E=6,916 M=8,775 renamed=8,758 leftover=17. (Two production
  lessons vs the spike script: `ld -r` must be fed extracted
  members, not archives; and `grep -q` in a pipe under `pipefail`
  dies of SIGPIPE on an 8,775-line symbol table.)
- **Selection.** `CFakeDynamicLoader::DoOpen` retries a failed
  library lookup with "MP" appended when `_sam3ds_iSecondEncounter`
  is set — the single choke point. The flag + the game-name/level
  globals are set by `Init()` from the selector's choice, before
  `SE_InitEngine`. The data root follows the flavour at runtime in
  `UnixFileSystem.cpp` (sdmc:/sam3ds/ vs sdmc:/sam3ds-tse/).
- **The TSE probe's one compile fix** (Debris.es `int`→`INDEX`)
  is in.
- **Selector** (`SeriousSam/GameSelect3DS.{h,cpp}` +
  generated `GameSelectArt.h`): its own citro3d cycle before SDL.
  Detection = main-archive presence only (1_00c.gro / SE1_00.gro;
  R-SCAN-3 — it never parses game data). Both present → the
  compilation-disc UI (top: highlighted game's lockup; bottom: the
  two entries, D-pad/touch, A boots; highlight defaults to
  last-played from `sdmc:/sam3ds/lastgame.ini`). One present →
  straight boot. Neither → an error state naming both folders.
  Unified boot log at `sdmc:/sam3ds/boot.log`; the death log is
  flavour-aware (`build20.log` in the chosen game's root).
- **Logo-art deviation (documented):** the design's primary art
  was runtime extraction from the user's logo archives. Measured
  Dec 4, 2026: both games' `godgameslogo.tex` and both
  `sam_menulogo256{a,b}.tex` are **byte-identical across games**
  (md5-verified) — retail distinguishes the encounters with
  menu-rendered text, not logo art — and the .tex frames use a
  proprietary packing whose decode means reimplementing
  `CTextureData::Read_t`. Runtime extraction therefore cannot
  present each game as itself. The icon crew's per-game wordmark
  lockups/entries (sanctioned in icon-selector-note.md as the
  entry treatment + fallback) are the selector's primary art. The
  selector ships zero game art.

## 2. Scan fix (R-SCAN-1/2)

- `GetLevelInfo` on 3DS is bounded (`GetLevelInfoBounded`): a
  ≤64 KB header-prefix read per file (zip entries inflate only the
  requested block; loose files read once, capped), the level name's
  length is range-checked (0..1024) BEFORE the allocating read —
  stock `CTString::operator>>` trusted it unbounded.
- The scan is **lazy**: `LoadLevelsList` no longer runs at Init;
  `EnsureLevelsList()` runs at the first reader (level-select
  filter/validate/find). Per-file flushed brackets + timing; a file
  over 250 ms is logged (`SAM3DS B20 SCAN: slow file …`) and
  excluded; per-file progress rides the bottom bar. Boot can no
  longer die in the scan (the TSE Build 1 hang class).

## 3. Patch 26 applied (class-10 netcode alignment)

memcpy staging at all five sites (CPacket + Packet header
write/read pairs, both ClientInterface ack loops, Diff's
MakeInfos/FindFirstEntity with a memcmp magic probe). No
wire-format change. **Codegen rider:** at -O2 GCC inlines the
fixed-size memcpys back into unaligned word loads (proven in the
first B20 ELF's WriteToPacketRaw: `ldr [r1,#1]`, `ldrh [r1,#5]`,
`ldr [r1,#7]`), so the four TUs also compile with
`-mno-unaligned-access` (CMake source-file property, N3DS block).
Final codegen evidence: §7 below.

## 4. Fold-in 1 — bottom-screen orientation (B19 verdict)

The B19 bar rendered rotated 90° + glyph-mirrored on hardware: its
clip conversion never applied the framebuffer tilt fold the wrapper
proves (`x'=y, y'=−x` on the composed MVP). `CTR_BUI_EmitQuad` now
maps pixel (px,py) → clip (1 − py/120, 1 − px/160) with the corner
remap; the selector pre-tilts its vertices with the same fold. All
bar layout constants unchanged.

## 5. Fold-in 2 — controls (verdict-build19 fix list 1, 3–7)

Full audit: phase2/build20/controls-audit.md. In brief: input +
frontend-state logging (fix 1); camera-watch skip in both
Player.es files — any action button/jump ends a watch, mirroring
ReceiveDamage's OnBreak handling (fix 3); NETRICSA pad exit — B/
START deliver Escape directly to ComputerKeyDown from JoyMenuEvent
(fix 4); `_bMouseUsedLast` cleared on pad translation (fix 5);
.ctl audited and kept knowingly, except "Use" (which had NO
button) now on SELECT (fix 6); dead-state sweep verified state by
state (fix 7). Plus the earlier D-1: GM_INTRO/GM_DEMO pad
translation.

## 6. Fold-in 3 — top-screen loading presentation (B19 verdict)

B19's LoadingHook 3DS branch bypassed the game's own top-screen
loading presentation (black top screen). The hook now only
publishes progress counts and falls through to the stock branch;
the bottom bar is drawn into the same presented frame. The bar is
an addition again, not a replacement.

## 7. Rules-compliance fold-ins (Nate, Dec 4, 2026)

- **MODELLOCK** (utilization audit + session audit §5.4):
  `StartNewMode` on 3DS coerces any non-CTR API to GAT_CTR, pins
  the size to 400×240 and fullscreen, each with a log line — the
  display mode is now locked to the native target, and the Video
  Options APPLY landmine is defused at the root. The menu side
  tells the truth too: `APIToSwitch`/`SwitchToAPI` map index 0 to
  GAT_CTR and the radio reads "3DS (citro3d)".
- **Telemetry** (utilization audit): heap high-water (mallinfo
  uordblks, sampled at every load mark) printed at load end
  (`heap tag=load-end`, at the state-done mark) and game-on
  (`tag=game-on`, at the S5 first-tick stage); per-stage IO
  throughput (`SAM3DS B20 IOTIMER stage=… bytes=… dt=… mbps=…`)
  fed by the two payload read funnels (zip inflate freads +
  loose-file Read_t). Core-parallel load work (the audit's #1 gap)
  is NOT in this build, by instruction; nothing here blocks it.
- Full checklist: phase2/build20/rules-compliance.md (804 MHz /
  L2 / Core2 / 178 MB in the RSF; native 400×240 render —
  hardware-log-proven in B19; mono presentation flagged there as
  the one named deviation).

## 8. Identity / packaging

Frozen title 0x00040000053A1300 / CTR-P-SAM19; version 1.20.0
(macro-renamed makerom, −ver 1344). Icon: the Sam collection SMDH
(programme-support/icons/smdh/sam.icn) passed directly to makerom.
Outputs: builds/sam3ds-BUILD20-COMBINED-178.cia (+ .3dsx) and
builds/sam3ds-BUILD20-sdcard.zip (CIA + the corrected Controls0.ctl
for both roots). Branding: the ELF carries 98 "SAM3DS B20" strings
and zero "SAM3DS B19".

## 9. Verification

- ELF symbol checks: GAME_Create + SAMMP_GAME_Create both linked;
  8,580 SAMMP_ symbols in the final ELF; prefix sanity in-build
  (above).
- Patch-26 codegen check: PASS at all five sites (final ELF
  disassembly): WriteToPacketRaw + WriteToPacket call the real
  memcpy for every header field (no `ldr [r,#1]`, `ldrh [r,#5]`,
  `ldr [r,#7]` patterns remain); both ack loops stage through
  memcpy (`memcpy(sp+60, pubAck, 4)` → staged local → RemovePacket,
  pubAck += 4); FindFirstEntity probes bytes only; MakeInfos shows
  only aligned/pc-relative loads. Note: Packet.cpp carries the
  identical patched source but is not in ENGINE_SRCS — CPacket.cpp
  is the compiled TU.
- Selector gate fixes (found by the Azahar gate, all fixed and
  re-gated): (a) `gfxInitDefault()` inits the GSP framebuffers
  BGR8 — the selector now inits `gfxInit(GSP_RGBA8_OES,
  GSP_RGBA8_OES, false)`, matching SDL exactly (before: sheared
  stripes on both screens); (b) art textures upload with the
  wrapper's proven A,B,G,R texel swizzle (before: G/B swapped,
  orange rendered magenta); (c) both screens' vertices are emitted
  before any draw, in one buffer pass (before: the bottom screen's
  emission overwrote the top screen's range and the lockup never
  appeared); (d) the solid range draws from its recorded first
  vertex (before: it redrew the lockup quad as a white solid on
  the bottom screen).
- Azahar gate ×3 (final binary): pick TFE → selector (TFE
  highlighted, lockup on top) → TFE menu, heartbeats healthy;
  pick TSE (D-pad + A) → selector highlight follows to TSE →
  TSE menu via the DoOpen remap, LOADTIMER menu mark reached;
  TSE-only auto-detect → straight to the TSE menu, no UI
  (SELECT line ui=0). Selector screenshots verify the
  compilation-disc presentation, orientation and colours on both
  screens; the B19 loading bar presents landscape-correct in the
  same runs (fold-in 1's Azahar half; hardware photo is Nate's).
- Telemetry observed in the gate logs: IOTIMER lines print per
  stage with real payload byte counts (gfx-init stage: 5.5 MB);
  heap lines print at state-done / S5 by design (a menu-only gate
  run doesn't reach them).
- The Sand Canyon staging from the advance lane's test card was
  consciously NOT folded into the B20 card (the card already
  carries the selector, TSE's first hardware boot, the scan
  verdict and the controls checks); it rides a later build.
