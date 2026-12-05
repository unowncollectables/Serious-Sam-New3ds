# Patch 28 — Build 21: core-parallel loading (+ presentation fold-ins, NETRICSA round 3)

Base: the Build 20 combined tree. Identity: frozen title
0x00040000053A1300 / CTR-P-SAM19, CIA version 1.21.0. All changes
PLATFORM_3DS-gated unless noted; desktop behaviour untouched.

## 1. Parallel dictionary preload (the progress item)

`CTStream::DictionaryPreload_t` (Engine/Base/Stream.cpp) gains a
parallel path (Engine/Base/ParallelPreload.{h,cpp}); the serial
body is preserved verbatim as the fallback (non-3DS, or when no
worker core is granted).

- Phase 1 (main thread): replicate `Obtain_t`'s bookkeeping for
  every dictionary entry — stock find-or-create, filename
  assigned, registered in both stock containers. Existing objects
  are MarkUsed immediately (no load). New objects are enqueued,
  NOT marked used yet.
- Phase 2: worker threads (cores 1 and 2, see §2) plus the main
  thread run each object's `Load_t`. The main thread consumes
  completions IN DICTIONARY ORDER: it performs each item's
  deferred texture uploads (GPU work stays on the main thread —
  citro3d is single-context) and the post-load MarkUsed, so the
  observable upload order and stock state are exactly the serial
  build's. A failed item mirrors `Obtain_t`'s catch path (remove
  from both containers, delete, NULL the preload slot, print
  "Cannot preload %s: %s" with the error string the worker copied
  out on its own thread — the engine's thrown `char*` is never
  carried across threads).
- Nested loads: `CTextureData::Read_t`'s upload tail is deferred
  while a preload item is in flight on the calling thread
  (recorded on the item; dependencies land in the same list, so
  they upload before their dependents). `Sam3DSParEnsureLoaded`
  lets a load that reaches an in-flight object wait for it;
  loader→waiting-on chains are walked so cyclic waits return the
  in-flight object instead of deadlocking (serial semantics).
  `Obtain_t`'s create path notes in-progress loads the same way.
