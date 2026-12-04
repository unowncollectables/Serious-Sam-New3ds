# Sam Build 1 — Luma crash analysis (dumps 17 + 18), Dec 3, 2026

Analyst pass on `crash_dump_00000017.dmp` and `crash_dump_00000018.dmp`
(both 284 B, from Nate's hardware, Build 1 = sam3ds-BUILD1-178.cia,
title ID 0x00040000053A0200 / CTR-P-SAM2). No build1.log exists on the
card — Nate confirmed twice ("sam never pushed it"); the second run had
`data/Scripts/PersistentSymbols.ini` in the CORRECT place and crashed
identically. Build 0 (pure-libctru C probe, same CIA machinery, same RSF
family) ran perfectly on this unit, so packaging/CRT basics are proven;
the fault is in Build 1's own startup path.

## 1. Dump parse (Luma3DS exception dump, format v1.3)

Header (10 u32, 40 B): magic `0xDEADC0DE`/`0xDEADCAFE`, version 1.3,
processor 11 (ARM11), word[4] = 3 (reads as the faulting core in the
v1.3 layout — see caveat below), total size 284, register dump 92 B
(23 u32), code dump 96 B, stack dump 40 B, additional data 16 B.
Sections sum exactly: 40 + 92 + 96 + 40 + 16 = 284.

Register dump (standard ARM11 exception-frame order
r0–r12, sp, lr, pc, cpsr, then FPU/fault-status words):

| Reg | Value | Note |
|-----|-------|------|
| r0 | 0x0029AC70 | in-image pointer (.text/.rodata range — string/table-like) |
| r1 | 0x00000000 | NULL in a register at fault time |
| r2 | 0x00000001 | |
| r3 | 0x0033FDF0 | in-image pointer |
| r4–r11 | 0x00000000 | untouched — very early / leaf context |
| r12 | 0xFFFF7F00 | flags/mask-like constant |
| sp | 0x08007FD8 | app-memory stack; stack dump is nearly empty (2 nonzero words) → shallow call chain |
| lr | 0x003DD624 | in-image return address; also found on the stack dump ✓ |
| pc | 0x0022EEC8 | in-image (image offset ≈ 0x12EEC8 from the 0x00100000 load base) |
| cpsr | 0xA0000010 | User mode, N+C flags set |

Fault-status words in the dump tail read as **DFSR = 0x00000005 →
data abort, "Translation fault, Section"**: the CPU touched an address
whose 1 MB section is not mapped at all (not a permission fault — this
is a wild/uninitialised pointer or a deref of an unmapped region, not a
write-to-ROM). Candidate faulting addresses among the register values:
0x00000000 (via r1), 0xFFFF7F00 (r12), 0x40000700 (a word in the dump's
FPU/extra block — a flags-shaped value, 0x40000700, sitting where a
pointer was expected is a classic bad-pointer signature). The raw dump
does not label FAR unambiguously; Luma's own parser
(`luma3ds_exception_dump_parser`) would, and symbolication of
pc/lr/r3/r0 against the ssam-tfe ELF (image offsets ≈ 0x12EEC8 /
0x2DD624 / 0x23FDF0 / 0x19AC70, all inside the 4,368,596 B .text) is
the other open step — both are queued behind the tree-processing
approval in §5.

Code dump (96 B around PC) shows the neighbourhood: a wrapper that
spills r0–r3 to the stack, calls, restores, calls again, then a run of
four calls and a return; followed by a fresh function prologue
(`push {r4–r8, lr}`; `ldr r3, [pc, …]`; `mov r6, r0`; `ldr r2, [r1]`).
Two VFP float→int conversion words (0xEEB01A60 ×2) sit in the dump's
FPU block. Shape is consistent with a small libc/SDL-style shim or
conversion helper, not with engine game code.

Caveat on header word[4] = 3: if it is the faulting core, the crash was
**not on the main thread** (main runs on core 0) but on a secondary
thread with a shallow, freshly-zeroed stack — which would point at an
SDL/libctru-spawned thread during init. If it is a packed type field,
the main-thread suspects below stand as ranked. Build 2's markers
discriminate the two readings either way (§4).

