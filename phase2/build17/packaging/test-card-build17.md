# Sam Build 17 — test card

**Build 17 = game-on OOM forensics: name the allocation that
kills the game seconds after "game on"** (patch 23; audit:
phase2/night-shift/gameon-alloc-audit.md). CIA:
`sam3ds-BUILD17-178.cia` — CTR-P-SAM18, title
0x00040000053A1200. Installs ALONGSIDE Build 16; data folder
unchanged (`sdmc:/sam3ds/data/`, including the `Levels`
folder and the `Controls/Controls0.ctl` preset from Build
16's card).

## Why this build exists

Build 16's Azahar retest proved the short-enum root-cause fix
completely — clean state read, zero guard interventions —
and then the guest died seconds after "game on" with
`FatalError: Not enough memory!`, before any world frame.
That unsized message is the C++ new-handler's: the failing
allocation goes through `operator new`, not the engine's
`AllocMemory`, so no size or caller was ever printed.
Build 17 interposed `operator new` — and the instrumented
Azahar run NAMED it on the first try: a **128 MiB**
`operator new[]` from `CTMemoryStream`'s constructor. Every
memory stream in the engine pre-allocates a 128 MB buffer
(a PC virtual-memory assumption); the first one created
after game-on is the CRC-gather stream at the end of
session start. **The fix is in this build:** memory streams
now start at 256 KB on 3DS and grow by doubling on write —
the class was always documented as "dynamically resizing",
it just never resized. The fixed build's Azahar run went
all the way: every game-on stage passed, first RenderScene
rendered, world frames streaming, still alive at heartbeat
frame 3000+ when the run ended. All Build 16 fixes kept;
FREEGUARD v5 unchanged.

## The test (same as Build 16's card)

1. Install `sam3ds-BUILD17-178.cia` (FBI), launch it.
2. Single Player → New Game → Tourist → Hatshepsut.
3. Let it load. When/if the game starts, try to move/look
   (Circle Pad / C-Stick per the Controls0.ctl preset).
4. Send back `sdmc:/sam3ds/build17.log` (and a crash dump if
   one appears).

## What the log will show

- The Build 16 proof lines, rebranded: `SAM3DS B17 LAYOUT
  sizeof(EventEType)=4 … m_strMessage)=320`, state done with
  FREEGUARD v5 counts insane=0.
- `SAM3DS B17 STAGE S0/S1/S3/S4/S5/S6 …` lines after
  game-on, then `WORLDCLIP armed (first RenderScene)` and
  world frames. In Azahar the view renders flat-purple
  (texture correctness is the next work item) — the point of
  this build is that it RUNS.
- Hardware is still the real verdict: Azahar's .3dsx heap
  is only ~25 MB, the CIA profile is 178 MB. A hardware run
  also exercises the memory-stream growth path under real
  save/load (quickload is still off-limits per the standing
  card rules — just play).
