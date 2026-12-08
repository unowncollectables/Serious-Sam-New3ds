# SERIOUS SAM — Build 35 test card (v1.35.0)

**Your turn.** This is the race-fix build. Your Build 34 run
died ~207 s into the load on a convicted race: two parallel
load workers preparing models at the same time through one
shared scratch buffer, one of them reading the other's
just-cleared array. It had nothing to do with the Live tap —
that was acquitted byte-for-byte. Build 35:

- **Serialises model preparation** (one lock around the whole
  prepare, its profile timers included) and fixes or acquits
  every same-shaped scratch site the audit found reachable
  from the load workers — the full table is patch doc 42.
- **Makes discovery failure observable**: the console now logs
  a receipt for any datagram it receives, and the Witness app
  stops swallowing beacon-send errors (it shows them in its
  header instead).
- **Carries the colour probe** (the same menu captured three
  ways — B34's frames were the real menu drowned in green),
  **SAMPLERCHK** (asks the GPU sampler directly what it
  returns), the **vblank + in-tick falsifier stamps**, and the
  **W2VID live-view sender** in the console.

## Before you launch (the PC logger — THE WITNESS)

1. **Use the updated Witness app** (the current download —
   it has the beacon-error surfacing and the live-view
   receiver) and leave it running.
2. No config file, same as B34 — the console finds the app
   by itself. If the beacon can't be sent, the app now says
   so in its header ("Beacon: …") instead of failing silent.
3. Install `sam3ds-BUILD35-178.cia` as usual and launch.

## The run

1. **TFE, New Game, and let the intro PLAY — do not skip
   it.** The first receipt is the load itself: it has to get
   *past* where B34 died.
2. If it loads and plays, free-play a few minutes. In order:
   - If a distress episode shows up (stutter/freeze
     pressure), let it ride — TouchKB's bounded wait gets its
     first real reading there.
   - Open the computer (NETRICSA) once and look at the
     **map page** — class 79's proof, 10th asking.
   - The **TEXARM vista pair** rides along if a good
     viewpoint shows itself.
3. **Live view**: in the Witness app, tap Live and watch for
   the moving picture. Leave it running a minute if it comes
   up — the sender's cost ladder needs a few frames to read.
4. Quit normally if you can. If it locks anyway: don't touch
   anything for ~10 seconds (the Witness is streaming the
   parked state the whole time), then power off.

## What to send back

- **The Ghost Packet for the session** (the app's one-click
  bundle) — the primary deliverable.
- Plus `build35.log` from the SD root if anything looks odd
  (the Witness file on SD, `build35-witness.log`, is the
  backup channel, same as before).
- If the app showed a "Beacon: …" note at any point, say so
  (the packet's app log has it too).

## What we're reading for (in order)

- **The load completes**: PARLOAD items **201 and 202 both
  print `load end`**, and the load runs to `game on`. B34
  died between those two items; both printing is the race
  fix's receipt. (The Azahar gate already saw both print and
  the load complete; hardware is the real receipt.)
- **TouchKB's first real reading**: `fbtimo=` climbing during
  a genuine post-load distress episode while the frame
  counters keep advancing = the bounded wait absorbing it.
  `fbtimo=0` through a calm run says nothing either way —
  B34's `0` was uninformative for exactly that reason.
- **Discovery, from the console side**: `discrx=` counting up
  on the Witness lines and a `W31DISC rx tag=…` receipt line
  — if adoption fails this run, we can finally see whether
  anything arrived at the console at all. Plus `disc=1`
  after adoption, as before.
- **NETRICSA map page** (class 79): the map page rendering
  on the combined build. Still owed; this is the 10th
  asking.
- **TEXARM vista pair**: arm=0 still; the pair of
  screenshots from one good viewpoint.
- **SAMPLERCHK lines** in build35.log: four `build` lines
  whose CRCs we check against host-computed values, an
  `armed … build=OK` line, four verdict lines and a `done`
  line. They print once, shortly after the world first
  renders — no action needed from you.
- **The colour probe**: three screenshots arrive early
  (`reason=colourA/B/C`) with a `W31COLOUR` census line
  each. A is the current pipeline; B and C are the two
  alternate capture paths. Whichever one isn't green names
  the guilty stage.
- **First W2VID live view in the app**: the moving picture,
  plus `W2VID`/`W2VCHUNK` traffic and a `vidms=` cost
  reading in the stream. If the picture never moves, the
  stream still tells us which gate held it (mode, adoption,
  or the cost ladder).
- In passing: any `W31TK` release lines (ticks ≥2 s, with
  the read/upload ledger — the in-tick falsifier's first
  data), the new `vbt=/vbb=/gxpend=/lsub=` stamps on the
  live lines, and the `PREP lane closed` line (PREP stays
  closed).