## 2. Dump 17 vs dump 18 — deterministic

Byte-for-byte comparison: the dumps differ in **exactly one byte** —
offset 0x70, 0x0E → 0x0F, the low byte of the FPSCR-shaped word
(0x0000100E → 0x0000100F: one extra cumulative FP exception flag, the
inexact bit, set on the second run). PC, LR, SP, every other register,
the code dump, the stack dump, process name and title ID are identical.
Conclusion: same instruction, same path, both runs — a hard
reproducible fault. Not memory corruption, not the misplaced ini, not
card state. The ini theory is additionally dead on logic alone: autoplay
and the menu live far downstream of log creation, so a crash there
would have left a log.

## 3. Localisation — why "no log" is the sharpest fact

Per startup-glue.md §1/§5: `SE_InitEngine` creates the filesystem
instance, then the console opens `sdmc:/sam3ds/build1.log`
(`Engine.cpp:563-568`), and `CConsole::PutString` does fprintf+fflush
per call. Any crash at or after the first engine print leaves a
partial log; a crash after console creation but before any print
leaves at least an empty/banner file (patch 05 makes the banner the
first write). **No file at all** ⇒ the fault is strictly before the
console's fopen, i.e. in one of:

- libctru CRT / C++ static initialisation of the linked image
  (Build 0's probe was a C binary — Build 1 is the first C++ binary
  with the engine's heavy file-static objects, and the first to link
  SDL2main);
- `SDL_n3ds_main`'s `N3DS_Init()` (osSetSpeedupEnable, romfsInit) and
  the argv SDL hands to the engine `main`;
- engine `main` → `CommonMainline` → `SubMain` → `Init()` steps before
  `SE_InitEngine`: `SDL_Init(VIDEO|AUDIO)` + joystick attempt,
  `ShowSplashScreen` (SDL_LoadBMP), `DetermineDesktopWidth`,
  stubbed MainWindow calls, `ParseCommandLine`;
- the head of `SE_InitEngine` itself: patch 01's `CUnixFileSystem`
  construction (our 3DS path strings) and `AnalyzeApplicationPath`,
  which run *before* the console exists;
- or the console's fopen itself failing (bad userDir) with the crash
  at the first `CPrintF` dereferencing a NULL log FILE* — r0 = a
  .rodata format-string pointer (0x0029AC70) in a vsnprintf-shaped
  wrapper fits this uncomfortably well.

Everything downstream — patches 02/03/04/06 (GAT_NONE display path,
menu, input), the gro mounting, fonts, the menu loop — is exonerated
by the missing log: none of it had run yet.

**Open cheap check for Nate:** look in `sdmc:/sam3ds/data/` for a stray
`build1.log` — if patch 01's userDir had silently missed, the fopen
could have landed relative to the chdir'd data dir. (Doesn't change
the ranking; would confirm the fopen-failure branch.)

## 4. Ranked causes

1. **Pre-console filesystem/console setup in `SE_InitEngine`
   (patch 01 territory), incl. the fopen-failed → first-print crash
   variant.** Newest code on the path, pre-log by construction,
   register signature (r0 = in-image string pointer, shallow stack)
   fits a stdio/console call. Citations: startup-glue.md §4, §5;
   `Engine.cpp:538, 563-568`; `Console.cpp:190-204, 262-266`.
2. **SDL_Init(VIDEO|AUDIO) in SDL2's n3ds backend as linked here.**
   First heavy foreign code; never exercised on hardware in this
   linkage (Build 0 linked no SDL). Thread-spawn + service init
   (gfx/ndsp) fits the core-3/shallow-stack reading and the VFP
   conversion words nearby (SDL audio conversion shims).
   Citations: `SeriousSam.cpp:575-578`; glue §1.2, §6.