- Locks (each justified by a shared structure the parallel loads
  actually touch):
  - Stock containers + `ser_ulFlags`: one recursive lock around
    the find/create/mark/release bookkeeping in `Obtain_t`,
    `Release`, `FreeUnused` — never held across `Load_t`.
  - `_plhOpenedStreams` list: a LightLock around only the
    AddTail sites and node removals (list surgery is the only
    shared mutation; stream I/O itself is per-object).
  - Zip slot allocation (`UNZIPOpen_t`/`UNZIPClose`): a LightLock
    over slot claim/release. `UNZIPReadBlock_t` is deliberately
    UNLOCKED — per-slot state only, and inflate is the CPU cost
    this build exists to parallelise (B20 hardware: STREAMTIMER
    inflate 337.8 s of the 475.3 s boot-to-world).
  - Memory registry (FREEGUARD's tables): a TRY-lock only. No
    thread ever blocks on it; a contended site degrades exactly
    as documented per site (suffix skipped, cross-check skipped,
    tag move skipped) and increments `sam3ds_ctRegLockSkip`,
    printed as `B21SUB lockskip=` when the REGWINDOW closes.
    Single-threaded behaviour is bit-identical; the guard stays
    the tripwire and its counts stay meaningful.
- Throw buffers: `CTStream::Throw_t`/`ThrowF_t` use a per-throw
  heap buffer on 3DS — the shared static buffer (freed by the
  next throw) is a use-after-free race once two threads throw.

Progress: the main thread publishes the bar's FILE counts from
the consumer loop (iDone = items consumed, iTotal = dictionary
size, same accounting as the progress fraction).

## 2. Affinity — granted, not declared (Jak's lesson)

- RSF `AffinityMask 1 → 7` (cores 0+1+2) — the only RSF change.
  (B20's RSF confined the process to core 0 despite
  CanAccessCore2: true.)
- Once per process, `Sam3DSParProbeAffinity` logs the
  `svcGetProcessAffinityMask` result (granted core bytes), the
  ideal processor and the main thread's priority. Workers are
  created ONLY for granted cores in {1,2}, with the affinity
  argument naming the core and the main thread's priority; a
  NULL threadCreate is logged and that core skipped — no silent
  fallbacks anywhere.

## 3. Presentation fold-ins (Nate's B20 run)

- Selector transition indicator: after a pick, the selector
  presents one frame — lockup on top, entry art + "STARTING" +
  the load-bar geometry at 0% on the bottom — which persists
  through teardown and engine init; the engine then advances it:
  1/3 "PREPARING GAME" (after gfx+sound init), 2/3 "LOADING
  MENU" (after SE_InitEngine). Covers the measured 54.4 s
  selector→menu dead gap. (B19's stale "archives" first-frame
  label in CTR_BeginFrame is removed — superseded.)
- Richer bottom load bar: kind-labelled counts ("FILES n/n",
  "ENTITIES n/n") and a percentage, both formatted from the same
  counters the LOADTIMER lines use (percentage formatting matches
  the top screen's own bar, so the screens cannot disagree).
  `CTR_LoadCounts` gains `iKind`.
- Quiet screens: `ConsolePrintLastLines` is compiled out on 3DS.
  It re-rendered the console tail (last 5 s of prints) glyph by
  glyph on every game frame; B19's hardware log shows 1,901
  lines / 95,473 chars printed boot→game-on, 152 lines / 9,281
  chars in the final LOAD-state window alone — the trailing
  slice of that re-drew over the first in-world frames. The
  console buffer and the SD log file are untouched; only the
  on-screen draw goes. The user-summoned console
  (ConsoleRender) is a deliberate UI and never runs during the
  blocking load; it stays.

## 4. NETRICSA round 3

Evidence base: phase2/hardware-verdict-build20.md + Nate's
corroboration ("trust me i pressed all the buttons"). Source
findings from this build's investigation:

- Every pad path in the port funnels through `SDL_PollEvent`:
  the frontend pump, and CInput's own polled buffer too (SDL's
  n3ds joystick driver refreshes state from HID only when the
  pump runs `SDL_JoystickUpdate`). One stalled pump starves all
  layers at once — consistent with the wholesale swallow.
- The named suspect, `SE_SDL_InputEventPoll`'s TryToLock: the
  lock has NO other locker in the tree (declaration + the poll
  only), so a sustained failure needs a wedged lock with no
  source evidence behind it. Weakened, not convicted; the round-3
  logging is what decides it if the trap ever recurs.

Fixes shipped (fix 4's message-layer exit stays, untouched):

- (a) Polled exit: `CGame::ComputerRender` — the path that ran
  all ~5,400 trapped frames — polls raw libctru HID once per
  frame while the computer is CS_ON/CS_TURNINGON and calls
  `ExitRequested()` directly on a B or START edge, logging
  `netricsa-exit-polled`. The HID read lives in
  GameMP/NetricsaHID3DS.cpp (keeps <3ds.h> out of Computer.cpp).
  It runs after the frontend pump in the frame order, so its
  hidScanInput does not eat the pump's edges.
- (b) Polled logging: button edges (`NETRICSA-POLL edge`) and
  touch/circle arrivals (`NETRICSA-POLL touch=`) logged from
  the same snapshot while the computer is up.
- (c) Skip drains the scripted invoke (EntitiesMP/Player.es):
  pad-skipping a camera watch now (i) clears a scripted
  PAA_STARTCOMPUTER invoke already pending for the player and
  (ii) stamps `sam3ds_tmDisarmComputer`; the PAA setter consumes
  a fresh (<15 s) disarm instead of opening NETRICSA. Spawns
  clear the disarm. The B19 "entered by X" attribution stays
  withdrawn: the entry was the Hatshepsut intro script.

## 5. What stays serial, and why

- Brush archive parse + entity creation: sequential stream over
  live world state — not per-file pure.
- GPU uploads: citro3d single-context; they ride the consumer.
- The two dictionary stages (world textures, state preload) are
  the fan-out: ≈168.5 s of B20's stage time. STREAMTIMER's
  337.8 s inflate spans all stages (every zip read inflates on
  open); the parallel lane reaches the inflate inside the two
  dictionary stages' file opens.

## Gate + hardware numbers

Azahar gate (Dec 4, 2026, final binary):

- TFE pick: PASS — choice=tfe ui=1, engine booted, log at
  sam3ds/build21.log (three stale "Build 20" identity strings —
  engine log stem, engine banner, boot banner — were caught by
  this gate and fixed before packaging).
- Auto-detect (TSE data only): PASS — choice=tse ui=0, TSE
  engine booted through the full MARK ladder and wrote
  sam3ds-tse/build21.log.
- TSE UI pick: NOT re-proven in this session — a gate-harness
  artefact, root-caused: xctl holds keys for the requested
  duration and X autorepeat re-fires the D-down edge throughout
  the hold, toggling the selector highlight repeatedly (final
  state a coin flip; A is immune — its first edge exits). The
  script now uses xctl's 60 ms `tap` for D-down. The selector
  code is byte-identical to B20's, which passed all three
  paths; the hardware card tests TSE first on real input.
- Full Hatshepsut load: the parallel pipeline ENGAGED and
  processed correctly as far as the environment let it be
  observed — PARLOAD begin (items=256 work=77), item 0
  (Brick04.tex) load begin→end state=2, its deferred upload
  checksum-verified (TEXCHK at-upload/at-capture agree), the
  bottom bar presenting truthful counts (FILES 0/256, stage
  "LOADING WORLD TEXTURES", 0%). The run could NOT be carried
  to game-on in Azahar in this session: the shared host ran
  four emulator instances at 1–32% emulation speed, with two
  runs lost to OOM/service-restart kills. FREEGUARD-at-game-on
  in emulation is therefore NOT claimed; the per-item PARLOAD
  tracing added during the gate ships in the build, so the
  hardware log locates any stall to the exact item.
- Affinity in Azahar: the SVC stubs return no grant
  (granted=[0,0,0,0]) → probe logged NOT GRANTED for both
  cores and the pipeline took its serial fallback, loudly.
  The grant exists only in the CIA exheader on hardware;
  Nate's returned log is the affinity evidence (PARLOAD
  affinity + thread lines).

Hardware numbers: Nate's run (card: builds/test-card-build21.md,
TSE first). Baselines to beat (B20, Hatshepsut):
preload-textures 103.5 s, state-preload 65.0 s, boot→game-on
475.3 s; B19 preload-textures 73.4 s.
