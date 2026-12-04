# Patch 23 — Build 17: game-on OOM forensics (name the failing allocation)

Build 17 (UniqueId 0x53A12, CTR-P-SAM18, title
0x00040000053A1200). Input: Build 16's Azahar retest
(evidence-20261204-092220) — the enum fix PROVEN (clean state
read, zero guard interventions, LAYOUT exact), the stream fix
proven, then a NEW wall seconds after "game on":
`FatalError: Not enough memory!` before any world frame, with
no size and no caller in the log. Source audit:
`night-shift/gameon-alloc-audit.md`. All Build 16 fixes kept
(-fno-short-enums, Network CTSTREAM bracket, read-ctx hygiene,
LAYOUT line, terrain B4); FREEGUARD v5 unchanged. All markers
rebranded B16 → B17; banner "SAM3DS BUILD 17 (game-on OOM
instrumentation)"; engine log `build17.log`.

## 1. The audit's key finding (shaped the instrumentation)

The fatal string is the UNSIZED `Not enough memory!` — exactly
one site: the non-MSVC C++ new-handler (`Memory.cpp:70`).
Every `AllocMemory`/`ResizeMemory` failure prints the sized
variant (`Memory.cpp:109`/`:856`). **The failing allocation
goes through C++ `operator new`/`new[]`, not `AllocMemory`** —
which is why no size was ever printed: the new-handler
signature receives none. Audit's ranked suspects (game-on path
= `StartSession_t` after `Load_t` returns, then first tick /
first view): (1) player-init precache burst (weapons precache
`PlayerWeapons.es:210`, `InitializePlayer` `Player.es:4296`),
(2) first-tick level-music `CSoundData` load
(`MusicHolder.es:206`), (3) predictor duplication
(`SessionState.cpp:1300`, `World.cpp:1045`), (4) first-frame
renderer (demoted: no WORLDCLIP in the log = death before the
first RenderScene). Acquitted: shadowmap cache-all and
pretouch (both default-off, no config override). Book.tex
retry: allocates only KB-scale temporaries per retry; the one
stock object is created once and held by the stock — not a
per-retry leak, not the OOM cause (audit §4).

## 2. ALLOCFAIL report + operator new interposition (Memory.cpp)

- `Sam3DSAllocFailReport(site, size, caller)` prints BEFORE the
  FatalError, at every failure site:
  `SAM3DS B17 ALLOCFAIL site=%s size=%d caller=%p stage=%s
  sbrk=%p heapbase=%p heapspan=%d arena=%d inuse=%d
  freearena=%d keepcost=%d reglive=%d regactive=%d`
  (sbrk(0) watermark, `__malloc_sbrk_base`, dlmalloc
  `mallinfo`, REGWINDOW live count) plus a big-ring line:
  the last 8 allocations ≥ 256 KB (size@caller) from both
  AllocMemory and operator new, with the largest ever seen —
  names the burst that filled the heap even if the failing
  request is small.
- Wired into: `AllocMemory` NULL path, `ResizeMemory` NULL
  path, `NewHandler` (size −1; the interposition normally
  fires first).
- **Operator new interposition** (`#ifdef PLATFORM_3DS`):
  `operator new`/`new[]` defined in Memory.cpp — libstdc++'s
  are weak archive symbols, so the executable's own
  definitions win for every TU. On malloc failure they print
  the ALLOCFAIL report with the true requested size and
  `__builtin_return_address(0)` (the new-expression's call
  site) before the same `FatalError("Not enough memory!")`
  the stock handler produced. `operator delete`/`delete[]`
  (+ sized variants) forward to `free()` — exactly what
  libstdc++'s delete did, so FREEGUARD's view is unchanged
  (it hooks the engine `FreeMemory` function, never operator
  delete). Nothrow variants keep their stock NULL contract.
  Verified in the ELF: `_Znwj`/`_Znaj`/`_ZdlPv`/`_ZdaPv` are
  `T` (defined in the executable).

## 3. Game-on stage markers (Sam3DSStage, Memory.h/.cpp)

`Sam3DSStage()` prints `SAM3DS B17 STAGE %s` and records the
stage for the ALLOCFAIL report. Sites:
- `Network.cpp` StartSession_t: `S0 load-returned/filter-done`
  (after Load_t + FilterEntitiesBySpawnFlags), `S1
  server-started`, `S3 session-started` (after
  `ga_sesSessionState.Start_t(-1)`), `S4 startsession-done`.
- `Game.cpp` GameHandleTimer: `S5 first-tick` (first in-game
  tick only). GameRedrawView: `S6 first-view begin` /
  `S6 pretouch-done` (first in-game view only).

## 4. The run CONVICTED — fix landed in this same build

First instrumented run (evidence-20261204-095427, pre-fix log
preserved at `night-shift/azahar-run/evidence-build17-prefix/
build17.log`): state read clean again (guard counts all zero,
LAYOUT exact), S0/S1/S3 stage markers printed, then:

```
SAM3DS B17 ALLOCFAIL site=operator new[] size=134217728
  caller=0x122ccc stage=S3 session-started sbrk=0x9841000
  heapbase=0x8008000 heapspan=25399296 arena=25399296
  inuse=23873088 freearena=1526208 … reglive=21733
```

addr2line: caller = `CTMemoryStream::CTMemoryStream()`.
**134217728 = 128 MiB exactly** = `_ulMaxLenghtOfSavingFile`
(`Stream.cpp:49`, `(1UL<<20)*128`). Every `CTMemoryStream`
pre-allocates a 128 MiB buffer in its ctor (Stream.cpp:1230)
"to hold maximum allowed file length (when saving)" — a PC
virtual-memory assumption. The first memory stream created
after game-on is `FinishCRCGather`'s CRC-list stream
(`Network.cpp:2524`, called at the end of StartSession_t —
the S3→S4 window), holding a few KB of CRC data. It could
never succeed in Azahar's 25.4 MB .3dsx heap (arena == heap
span: the heap cannot even grow); on hardware's 178 MB
profile it would have eaten 72% of the heap for a scratch
buffer. None of the audit's top-3 suspects fired — the stage
markers + ALLOCFAIL report named a fourth thing the audit
had not enumerated, which is what the instrumentation was
for. (Big-ring at death: 193 allocations ≥ 256 KB during the
load, largest 1,591,855 B — texture data, all legitimate.)

**Fix (Stream.cpp, the convicted site only):** the class is
documented as a "dynamically resizing stream" but never
resized — `Write_t` is a raw memcpy with no bounds check,
safe only because of the 128 MB pre-allocation. Now:
- Initial capacity on PLATFORM_3DS: **256 KB** (other
  platforms keep the stock 128 MB initial capacity exactly).
- `Write_t` **grows the buffer by doubling** whenever a
  write would pass the end, preserving the written prefix —
  so a legitimately large state stream (MakeDefaultState,
  level remembering, save buffering) still works instead of
  silently overflowing a shrunken fixed cap. This is the
  minimal change that removes the convicted allocation
  without capping any real payload.
- The (pvBuffer, slSize) ctor starts at max(initial, slSize).

A second Azahar run with the fixed build verifies survival
past S4 (verdict in night-shift-1.md's Build 17 section).

## 5. Verification

ELF: 47× `SAM3DS B17` strings, 0× `SAM3DS B16`, ALLOCFAIL /
STAGE / LAYOUT format strings present, interposed operator
new/delete symbols defined. CIA title 0x00040000053A1200
in-file ×5, CTR-P-SAM18 present, SAM17 absent. CIA + .3dsx
in builds/. ELF preserved at phase2/runs/ssam-tfe-BUILD17.elf.
