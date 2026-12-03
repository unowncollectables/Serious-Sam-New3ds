# Lane 1 (engine compile) — Error / Fix Journal

Phase 1, Build 1. Target: `ssam` (TFE) cross-compiled for New 3DS
(devkitARM, PLATFORM_3DS CMake branch, SDL2 2.32.10 at tools/SDL2-3ds-install).
Logs: `phase1/runs/engine-build<N>.log` (numbered per iteration).

Baseline (coordinator): engine CONFIGURES CLEAN. Phase 0 probe died at 42%
in the `__int64` cascade (no PLATFORM_UNIX); that root cause is fixed by the
CMake branch, so this lane starts from a fresh error tail.

---

## Iteration 1 — engine-build1.log — reached 38%, 16 errors, all one class

### Wall 1: `ClampUp/ClampDn/Clamp(long|SLONG|INDEX, int)` — no matching function
- Files: `Engine/Terrain/TerrainMisc.cpp` (9), `GameMP/Computer.cpp` (4),
  `GameMP/Console.cpp` (2), `Entities/Common/Common.cpp` (1).
- Root cause: `Engine/Math/Functions.h` defines ClampUp/ClampDn/Clamp as
  single-type templates `template<class Type> Type ClampUp(Type, Type)`, so
  both arguments must deduce to the SAME type. Engine code passes e.g.
  `ClampUp(slar, 127)` where `slar` is SLONG and `127` is `int`. That only
  compiles where `int32_t` is spelled `int` (glibc/MSVC). devkitARM/newlib
  spells `int32_t` as `long int`, and `SLONG`/`INDEX`/`PIX` are all
  `int32_t` typedefs — so the value is `long` and the literal is `int`,
  template deduction conflicts, no candidate. (Same reason `Base.h` prints
  "UNKNOWN PLATFORM IDENTIFIED": `__3DS__` is not in its platform chain;
  harmless here because CMake defines PLATFORM_UNIX=1/PLATFORM_3DS=1 and
  `__arm__` still selects the 16-bit INDEX_T path.)
- Fix: generalised the three templates in `Engine/Math/Functions.h` to take
  independent limit type(s) and cast the limit to the value type:
  `template<class Type, class LimitType> Type ClampUp(Type, LimitType)`, etc.
  Identical behaviour for all existing same-type calls; correct on every
  platform, so no `#ifdef` needed.
- Files touched: `repo/fgs-psvita/Sources/Engine/Math/Functions.h` (SAM3DS comment).
- Note: build stopped at 38% only because make abandons after these targets
  failed; many files were never attempted, so more walls of other classes
  are expected in iteration 2.

## Iteration 2 — engine-build2.log — Clamp wall FIXED; reached 69%

Built targets: ParseEntities, Game (libGame.a), engine_safemath, Shaders
(libShaders.a), Entities (libEntities.a, 4.2 MB) — i.e. the entire
Entities/Game/Shaders compile passed, well past the Phase 0 42% wall and
past iteration 1's 38%.

