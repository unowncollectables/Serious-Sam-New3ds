# Patch 35 — Build 28: the narration fix, the build stamp, phase pricing

Scope: hardware-verdict-build27.md §9 items 2 and 1 (in the
brief's order: narration first, stamp second), plus Item 4 —
CPU phase pricing — added on Nate's B27-run observation,
verbatim: *"game is also crazyy slow and seems to be running
off cpu and 1 core if i had to guess."* Build 28 is Build 27
carried whole (the class-79 guard, HB2/WDTRACE, PAA dispatch
logging, the queue-drain fence, depth-48 readahead) plus the
three items below. No optimization work: pricing first, per
the programme's discipline.

Frozen identity: title 0x00040000053A1300 / CTR-P-SAM19, CIA
version 1.28.0 (makerom -ver 1472, derived — see §3).
TMD parse-back + CIA size/md5: §5.

## 1. Item 1 — the narration defect: diagnosis from source

**The convicted blocker.** B27's flood tail (verdict build27
§5): 19 budget resets and 3 fence entries print from the very
functions that host the watchdog poll (`CTR_GxBudgetCheck` →
`CTR_WatchdogCheck`, and `CTR_StageSyncBounded` →
`CTR_WatchdogFenceEntry`), the stall outlasted the episode
threshold inside the surviving tail's neighbourhood — and no
episode OPEN printed, from either poll site, for the second
consecutive build instrumented specifically to make it print.
Until the flood narrates, the WALK suspect (the
`spo_pspoSucc` group-chain walk, B26's prime suspect) cannot
stand trial: every flood verdict since B24 has ended at "no
snapshot from inside the flood."

**What the source acquits.** Read line by line
(`Gfx_CTR.cpp`, `CTR_WatchdogPoll` and its state):

- *The age source cannot be refreshed by the flood itself.*
  `CTR_tmWatchdogLastAdvance` is written only by the poll's
  advance branch, which fires only when
  `CTR_ctEngineFramesEnded` changes — and that counter is
  incremented only in `CTR_EndFrame`. The budget force-cycle
  (the reset branch of `CTR_GxBudgetCheck`) increments
  `CTR_ctFramesEnded`, never the engine counter: B25's
  separation, verified intact in this tree. The candidate
  "a flag the budget force-cycle keeps refreshing" is
  **acquitted from source**.
- *The episode flag cannot stick from a prior episode.*
  `CTR_bWatchdogEpisodeOpen` is set only inside the OPEN
  block and cleared on the next advance; B27's two episodes
  both CLOSEd on the record. **Acquitted.**
- *The poll's arithmetic is correct.* u64 ms deltas against a
  2000 ms threshold; `osGetTime` is libctru's RTC-derived ms
  (its low word wraps — the negative t= stamps — but u64
  deltas are exact, as the two narrated episodes prove).

**What the source convicts: the narration's shape.** The
OPEN is *single-shot and threshold-late by design*: one
~30-line block, emitted exactly once, more than 2 s after the
last completion, through the same buffered log path whose
tail loss every flood verdict documents (B25: chunk loss
truncated both OPENs mid-word; B27: the file cuts
mid-line-class and the unflushed remainder went with the
process). Worse, the episode flag latches TRUE *before* the
first print: if that single emission lands in the final
unflushed window, no code path ever narrates again, however
long the park lasts, with every poll executing perfectly.
B27's timeline puts the threshold crossing within ~0.5 s of
the file cut (the last engine EndFrame is the teleport-settle
frame after the chain end at game-t 573.33; the surviving
tail ends ≈1.5–2.2 s of stall age later) — i.e. the OPEN was
in all likelihood emitted once, into the one window of the
log that never reached the card. Compounding the design
fault, no surviving tail line carried the live stall age, so
"not yet crossed" vs "crossed and lost" was undecidable from
the log — the ambiguity that consumed the B25 and B27
verdicts alike. The defect is not a wrong condition; it is a
narration design with a single point of failure located
precisely in the regime it exists for.

**The fix (Gfx_CTR.cpp, `CTR_WatchdogPoll` restructured).**
The episode machinery is untouched (it works in recoverable
stalls — both of B27's episodes narrated fully). Added,
around it:

1. **A repeating stall snapshot on the stall clock.**
   Every poll that finds the engine counter older than the
   2000 ms threshold — from either site, budget or fence —
   prints `WDSTALL` (via, t=, live stall age, engframes,
   frames, draws, GX queue, inframe) plus the full `WDTRACE`
   line (cur, age, open count, the enter/max dwell split),
   at most once per 1000 ms of stall time, for as long as
   the stall lasts. Repetition is the mechanism: any one
   emission can still be lost with a tail; a park outlasts
   the loss window by minutes, so the parked state reaches
   the file again and again until the process dies. A fence
   entry inside a stall narrates with `via=fence` — the
   B26 design's stated intent, now carried by a path that
   does not depend on the one-shot OPEN.
2. **The stall age on the budget-reset line.** The tail's
   most frequent survivor now carries `engstall=%dms` (ms
   since the last engine EndFrame; -1 before the first
   poll). Any tail fragment now decides "not yet crossed"
   vs "crossed" on its face.

By construction, with frame completion frozen and any poll
site executing, the snapshot prints repeatedly and names the
open render state. Gate validation: §5 (no stall was faked;
any natural gate stall is reported as it fell).

## 2. Item 2 — the build stamp

B27's run arrived named `build26.log` (verdict build27 §1):
the B27 binary writes `build27.log`, so the file's name
indicted the install/send chain, and the log's own banner
still read "Build 22" — attribution rode on a filename and
a hand edit. Four separate hand-maintained stamps existed:
the log banner (frozen at 22), the boot banner (frozen at
21), the log filename (a per-build edit in SeriousSam.cpp),
and the CIA `-ver` (a per-build edit in the packaging
script).

**One source of truth:** `Sources/Engine/Base/Sam3DSBuild.h`
defines `SAM3DS_BUILD_NUMBER` (28) and nothing else writes
the number anywhere:

- Console.cpp prints `SAM3DS_BUILD_BANNER` as line 1 of
  the log;
- SeriousSam.cpp sets `_strLogFile = SAM3DS_BUILD_LOGNAME`
  ("build28"); BootMark3DS.cpp's death log derives the
  same per-root path from it, and its boot banner prints
  `SAM3DS_BUILD_NUMBER`;
- `packaging/build-cia-build28.sh` *reads the define* and
  computes makerom's `-ver` as 1024 + 16·N (the frozen
  1.N.0 packing) — the TMD version and the log's
  self-stamp are now the same number by construction.

Verification (string table + gate log header): §5.

## 3. Item 4 — CPU phase pricing, and the thread census

**The instrument.** The B26 dwell trace timed the seven
render phases (TICK/VIEW/SCENE/WALK/SHADOW/MIRROR/SWAP) but
surfaced them only in stall snapshots — healthy-but-slow
play was never priced. B28 accumulates per-state *total*
dwell (credited at pop, same exclusive top-of-stack
intervals the max-dwell uses: a state's total excludes its
children's intervals) and, on the heartbeat cadence in
`CTR_EndFrame` (every 300 completed frames), prints a
`PHASE` companion line: window engine frames, window wall
ms, mean engine-frame ms, the seven phase totals, and the
untraced remainder (frame time no bracket covers —
frontend, IO, waits). A state open across a window
boundary bills the window it closes in; boundary noise
only. The card asks for a minute of free play after
game-on: those windows are the price sheet.

**The thread census (from source — the factual answer to
"1 core?").** Threads the port creates, exhaustively
(`threadCreate`/`svcCreateThread` across the tree):

- **The main thread — everything.** The game tick, the
  world render (all seven traced phases), the frontend,
  input, sound submission: one thread, running the whole
  engine loop. The RSF places the process at
  IdealProcessor 0 with AffinityMask 7 (cores 0–2
  permitted) and nothing in the port ever moves the main
  thread — so gameplay executes on core 0.
- **The preload workers — load windows only.**
  `ParallelPreload.cpp` creates a pair per
  `Sam3DSParPreload_t` call, pinned one each to cores 1
  and 2 at the main thread's priority (their grants are
  B22-hardware-proven), and **joins and frees both before
  the call returns** (threadJoin/threadFree at the
  function's tail). They do not exist during gameplay;
  each load window creates and destroys a fresh pair.
  (The affinity probe's transient `svcCreateThread`s are
  likewise load-setup only.)
- **Audio — no port thread.** The engine opens SDL audio
  (`SDL_OpenAudioDevice`, SoundLibrary.cpp); SDL's 3DS
  backend maintains its own internal thread(s), which no
  port code creates, pins, or schedules. The DSP/GSP
  system threads are OS-side, not port code.

So for the gameplay phase specifically, Nate's guess is
factually right: every traced phase and the whole engine
loop run on the single main thread on core 0; cores 1–2
serve the load windows and are threadless during play.
That is precisely the gap the Dec 5 scope clarification
names (max-utilization applies to all ports; single-core
gameplay is the gap class). B28 does not move any work —
it prices the phases so the biggest one is the one that
moves next.

## 4. Carried whole from B27

The class-79 guard (all 37 ObtainMapData force-loads),
HB2/WDTRACE dwell trace, every-marker PAA dispatch
logging, the watchdog episode machinery (§1's fix wraps
it, unchanged inside), the queue-drain ring fence,
depth-48 readahead, class-76 flavour-first resolution,
class-77 destructor hygiene + FILTER guard. Source delta
vs B27 is exactly: Sam3DSBuild.h (new), Console.cpp
(banner), SeriousSam.cpp (log name), BootMark3DS.cpp
(boot banner + death-log path), Gfx_CTR.cpp (watchdog
snapshot + engstall + trace totals + PHASE line).

## 5. Packaging and gate evidence

Shipped: `builds/sam3ds-BUILD28-178.cia`, 4,039,616 B,
md5 `aa0cb8e11156b2e9698b2a26c855ca5c`. The packaging
script read `SAM3DS_BUILD_NUMBER` from Sam3DSBuild.h and
derived `-ver` = 1024 + 16·28 = 1472 itself (its first
line of output). **TMD parse-back on the shipped CIA**
(parser calibrated on B27's CIA, which returns raw 1456):
title `0x00040000053A1300`, **version raw 1472 =
1.28.0**. POST_BUILD dtors gate in the engine build:
`sam3ds-check-dtors: OK` (class 77 held). ELF string
table carries `Serious Sam 3DS Build 28`, the WDSTALL
and PHASE formats, the boot banner's `SAM3DS BUILD %d`,
and the standalone `build28` log name; the only two
`build27` strings in the binary are `#line` source paths
baked into the ecc-generated Player.cpp files carried
from B27's tree — debug line markers, not log naming.

Azahar gates (build28/azahar-gate.sh, display :97; the
script's own ENGLOG/evidence-copy references were
retargeted to build28.log after the first load run
polled a stale build27.log path for its full window —
the run's game-on was already proven in the real log;
the gate was re-run clean):

- **TFE load** (`gate-load/evidence-20261206-034352`):
  "LOAD state done / game on" after ~285 s of polling.
  Engine log line 1 = `Serious Sam 3DS Build 28`;
  boot.log banner = `SAM3DS BUILD 28`. PARLOAD 77/77 +
  186/186, failed=0; readahead peakbuffers=48,
  peakbytes=12,264,200 (byte-identical to the B25–B27
  gates). 16 PHASE lines. A first, deeper run of the
  same binary (killed only to fix the gate script)
  played on in-world: 67 PHASE lines, 8 budget resets
  carrying `engstall=` (688 ms on the sampled reset —
  the field works in the wild), DEEPCHK flowing. In
  its deepest in-world window the PHASE split read
  wineng=298 / winms=42,452 / meaneng=142 ms with
  **walk=32,312 ms of the window** — emulator-relative
  numbers, but the split is the signal: the scene walk
  is where the CPU goes in-world, consistent with the
  flood suspect. The hardware free-play minute prices
  it on the real machine.
- **TSE new game** (`gate-tsenew/evidence-20261206-040825`,
  fourth attempt: attempt 1 mis-drove the selector and
  booted TFE, attempt 2 was killed mid-load by a runtime
  restart, attempt 3's drive missed to TFE again —
  the documented XTEST flakiness under VM contention):
  "S5 first-tick" t=295,347 ms after ~300 s of polling.
  LIBRES routed `Entities->EntitiesMP` under
  flavour=tse; zero CLASS77 lines; PARLOAD 53/53 +
  109/109, failed=0; readahead peakbuffers=48,
  peakbytes=13,172,914 (B27's TSE profile); 21 PHASE
  lines; engine log line 1 stamped Build 28.

Narration validation, as scoped: by construction (§1)
plus healthy-silence evidence — across both gate legs
and the deep TFE run, **zero WDSTALL lines and zero
watchdog episodes**: no stall over the 2 s threshold
occurred in the emulator (its loads never produce the
hardware's blocking hold), so there was nothing to
narrate, and the machinery correctly stayed silent.
The first true exercise is the hardware card — the
flood itself is the test, and it now cannot run
unnarrated. MAPICON likewise never fired in either
gate (Azahar's loads never reach the map render, as
established on B26/B27); the card's manual NETRICSA
map exercise is its deterministic first exercise.
