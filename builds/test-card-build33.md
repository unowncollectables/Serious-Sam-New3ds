# SERIOUS SAM — Build 33 test card (v1.33.0)

**Your turn.** Same game as Build 32 — nothing about gameplay
changed. This build finishes the Witness. Your Build 32 run
taught it two lessons, and both are fixed here:

1. **The 9-minute load is no longer invisible.** The load ran
   inside the New Game button press, where none of the
   Witness's markers live, so the app called a healthy load
   CRASHED for nine straight minutes. The Witness now also
   watches the engine's raw counters and the load's own
   progress numbers directly — no markers needed — and the
   load itself is bracketed and narrated end to end.
2. **The real park got a finer net.** Your run's actual freeze
   parked one stretch past the markers Build 32 added, in the
   between-frames housekeeping. That stretch now has a marker
   per occupant, so the next park names the exact one.

And the screenshot flood is fixed by policy: Build 32's sender
was flawless and still drowned the wire — the false park
re-armed a full-screen shot about once a second for the whole
load. Now: **one full-screen shot per park, period**, small
shots every ~5 s while you play, and the bursts are paced
instead of blasted.

## Before you launch (the PC logger — THE WITNESS)

1. On your PC, run the Witness app and leave it running.
   (The app already understands the W31 lines. The new
   LOADING / WITNESS STALE split lights up when the app-side
   update ships — until then the app may still call a load
   WORKING via its counters, which is now *true signal*: the
   console-side lines underneath it carry the real story.)
2. Install `sam3ds-BUILD33-178.cia` as usual and launch.

## The run

1. **TFE, New Game, and let the intro PLAY — do not skip it.**
   Same target as Build 32: the flood's known ignition is
   mid-cinematic. During the long load, glance at the app if
   you like — the load should read as progressing, not
   crashed. If it locks: don't touch anything for ~10
   seconds (the Witness is streaming the parked state the
   whole time), then power off.
2. If it survives the cinematic, play a free minute or two
   and quit normally.
3. TSE leg if you're up for it: same shape, intro played.

## What to send back

- **The Ghost Packet for the session** (the app's one-click
  bundle) — the primary deliverable.
- Plus `build33.log` from the SD root if anything looks odd
  (the Witness file on SD, `build33-witness.log`, is the
  backup channel, same as before).

## What we're reading for

- **The load, narrated**: `W31LOAD newgame begin/end`
  brackets, `W31LOAD stage=…` phase marks, and `W31LIVE`
  lines reading `live=LOAD` with `loaddone`/`loadpct`
  climbing through the whole load. The 9-minute silence
  should never happen again.
- **If it floods**: the last stamp now names a housekeeping
  occupant — HK_CURSOR, HK_ADDON, HK_INPUTSTATE, HK_MENUGATE
  or HK_TOUCHKB — instead of stopping at PUMP_DONE. We have
  a named prime suspect (the touch overlay's frame-open,
  patch 40 §4); the stamp either convicts it or clears it.
- **Screenshots**: the pane should show small frames every
  few seconds while you play, and at most ONE full-screen
  frame per park. `W31SHOTSTAT` in the capture now counts
  requested vs sent vs dropped, so the economics are on the
  record either way.
- Carried over, in passing: PREP receipts in build33.log,
  the NETRICSA map page if you open the computer (class 79),
  TEXARM still at arm=0.