### Wall 2: code-generation step — `flex: not found` / `bison: not found` (Error 127)
- The ssam (Engine+SeriousSam) target generates `Engine/Base/Scanner.cpp`
  (flex, from Scanner.l), `Engine/Base/Parser.cpp/.hpp` (bison, from
  Parser.y) and `Engine/Ska/smcScan.cpp` (flex) into the SOURCE tree.
  Neither flex nor bison was installed on this VM — an environment gap,
  not a source problem (the coordinator's ECC/desktop builds had them).
- Fix: `apt-get install -y flex bison` on the VM (flex 2.6.4, bison 3.8.2).
  No repo files touched. NOTE for the coordinator: flex/bison are host
  build prerequisites for anyone reproducing this build.

## Iteration 3 — engine-build3.log — flex/bison FIXED; reached 73%, 1 error

Generated Scanner.cpp/Parser.cpp/smcScan.cpp fine; Engine/Base compilation
began. (Also verified in flags.make: the coordinator's late
`include_directories(BEFORE .../SDL2-3ds-install/include/SDL2)` DOES take
effect for all targets — it is first on every target's include line, ahead
of bundled External/SDL2. The feared old-SDL-headers class did not occur.)

### Wall 3: `Engine/Network/CommunicationInterface.h:24: fatal error: netdb.h: No such file or directory`
- Hit from `Engine/Base/ProgressHook.cpp` (first TU to pull the network
  header in). Root cause: libctru DOES ship the BSD socket headers
  (`/opt/devkitpro/libctru/include/netdb.h`, `sys/socket.h`, `netinet/in.h`,
  `arpa/inet.h`), but no include path pointed at libctru — the hand-rolled
  toolchain adds none and `-specs=3dsx.specs` is link-only.
- Fix: in the `if(N3DS)` block of `Sources/CMakeLists.txt`, added
  `include_directories("${DEVKITPRO}/libctru/include")` (DEVKITPRO is set
  by the toolchain file). SAM3DS comment in place.
- Files touched: `repo/fgs-psvita/Sources/CMakeLists.txt`.

## Iteration 4 — engine-build4.log — netdb wall FIXED; reached 74%, 1 error

(The CMakeLists change forced a full rebuild of all targets.)

### Wall 4: `Shell.cpp:56: error: conflicting declaration 'BOOL _bExecNextBlock'`
- `Engine/Base/ParsingSymbols.h:38` declares `extern int _bExecNextBlock;`
  but `Engine/Base/Shell.cpp:56` defines it as `BOOL`. BOOL is
  `typedef int32_t BOOL` — identical to `int` on glibc/MSVC, a distinct
  type (`long int`) under newlib. Same int32_t-spelling root class as
  Wall 1, different manifestation.
- Fix: declaration changed to `extern BOOL _bExecNextBlock;` in
  ParsingSymbols.h (matches the definition on every platform).
- Files touched: `repo/fgs-psvita/Sources/Engine/Base/ParsingSymbols.h`.

## Iteration 5 — engine-build5.log — _bExecNextBlock FIXED; reached 73–74%, 4 errors

### Wall 5: `BrushShadows.cpp:536-539: no matching function for call to 'Max(PIX&, int)'`
- Same single-type-template deduction class as Wall 1, now in the `Max`
  template (PIX = int32_t = long vs int literal). Anticipated when Wall 1
  was fixed; Clamp was patched first only because it was the one on fire.
- Fix: generalised `Max`/`Min` in `Engine/Math/Functions.h` exactly like
  Clamp: independent second-argument type, cast to the value type.
- Files touched: `repo/fgs-psvita/Sources/Engine/Math/Functions.h`.
- Side effect: Functions.h is included everywhere, so iteration 6 is
  another full rebuild.

## Iteration 6 — engine-build6.log — Max/Min FIXED; reached 83%, 1 error

### Wall 6: `Gfx_wrapper.cpp:429: invalid conversion from 'BOOL*' to 'GLint*'`
- `pglGetTexLevelParameteriv(..., (BOOL*)&bCompressed)` — an upstream
  wrong cast: the parameter type is `GLint*`. It compiled only where
  BOOL (int32_t) and GLint are both spelled `int`. The neighbouring calls
  in the same function cast SLONG*/PIX* variables to `(GLint*)` correctly.
- Fix: cast changed to `(GLint*)&bCompressed` (both types are 32-bit;
  value is only tested for zero/non-zero). Compile-level only; this is
  Gfx_wrapper.cpp, NOT the lane-restricted GfxLibrary.cpp.
- Files touched: `repo/fgs-psvita/Sources/Engine/Graphics/Gfx_wrapper.cpp`.

## Iteration 7 — engine-build7.log — Gfx_wrapper FIXED; 1 error

### Wall 7: `CommunicationInterface.cpp:127: 'ESOCKTNOSUPPORT' was not declared`
- The PLATFORM_UNIX socket-error string table lists ESOCKTNOSUPPORT
  unconditionally. newlib's sys/errno.h does define it (124), but it is
  not exposed under the feature-test/errno profile the 3DS build compiles
  with (compiler suggested EPFNOSUPPORT instead).
- Fix: wrapped that one table entry in `#ifdef ESOCKTNOSUPPORT`, exactly
  the pattern the same table already uses for ENOSR/ENOPKG. The entry is
  diagnostic-only (errno → string), so omitting it where the errno does
  not exist is semantically right on every platform.
- Files touched: `repo/fgs-psvita/Sources/Engine/Network/CommunicationInterface.cpp`.

## Iteration 8 — engine-build8.log — ESOCKTNOSUPPORT FIXED; 1 error

### Wall 8: `Terrain.cpp:1007: conversion from 'int' to 'FIX16_16' is ambiguous`
- `FIX16_16 fiMaskDiv = 1;` — FixInt's constructors cover SLONG, ULONG,
  SWORD, UWORD, SBYTE, UBYTE, float, double. The `signed int`/`unsigned
  int` constructors are present but COMMENTED OUT upstream, because on
  platforms where SLONG==int they would be duplicates. Under newlib
  SLONG is `long`, so an `int` literal matches every constructor by a
  rank-equal conversion → ambiguous (8 candidates listed by GCC).
- Fix: enabled those two exact upstream constructors in
  `Engine/Math/FixInt.h`, guarded `#ifdef PLATFORM_3DS` (on 3DS int is
  distinct from long, so no duplication; other platforms untouched).
- Files touched: `repo/fgs-psvita/Sources/Engine/Math/FixInt.h`.

## Iteration 9 — engine-build9.log — FixInt FIXED; reached 77%, 2 errors

### Wall 9: `SoundObject.cpp:637/685: ambiguous overload for operator>>/<< (CTStream, int)`
- `int iDroppedOut; *pistr >> iDroppedOut; *pistr << iDroppedOut;` —
  CTStream (Engine/Base/Stream.h) has operators for SLONG/ULONG/UWORD/
  SWORD/UBYTE/SBYTE/float/double/int64 but none for plain `int`, because
  int IS SLONG on upstream platforms. Under newlib the int argument
  converts equally well to several overloads → ambiguous. Same
  int32_t-spelling root class as Walls 1/4/5/8.
- Fix: added `int`/`unsigned int` operator>> and operator<< to Stream.h,
  guarded `#ifdef PLATFORM_3DS`, implemented via SLONG/ULONG temporaries
  (identical 4-byte width and BYTESWAP order, so the stream format is
  unchanged).
- Files touched: `repo/fgs-psvita/Sources/Engine/Base/Stream.h`.
- NOTE: Stream.h is also widely included → iteration 10 is a full rebuild.

## Iteration 10 — engine-build10.log — Stream FIXED; reached 89%, 3 errors

### Wall 10: `BSP.cpp:534/683/684: register specified for 'params_q8'/'radius_d18' is not general enough`
- `Engine/Templates/BSP.cpp` contains the Vita port's NEON sphere-test
  hack (`TestSphere_hack`, inside `#ifdef SPHERE_HACK`): blocks guarded
  only by `#ifdef __arm__` pin variables to NEON registers
  (`register double params_q8 __asm__("q8")`, `radius_d18 __asm__("d18")`)
  and emit NEON instructions. ARM11 MPCore has VFPv2 only — no NEON, no
  q registers, d-regs only d0–d15 — so GCC rejects the pinned registers.
- Verified every asm block either has a portable C `#else` (the three
  compute blocks) or is a register preload for one of those blocks (the
  other three); disabling all six gives the complete portable path.
- Fix: all six `#ifdef __arm__` guards in BSP.cpp changed to
  `#if defined(__arm__) && (defined(__ARM_NEON__) || defined(__ARM_NEON))`
  — the same guard `Engine/Models/RenderModel_View.cpp` already uses for
  its NEON block, so Vita/NEON builds are unchanged.
- Files touched: `repo/fgs-psvita/Sources/Engine/Templates/BSP.cpp`.

## Iteration 11 — engine-build11.log — BSP FIXED; 1 error

### Wall 11: `SeriousSam/SeriousSam.cpp:35: fatal error: mntent.h: No such file or directory`
- ⚠️ RESTRICTED FILE (startup lane owns SeriousSam/*.cpp): this fix is
  purely compile-level, no logic touched, flagged here as instructed.
- The `#include <mntent.h>` (line 35) sits under PLATFORM_UNIX with an
  exclusion list (MACOSX/FREEBSD/PSVITA). mntent is a glibc mount-table
  API; newlib has no such header, and a grep confirms nothing in the
  file uses any mntent function or type — the include is vestigial here.
- Fix: added `&& !defined(PLATFORM_3DS)` to the existing exclusion
  condition, with a SAM3DS comment. One preprocessor line changed.
- Files touched: `repo/fgs-psvita/Sources/SeriousSam/SeriousSam.cpp`.

## Iteration 12 — engine-build12.log — mntent FIXED; **ALL COMPILATION DONE — reached the LINK**

`[71%] Linking CXX executable ssam-tfe` was attempted (the % is
misleading at this stage; every TU in Engine/Entities/Game/Shaders/
SeriousSam compiled). Link failed with only library-location problems:

### Wall 12: `ld: cannot find -lvorbisfile / -lvorbis / -logg / -lz / -lctru`
- Root causes (two):
  1. No `-L` paths at all: the hand-rolled toolchain adds none and
     3dsx.specs adds none, so even libraries that exist on the system
     (portlibs libz.a, libctru.a) were unfindable.
  2. Float libvorbis simply does not exist for 3DS in portlibs — only
     Tremor, `libvorbisidec.a` (+ headers in portlibs/3ds/include/tremor),
     which is self-contained (own ogg framing) and exports every ov_*
     entry point the engine's ov_functions.h needs (verified with nm).
- Fixes (all in `Sources/CMakeLists.txt`, SAM3DS-marked):
  - Early `if(N3DS)` block: `set(USE_TREMOR TRUE CACHE BOOL ... FORCE)`
    (cache-force because the USE_TREMOR option() is declared later).
    The engine's USE_TREMOR path is first-class: SoundDecoder.cpp picks
    `<tremor/ivorbisfile.h>` and the tremor ov_read/ov_time_seek
    signatures. Integer decode is also the right call on ARM11.
    NOTE for coordinator: the given configure command needs NO new
    flags — the N3DS branch forces this itself.
  - The `STATIC_LIBVORBIS` link block now links `vorbisidec` (only)
    when N3DS, the original trio otherwise.
  - Late N3DS block: `target_link_directories(ssam PRIVATE
    ${DEVKITPRO}/libctru/lib ${DEVKITPRO}/portlibs/3ds/lib)`.
- Files touched: `repo/fgs-psvita/Sources/CMakeLists.txt`.
- Side effect: -DUSE_TREMOR=1 is a global define → iteration 13 is
  another full rebuild.
- CORRECTION (from iteration 13's link): Tremor is NOT ogg-free — its
  vorbisfile.c consumes libogg. The N3DS vorbis link is `vorbisidec ogg`.

## Iteration 13 — engine-build13.log — link attempt #2: 25 unique undefined symbols, 3 classes

1. `ogg_page_* / ogg_stream_* / ogg_sync_* / oggpack_*` (22 symbols) —
   Tremor needs libogg after all. Fix: N3DS vorbis link is now
   `vorbisidec ogg` (CMakeLists). 
2. `main` — the N3DS link block linked libSDL2.a but not libSDL2main.a,
   whose n3ds shim provides main() → SDL_main. Fix: libSDL2main.a added
   before libSDL2.a in the N3DS link block (CMakeLists).
3. `__tls_get_addr` — `__thread` variables (ThreadLocalStorage.h) in
   Stream.cpp/Timer.cpp (MessageDispatcher.cpp likewise). devkitARM/
   newlib has no GNU TLS runtime on 3DS and the crt0 sets up no TLS
   block; checked the alternatives: libgcc does contain emutls, but
   this GCC 16 build rejects `-femulated-tls` ("unrecognized option"),
   and writing a real __tls_get_addr needs per-thread TLS blocks the
   platform does not provide. Fix: ThreadLocalStorage.h gains a
   PLATFORM_3DS branch making THREADLOCAL a plain global (the same
   expansion the SINGLE_THREADED branch uses), WITHOUT defining
   SINGLE_THREADED (which would flip Timer/Network/main-loop code
   paths and contradict the SDL-synchronization choice).
   ⚠️ KNOWN COMPROMISE, flagged for the coordinator: the four variables
   (_bThreadCanHandleStreams, _plhOpenedStreams, _CurrentTickTimer,
   mbReceivedMessage) are process-wide instead of per-thread. Fine for
   the Phase 1 boot-to-menu goal; the proper later fix is SDL-TLS-backed
   storage if engine worker threads come to depend on them.
- Files touched: `Sources/CMakeLists.txt`,
  `Sources/Engine/Base/ThreadLocalStorage.h`.
- ThreadLocalStorage.h is widely included → iteration 14 is a full rebuild.

## Iteration 14 — engine-build14.log — ✅ **ssam LINKED. BUILD_EXIT:0**

```
[ 76%] Linking CXX executable ssam-tfe
[100%] Built target ssam
```
Zero undefined references. Artifact:
`phase1/build1/engine-build/ssam-tfe` — ELF 32-bit LSB ARM EABI5,
statically linked, not stripped, with debug_info; 12 MB on disk;
arm-none-eabi-size: text 4,368,596 / data 142,312 / bss 323,100
(4,834,008 bytes total image) — comfortably inside the 178 MB profile.

### Lane 1 result: COMPLETE
Whole engine + Entities + Game + Shaders + SeriousSam compiled and the
ssam executable linked. Dominant root cause across walls 1/4/5/6/8/9 was
one fact: newlib spells `int32_t` as `long`, glibc/MSVC spell it `int`,
and a decade of engine code silently assumes they are the same type.
Remaining known compromises are the two flagged in-line: the TLS
plain-globals fallback (Wall 13.3) and Tremor-instead-of-float-vorbis
(Wall 12, a deliberate platform choice). No edits were made to
SeriousSam startup logic or GfxLibrary.cpp display logic; the single
SeriousSam.cpp touch is the preprocessor include guard in Wall 11.