3. **C++ static initialisation / SDLmain argv handling.** Static
   ctors run before any marker-able code; engine `main` concatenates
   argv unchecked (`SeriousSam.cpp:1623-1643`) and CIA launches give
   SDLmain an argv unlike any desktop run (argv[0] may be NULL/empty
   → strcat crash, r0 = string pointer fits). Glue §1.
4. **Init()'s remaining pre-engine steps** (splash BMP, desktop-mode
   query). Documented fail-soft in the glue (§1.3-1.5); low
   probability, kept for completeness.
5. **Ruled out:** autoplay/ini placement (re-run + no-log logic),
   GAT_NONE display/menu/input patches (never reached), gro data
   content (mounting is post-console), sound format (post-console,
   non-fatal by design), CIA/RSF packaging (Build 0 proved it).

## 5. Build 2 — designed, NOT built (approval blocker)

Build 2 = Build 1 + patch 07 (boot markers + bracketing) + patch 08
(fix bundle), fully specified in `patches/07-bootmark-and-hardening.md`:

- **Boot markers**: a dependency-free marker writer (stdio only,
  open-append-write-fflush-close per marker) writing one line per
  startup segment to `sdmc:/sam3ds/boot.log`, starting from a C
  constructor — the earliest our-code hook — then at engine main,
  CommonMainline, SubMain, Init, between SDL subsystem inits, before
  and inside SE_InitEngine (filesystem ctor / console open), and a
  few past the log open. Even a pre-log crash now leaves a last-seen
  segment marker; if all markers land and it still dies, the fault is
  in a secondary thread or post-log, which is itself the answer.
- **Fix bundle**: argv NULL/argc guard in engine main (cause 3);
  SDL_Init split into VIDEO then AUDIO subsystems with markers
  between (cause 2 — behaviour-preserving, and if AUDIO-side init is
  the crasher the VIDEO marker still lands); a NULL-log-FILE* guard
  in CConsole::PutString on PLATFORM_3DS (cause 1's fopen variant —
  defensive, mechanism-real, harmless otherwise); compiled-in
  `sam_bAutoPlayDemos = 0` default on PLATFORM_3DS so a safe boot
  never depends on a user-placed ini (robustness, explicitly not the
  headline fix).
- Packaging: same Lane 3 flow, new title slot CTR-P-SAM3
  (0x00040000053A0300) so it installs alongside Build 1; engine log
  becomes `sdmc:/sam3ds/build2.log` with the Build 2 banner.

**Blocker (explicit):** this workspace tree failed a runtime
execution-risk check during this analysis session. Under that notice
the analyst may read the tree's text but must not build from it, apply
patches to it, run git inside it, or copy its files into the GitHub
repo without Nate's explicit go-ahead. Build 2 is therefore specified
but not compiled/packaged/pushed in this pass. One approval from Nate
("process the Sam tree: build + push Build 2") unblocks a mechanical
apply → build → package → push, and the same approval covers
symbolicating dumps 17/18 against the ssam-tfe ELF.

## 6. Nate's retest (once Build 2 is built)

Install the Build 2 CIA (installs alongside Build 1), data folder
unchanged (TFE .gro set + Scripts/PersistentSymbols.ini already in
place from the re-run). Launch, wait ~30 s, HOME, resume, exit if it
lives. Send back **both** `sdmc:/sam3ds/boot.log` and
`sdmc:/sam3ds/build2.log` — either may be the only evidence — plus the
new crash dump if it dies, and do not delete anything.

---

## Addendum (Dec 3, 2026) — resolved and built

The §5 blocker was lifted by Nate's explicit go-ahead. Symbolication
(see `symbolication-build1.md`) proved ranked cause #3: the fault is
`argv0 = argv[0]` at `SDL_main`+0x10 with argv == NULL / argc == 0,
the values a CIA launch hands SDL's n3ds main. Build 2 (patches 07 +
08 as specified, with the two deviations documented in the
symbolication note) is built, packaged as CTR-P-SAM3 /
0x00040000053A0300, and in Nate's hands with its test card
(`builds/test-card-build2.md`).
