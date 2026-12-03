# Serious Sam 3DS — Phase 1 Work Log

Phase 1 opened Dec 3, 2026 on Nate's instruction: "keep pushing all 3 of
these hard." Build 0 verdict is IN: **178 MB memory mode works perfectly on
Nate's New 3DS** (both CIAs clean, EXIT clean — phase0/hardware-verdict-build0.md).
Decision D-C closed: the engine builds on the 178 MB profile.

Numbering note: the predecessor's "Build 0" was the memory probe (plan §2.1's
infrastructure gate, split in two). This phase's **Build 1** is the plan §2.1
content proper: the engine itself, cross-compiled, booting on the 178 MB
profile to the menu with the GAT_NONE null GFX backend, scaffolding data
mounted from `sdmc:/sam3ds/data/`.

Starting point (predecessor's engine ARM probe, phase0 work log):
- fgs psvita tree (vendored at repo/fgs-psvita, HEAD 9caba3c) configures for
  ARM11 with the hand-rolled toolchain (repo/platform3ds/) and compiles to 42%.
- Wall 1: no PLATFORM_3DS branch in fgs CMake → no PLATFORM_* define set is
  chosen → `__int64` (typedef'd only under PLATFORM_UNIX in
  Engine/Base/Types.h) never maps → error cascade (Timer.h, BaseEvents.h,
  AABBox/Vector operator() fallout, AllocMemory undeclared).
- Wall 2: no ARM SDL2 library. devkitPro portlibs ships SDL 1.2 only.
  Upstream SDL2 has an n3ds backend.

Environment facts established at Phase 1 start:
- SDL2 source cloned: tools/SDL2-src = libsdl-org/SDL release-2.32.10
  (has src/video/n3ds + src/audio/n3ds).
- /opt/devkitpro/cmake/3DS.cmake EXISTS on this VM (the official devkitPro
  toolchain file SDL's README-n3ds.md prescribes) — predecessor believed
  3ds-cmake uninstalled; it is present.
- portlibs/3ds has libz.a (zlib), libpng, libjpeg — engine deps covered.

---

## 2026-12-03 (Phase 1, session 1) — Wall 1: PLATFORM_3DS branch

Plan: mirror the VITA pattern in Sources/CMakeLists.txt —
- `option(N3DS ...)` + an `if(N3DS)` block next to `if(VITA)`: force
  STATIC_GAMELIBS, USE_ASM OFF (portable C only, plan §1.3).
- Platform define branch next to `elseif(VITA)`: PLATFORM_UNIX=1,
  PLATFORM_3DS=1, PRAGMA_ONCE=1, _FILE_OFFSET_BITS=64, _LARGEFILE_SOURCE=1.
- Guard the generic-ARM `-mfpu=neon` addition (ARM11 MPCore has VFPv2, no
  NEON; the toolchain file's -march=armv6k flags govern).
- Toolchain file gains `-DN3DS=ON` so a plain configure picks the branch.

DONE (coordinator, before fan-out):
- CMakeLists.txt: N3DS option + static/asm block added; NEON guard added;
  `elseif(N3DS)` define branch added (PLATFORM_UNIX is the load-bearing one —
  it is what makes Types.h typedef __int64 & friends); SYNCHRO_SRCS switched
  to Engine/Base/SDL/SDLSynchronization.cpp for N3DS (no pthread in the 3DS
  libc; SDL's n3ds backend supplies mutexes over libctru); N3DS link block
  added (our SDL2 .a + z + ctru + m, -specs=3dsx.specs, SDL2 install headers
  BEFORE the bundled ones). Toolchain file sets N3DS=TRUE.
- One configure iteration: SDLThreadLocalStorage.cpp does not exist in the
  fgs tree (TLS is header-only) — removed from SYNCHRO_SRCS.
- **Engine CONFIGURES CLEAN for ARM11** (phase1/runs/engine-configure.log):
  ZLIB found in portlibs, generate step OK.

## 2026-12-03 (Phase 1, session 1) — Wall 2: SDL2 for ARM11 — DONE

- Cloned libsdl-org/SDL release-2.32.10 → tools/SDL2-src (n3ds video+audio
  backends present in-tree).
- /opt/devkitpro/cmake/3DS.cmake exists after all; configured with it per
  SDL's README-n3ds.md, static-only, Release.
- **Built and installed clean**: tools/SDL2-3ds-install/{lib/libSDL2.a,
  libSDL2main.a, include/SDL2/} (runs/sdl2-{configure,build,install}.log).
  Wall 2 is down; only the engine link remains to prove it end-to-end.

## 2026-12-03 (Phase 1, session 1) — FAN-OUT (Nate's speed authorization)

Nate authorized subagents freely. Three lanes under coordinator:
- **Lane 1 — engine compile**: drive `ssam` build from configure-clean to
  linked ELF, fixing the 2001-C++ tail; journal in lane1-compile-journal.md.
- **Lane 2 — startup glue analysis** (read-only): main() flow, GAT_NONE
  display-mode path (incl. the IsCurrentModeAccelerated rejection and the
  SDL_WINDOW_OPENGL window problem), menu behaviour under stubbed GFX,
  game-root/.gro mounting vs sdmc:/sam3ds/data/, CPrintF → build1.log
  routing; deliverable startup-glue.md + phase1/patches/.
- **Lane 3 — packaging**: Build 1 CIA script (178 MB RSF, new title ID),
  SD layout, test card; deliverables in phase1/build1/packaging/.
Coordinator merges lane results into this log, applies Lane 2 patches,
packages, and pushes to GitHub.

### Lane 3 (packaging) — COMPLETE (Dec 3, 2026)
Deliverables in phase1/build1/packaging/:
- build-cia-build1.sh — takes the ssam ELF (or auto-finds ssam-tfe under
  engine-build/), mirrors Build 0's makerom flow, emits
  builds/sam3ds-BUILD1-178.cia + a .3dsx variant for crashy iterations.
  Validates inputs and fails cleanly without an ELF (tested).
- sam3ds-build1-178.rsf — Build 0's proven 178 MB RSF, three lines changed
  (diff-verified): Title "Serious Sam 3DS Build 1", ProductCode CTR-P-SAM2,
  UniqueId 0x53A02 → **title ID 0x00040000053A0200** (next sequential slot
  after Build 0's pair; installs alongside the probe).
- sd-layout-build1.md — same sdmc:/sam3ds/ folder as Build 0 (data already
  in place for Nate), build1.log at sdmc:/sam3ds/build1.log.
- test-card-build1.md — house style; includes the crash branch (send
  whatever log exists) and notes a dark screen is not automatically a
  failure under the null GFX backend.
- PACKAGING-STATUS.md — dry-run record: full mirror run against Build 0's
  ELF as stand-in succeeded end-to-end (smdhtool/3dsxtool/makerom all OK,
  CIA byte-inspected: correct title ID + product code); bannertool still
  absent → bannerless CIA, same as Build 0. SE1_10b.gro confirmed in
  builds/ for loose re-supply, never packaged.
- Only waiting on Lane 1's ELF now. One cross-lane note: the test card's
  "menu reached" log-marker wording follows Lane 2's expected build1.log
  conventions — reconcile when Lane 2 lands.

### Lane 2 (startup glue analysis) — COMPLETE (Dec 3, 2026)
Deliverables: phase1/startup-glue.md (file:line-cited throughout) +
phase1/patches/ — 6 patches + 1 data file, all verified to apply cleanly
(`patch -p1` and `git apply`) against the pristine tree. Headlines:
- **GAT_NONE is rejected by design in four places** (patches 02/03/04):
  TryToSetDisplayMode's IsCurrentModeAccelerated() is always false for
  GAT_NONE; the SDL window is never opened for GAT_NONE (canvas gets a NULL
  window); both window openers hard-code SDL_WINDOW_OPENGL, which SDL's
  n3ds driver cannot honour (no GL_CreateContext → NULL window → fatal);
  the recovery-mode list is OGL-only. Patch set fixes all four.
- **Two gl_gaAPI[-1] landmines** (patch 04): SetDisplayMode writes
  gl_gaAPI[GAT_NONE] out-of-bounds on the default fullscreen path;
  ApplyGLSettings reads the same index at every mode change. SwapBuffers
  also never activates under NONE — patched via SetCurrentViewport.
- **Game root solved without a wrapper**: engine derives root from
  SDL_GetBasePath() = "romfs:/" on n3ds. Patch 01 mirrors the Vita
  precedent — fake exePath sdmc:/sam3ds/data/Bin/ssam strips to exactly
  sdmc:/sam3ds/data/; .gro mounting scans the app path itself. userDir =
  sdmc:/sam3ds/ (where build1.log and saves live).
- **Logging already crash-safe** (CConsole flushes per call); patches land
  it at sdmc:/sam3ds/build1.log with the build number as line 1 —
  reconciles with Lane 3's layout/test card as-is.
- **⚠ DATA-SUPPLY BLOCKER**: SE1_10b.gro alone (114 entries) has only
  textures — no Fonts/Classes/Sounds; boot dies at the Classes\Player.ecl
  FatalError in SE_InitEngine. The full TSE set in user-data/sam-tse was
  listing-verified to contain every hard menu requirement. Coordinator to
  settle the supplied data set at packaging (Nate's TFE retail set is the
  other candidate — it ran full levels on desktop in Phase 0).
- **Autoplay trap**: stock boot auto-plays Intro.wld demos instead of
  sitting in the menu. patches/PersistentSymbols.build1.ini (ship as
  data/Scripts/PersistentSymbols.ini — our own config file, not game data)
  disables autoplay and pins GAT_NONE/400×240 data-side.
- **Menu under GAT_NONE**: logic runs fully, draws nothing — dark screen
  IS success; judge by the log. Loop spins at the 500 fps cap, no vsync
  blocking.
- **Input**: 3DS buttons arrive only as SDL joystick events; the engine's
  joystick→menu path is Vita-only in 3 places with sceCtrl numbering.
  Patches 02+06 widen the guards and add the HID table (A=confirm,
  B/START=Escape, D-pad=arrows; HOME → SDL_QUIT works stock as clean exit).
- **Sound**: no startup blocker; SDL audio failure degrades to SF_NONE by
  design. DSP-firmware absence would mean a silent but successful boot.

### Lane 1 (engine compile) — COMPLETE (Dec 3, 2026) ✅ ssam LINKED
- 14 numbered build iterations (runs/engine-build1..14.log), progression
  38% → 100%. Final: `ssam-tfe`, ARM EABI5 ELF, image 4,834,008 bytes
  (text 4,368,596 / data 142,312 / bss 323,100) — deep inside the 178 MB
  profile. Journal: lane1-compile-journal.md.
- Dominant root cause of the tail: newlib spells int32_t as `long`,
  glibc/MSVC as `int`, and a decade of engine code assumes they're the
  same type — 6 of 13 walls trace to that one fact.
- 11 patch groups, all SAM3DS-marked (+161/−27 at journal time): Clamp/Min/
  Max template generalisation; libctru include path (netdb.h); ParsingSymbols
  extern type fix; a wrong (BOOL*) cast; ESOCKTNOSUPPORT ifdef;
  FixInt int constructors (PLATFORM_3DS); CTStream int operators
  (PLATFORM_3DS, format unchanged); BSP NEON asm guards corrected to
  __ARM_NEON__ (VFPv2-only ARM11 takes the portable C paths); the vestigial
  mntent.h include excluded on PLATFORM_3DS (SeriousSam.cpp, compile-level
  only, flagged by the lane itself); link fixes (Tremor forced for N3DS —
  portlibs has no float vorbis; libSDL2main added; link dirs added).
- Flagged compromise: no GNU TLS runtime on 3DS/newlib → the 4 THREADLOCAL
  variables are plain globals on PLATFORM_3DS (without SINGLE_THREADED).
  Proper SDL-TLS fix noted for when engine worker threads matter.
- Environment note: flex/bison were missing on the VM; installed
  (host prerequisite for reproduction).

### Coordinator — patches applied, Build 1 PACKAGED (Dec 3, 2026) ✅
- Lane 2's 6 patches applied cleanly on top of Lane 1's tree (zero
  conflicts — the lane separation held). Rebuild: incremental, rc=0,
  ssam-tfe relinked with the full startup-glue patch set.
- Packaged via Lane 3's script (runs/package-build1.log):
  **builds/sam3ds-BUILD1-178.cia (2,752,448 B)** + builds/sam3ds-BUILD1-178.3dsx.
  CIA byte-verified: CTR-P-SAM2 present, title ID 0x00040000053A0200
  embedded, no Build 0 identity.
- Lane 3's sd-layout/test-card corrected to the settled data supply (TFE
  set, game root = data/, PersistentSymbols.ini, engine-log markers
  instead of the Build 0 probe's APPMEMALLOC lines).
- SD supply staged at builds/build1-sd/sam3ds/ (Nate's TFE .gro set +
  data/Scripts/PersistentSymbols.ini) — ready to hand over as one folder.
- **Build 1 is in Nate's hands next: install CIA, copy the sam3ds folder,
  launch, send back sdmc:/sam3ds/build1.log.** Dark screen = expected if
  the menu is up (null renderer); the log is the verdict.

### Coordinator — data-supply blocker SETTLED (Dec 3, 2026)
Verified by listing Nate's own TFE retail set (user-data/sam-tfe/):
1_00c.gro contains classes/Player.ecl, Fonts/*.fnt + .tex — the hard menu
requirements Lane 2 named. **Build 1's supplied data = Nate's TFE .gro set
(1_00c, 1_00_music, 1_04_patch, 1_00c_scripts, 1_00c_Logo) copied loose
into sdmc:/sam3ds/data/** (his files, supplied alongside the CIA, never
packaged — same pattern as Build 0), plus our own
PersistentSymbols.ini → data/Scripts/. SE1_10b.gro alone is NOT sufficient
and is not the Build 1 data set. The TSE set stays the fallback.
