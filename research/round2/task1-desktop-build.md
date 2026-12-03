# Task 1 — Desktop Build, For Real (Round 2, hands-on)

**Result in one line: the tx00100xt OpenGL line builds 100% clean on this VM's modern toolchain with ZERO source modifications, and the resulting client — given the full free scaffolding — boots to a live menu state at ~132 MB RSS. Round 1's proposed "desktop pre-check" is no longer a proposal; it is done, and its answer is more favourable than anyone predicted.**

Environment: Linux VM, GCC 13.3.0, CMake 3.28.3, 4 vCPU (throttled to ~1.5 cores shared), ~8 GB RAM. Fresh clones in `round2/tx` (tx00100xt/SeriousSamClassic @ main, HEAD commit dated 2026-01-14) and `round2/fgs`. All logs in `round2/logs/`.

---

## 1. Dependencies — every failure and fix, in order

| # | Failure | Fix |
|---|---|---|
| 1 | VM lacks `libsdl2-dev`, `bison`, `flex`, `libgl1-mesa-dev`, `libogg/vorbis-dev` (only runtime libs + `zlib1g-dev` present). | apt install — see #2. |
| 2 | `apt-get` blocked ~25 min: the dpkg frontend lock was held by *another research crew's* apt process (installing qemu-user + ARM cross-gcc). Not a project problem; a shared-VM contention fact worth recording for any future multi-crew night shift. | Waited; meanwhile built SDL 2.30.9 from source into `round2/build/prefix` (configure+build+install all clean — log `sdl-*.log`) as a fallback. Once the lock freed, apt installed everything in ~77 s (`logs/apt2.log`). The source-built SDL/bison were *not* needed in the end. |
| 3 | Bison 3.8.2 from source: first `./configure` failed in `config.status` ("Something went wrong bootstrapping makefile fragments for automatic dependency tracking"), leaving a half-generated tree whose `make` then failed in `po/` ("No rule to make target 'all'"). | Configure's own error text prescribes the fix: re-run with `--disable-dependency-tracking` → configure exit 0. Moot once apt bison (3.8.2, Ubuntu package) landed, but documented because the same failure will bite anyone bootstrapping GNU tools on this VM image. |
| 4 | `/usr/bin/time` not installed (no GNU time on the image). | RSS measured by sampling `/proc/<pid>/status` (VmRSS/VmHWM) instead — arguably better data. |

## 2. The build itself — no failures

Following upstream's own flow (`SamTFE/Sources/build-linux64.sh`: cmake Release → `make ecc` → `make` → `make install`):

- **CMake configure: clean, 8 s.** Notable line: `-- Not using i386 nasm ASM` — the build auto-detects non-i386 and disables the NASM path itself (relevant to Task 7's asm census: on any non-x86 target this is the expected behaviour; `USE_I386_NASM_ASM` defaults FALSE, `USE_ASM` defaults TRUE but gates only the i386 paths).
- **Ecc host tool: built clean in ~16 s** with distro bison/flex against the 2001 grammar (`Parser.y`/`Scanner.l`). **118,904-byte executable, zero patches.** Round 1's "Ecc reproducibility" exit item can be marked *demonstrated on this toolchain*: the grammar compiles unmodified under bison 3.8.2. CMake's `-DECC=` prebuilt path also verified present in tx (`SamTFE/Sources/CMakeLists.txt:654-660`: ecc is built from source only `if(NOT ECC)`).
- **Full build: exit 0 in ~15.5 min at `-j3`** (throttled VM; wall time is a VM artefact, not a project property). **Zero errors, 18 warnings total** across ~663k LOC of 2001-era C++. Ecc generated all 122 TFE `Entities/*.cpp` from `.es` in-tree and they compiled unmodified. No 2001-C++ breakage was encountered *at all* — tx's maintenance has already absorbed every modern-compiler fix. This kills the plan's "toolchain grind" framing for the desktop line: the grind, if any, will be devkitARM-specific (GCC 15/newlib), not generic-modernisation.
- **Install layout** (`SamTFE/Bin/`): `SeriousSam` (440 KB) + `libEngine.so` (3.0 MB) + `libEntities.so` (3.3 MB) + `libGame.so` (332 KB) + `libShaders.so` (52 KB) + `libamp11lib.so` (132 KB) + `DedicatedServer`, `MakeFONT`, `TEXConv`. **Total native code ≈ 7.3 MB** — the measured replacement for the plan §6.2's guessed "12 MB code" line (x86-64 figures; ARM11 code will differ but the order is set).

## 3. Startup without retail data — the wall sequence, measured run by run

Method: Xvfb display, Mesa llvmpipe GL, SDL dummy audio. Client log read from its real location (`~/.local/share/Serious-Engine/serioussam/SeriousSam.log` — the client writes almost nothing to stdout beyond two `STUBBED:` window lines; the dedicated server prints the same log to stdout). Full transcripts: `logs/tx-run*.log`, `logs/tx-dedi2.log`, `logs/client-menu-run.log`.

**Run A — tx free scaffolding only (`SE1_10b.gro` + `Scripts/` + `Data/`):**
Engine banner (Build 10000.10, 64-bit) → data dir auto-detected from `Bin/` → `SE1_10b.gro: 105 files` loaded → GfxLibrary OpenGL InitAPI **succeeds** → sound init succeeds (vorbisfile + amp11lib loaded, device detected) → **FATAL: `Cannot initialize classes: Cannot open file 'Classes/Player.ecl'`**. Exit 1 in ~2 s. The dedicated server (config `DefaultCoop`) hits the identical wall after identical init (`logs/tx-dedi2.log`). **Answer to Round 1's open question: no, the engine does NOT degrade to a menu over tx's free scaffolding alone — it dies at class initialisation, because `SE1_10b.gro` contains no `Classes/*.ecl` at all** (verified by listing: 114 entries, 0 `.ecl`, 0 `.wld`).

**Run B — + fgs's in-repo `SE1_10.gro`** (86,568,558 bytes; 2,151 entries; contains **153 `.ecl` files**, 0 `.wld`): class init **passes**. Next wall: **`Textures/Interface/ArStrong.tex` missing**. Root cause found in code: the SP entity tree requests the non-MP path (`Entities/Common/HUD.cpp:1210`: `Textures\Interface\ArStrong.tex`) while every free gro carries only `TexturesMP/Interface/ArStrong.tex` (the MP tree's path, `EntitiesMP/Common/HUD.cpp:1488`).

