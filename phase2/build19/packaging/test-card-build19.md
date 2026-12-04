# Sam Build 19 — test card

**Build 19 = CONVERGENCE: the hard-lock fix, the texture
fix, load timers, and the bottom-screen loading bar**
(patch 25; verdict: phase2/hardware-verdict-build18.md).
CIA: `sam3ds-BUILD19-178.cia` — **frozen identity:
CTR-P-SAM19, title 0x00040000053A1300, version 1.19.0.**
It installs **OVER Build 18 as an update** (same title —
no new HOME-menu orphan). **Copy nothing new** — the data
folder is unchanged (`sdmc:/sam3ds/data/`, including the
`Levels` folder and the `Controls/Controls0.ctl` preset
from before, which stays exactly as it is).

## Why this build exists

Your Build 18 run played ~6,500 in-world frames and then
hard-locked (forced power-off, no dump) in the staging
ring's rewind burst: the rewind path's unbounded
`C3D_FrameSync()` was entered after rewind #8 and never
returned. Build 19 bounds that wait (500 ms poll on the
same vblank counters), names it in the log before it
waits (`RINGSYNC #N enter`), and on timeout forces a
frame cycle and keeps playing — a GPU stall becomes a
logged hitch, not a power-off. The heartbeat now carries
the ring state (`ringoff/ringtotal/rewinds/syncs/
synclastms/synctimeouts`).

Textures: the fetch audit's prime suspect was the mip
walk — on a level-size mismatch it broke off, leaving
the remaining allocated mip levels as uninitialised
memory that minified world faces sample (menu draws sit
at LOD 0 and never touch them). Build 19 clamps the
texture's LOD maxLevel to the last level actually
written and logs `MIPCLAMP` with the texture's name.
The ORIENT probe also no longer leaves its own texture
bound on unit 0. Plus the checksum bracket (one FNV-1a
at post-FRMS / at-upload / at-capture, with texture
names) and extra one-line discriminators, so if the
flat-colour world survives, this log names where.

Loads: LOADTIMER stage timers (boot → archives →
gfx-init → menu → load-begin → preload/state/entity
marks, plus guard/upload/stream sub-timers) print the
load's cost split for the first time, two guard wins
ship (TexUntag early-out, registry slot reuse), and the
**bottom screen gets a loading bar**: stage label,
per-stage fill, and real done/total counts on the
entity stages.

## The test

1. Install `sam3ds-BUILD19-178.cia` (FBI) — it replaces
   Build 18 in place. Launch it.
2. Single Player → New Game → Tourist → Hatshepsut.
3. **During the load, watch the BOTTOM screen: the
   loading bar should draw there (stage label + fill,
   entity counts on the entity stages). Take a photo of
   the bottom screen if you can** — it also settles
   whether the bar is oriented correctly.
4. **When the game comes on, take ONE PHOTO of the top
   screen before you move.** Sandstone world = the mip
   fix (or the platform) did it; flat saturated colours
   again = the defect survives, and this log's TEXCHK /
   MIPCLAMP / EMITSTATE lines name the seam.
5. Then play PAST the old lock point: wander, turn,
   push into new views and texture-streaming bursts —
   several minutes at least. **The pass signature is a
   `RINGSYNC TIMEOUT` line in the log instead of a
   freeze.** If it does freeze, the log tail will show
   `RINGSYNC #N enter` with no rewind after it — that
   names the new waiter.
6. While playing, try the controls — Circle Pad, C-Stick,
   buttons — and note anything that feels wrong.
7. **Exit tests (new, class-44 fold-in) — both kinds, in
   this order if the flow allows:**
   a. **HOME-press exit (parked):** while in the game,
      press HOME and close the game. Expect NO freeze:
      the log tail should show `EXIT: kind=parked`, the
      `SKIPPED … (parked)` lines, and end with
      `EXIT: clean exit -- End() complete (kind=parked)`.
      If it does hang, the last EXIT line names the step.
   b. **Voluntary quit (separate short run is fine):**
      boot → menu → quit the game from the menu. Expect
      `EXIT: kind=voluntary`, `EXIT: teardown begin
      (voluntary)` … `EXIT: teardown done`, and the same
      clean-exit marker with `kind=voluntary`.
8. Send back `sdmc:/sam3ds/build19.log`, the photos, and
   a crash dump if one appears.

**Standing warning: don't open Video options.** (The
quicksave caution from earlier cards is dropped —
Build 18's run proved the quicksave path works; it is
just not this test's subject.)

## What the log will show

- `SAM3DS BUILD 19` banner; log file `build19.log`.
- `SAM3DS B19 LOADTIMER stage=… t=… dt=…` ladder +
  `UPLOADTIMER` / `STREAMTIMER` snapshots at
  brushes-done and state-done; the S0–S6 `STAGE` lines
  now carry `t=<n>ms`.
- `SAM3DS B19 TEXCHK post-frms / at-upload / at-capture`
  lines (capped) with texture names and checksums;
  `MIPCLAMP` if any texture's mip walk breaks early;
  WORLDCLIP lines extended with `uv1/uv2`, `texmod`,
  `blend`, `chk`; `EMITSTATE` bind-identity lines for
  the first 8 world draws.
- Heartbeats every 300 frames with the ring fields
  above. Healthy = no `RINGSYNC TIMEOUT`, splits/draws/
  cmdbuf as in Build 18.
- Exit lines (`SAM3DS B19 EXIT: …`) at every quit: the
  kind capture, the teardown bracket or SKIPPED lines,
  and the clean-exit marker as the log's last word.