**Runs C–E — loose-file bridging** (using the VFS loose-override Round 1 confirmed in `Stream.cpp`): bridging all 42 `TexturesMP/Interface/*` files to loose `Textures/Interface/` advanced the wall one icon at a time (`Oxygen-2.tex`, then `AmCannon.tex`). A census then replaced iteration: the SP HUD requests exactly **30** interface textures (`logs/hud-requested.txt`); **28 of 30 are satisfiable from free content** (in-gro SP paths, MP bridges, and one rename — code at `HUD.cpp:1225` wants `AmCannon.tex`, free data carries `AmCannonBall.tex`: a 1.00-data vs 1.10-code version skew, the class of gap retail patch `.gro`s exist to close). **Exactly 2 files exist nowhere in any free gro: `WGhostBuster.tex` and `WPipeBomb.tex`** — both TSE weapon icons referenced by the shared HUD table. For the probe only, both were placeholder-copied from `WCannon.tex` (logged as placeholders; they are 4 KB icons, and no claim about the port depends on their pixels).

**Run F — full free scaffolding + shim: THE MENU.** Client stayed **alive ≥40 s** until killed. Peak RSS **132,364 kB** (VmHWM = VmRSS = ~132 MB, stable across samples — desktop x86-64, llvmpipe, 1024×768 window; a *desktop* figure, cited as the pre-check's calibration point, not a 3DS prediction). Startup transcript (`logs/client-menu-run.log`, 111 lines) shows textbook graceful degradation over every *optional* missing file — `SeriousSam.gms` ("Cannot load game settings… Using defaults"), `PersistentSymbols.ini`, `SFX-AutoAdjust.ini`, `DefaultMod.txt`, `ModName.var` — each a warning, none fatal. SDL audio opened for real: **44100 Hz, 16-bit stereo, mix-ahead 0.2 s, 2 × 8192-byte output buffers** (feeds Task 5). GL context created (Mesa llvmpipe 4.5), mod identified ("Serious Sam version: v1.10 — THE FIRST ENCOUNTER"), demos enumerated (the 4 shipped `auto-demo*.dem`), then: session start attempts **`Levels/Intro.wld`** → "Cannot start game: Cannot open file" → **engine remains in the menu**. That is the graceful-to-menu behaviour Round 1 said was "documented nowhere" — it is now documented, here, empirically: the fatal class is *engine-init files* (`.ecl`), everything after class init degrades.

## 4. What this changes for the plan (feeds the synthesis)

1. **Build 0's desktop pre-check is DONE and passed beyond its brief**: not just "does it boot" but a full wall map — one fatal wall (`.ecl`, closed by the *other* free gro), one systematic path skew (SP vs MP texture paths, 28/30 bridgeable), two genuinely retail-only 4 KB files.
2. **The free scaffolding for any future pre-check is fgs's `SE1_10.gro` + tx's `SE1_10b.gro` together**, not either alone — a fact neither repo's docs state.
3. **Menu RSS ≈132 MB on desktop** gives Phase 0 its first real memory calibration: the engine + menu + free data sit comfortably inside even the 124 MB *default* 3DS profile's neighbourhood on a *fatter* platform (desktop build, unoptimised data paths, llvmpipe) — it does not prove the 3DS fits, but it retires any fear that the menu state alone is a memory emergency. (In-level RSS remains unmeasurable without a `.wld`; see Task 7.)
4. **Toolchain risk re-scoped**: modern-GCC breakage = zero on the maintained line. Remaining toolchain unknowns are exclusively devkitARM/newlib/3DS-specific.

*Logs: `logs/apt*.log`, `logs/sdl-*.log`, `logs/bison-*.log`, `logs/tx-cmake.log`, `logs/tx-ecc.log`, `logs/tx-build.log`, `logs/tx-install.log`, `logs/tx-run1..9.log`, `logs/tx-dedi1/2.log`, `logs/client-menu-run.log`, `logs/hud-*.txt`, `logs/shim1.log`.*
