# SERIOUS SAM — Build 32 test card (v1.32.0)

**Your turn.** Same game as Build 31 — nothing about gameplay
changed. What changed is the logger again: Build 31's run proved
the flood parks *between* frames, in the main loop's
between-frames segment, and then went silent because that
segment had no markers inside it. Build 32 puts four markers
inside it, so the next park names the exact occupant it died
in — and the marker-step trace for the in-tick stalls now
rides the Witness channel too, where it can't be eaten.

**New in this build: the Witness now sends PICTURES.** The
game streams a small screenshot of the top screen to the
Witness app every ~5 seconds while you play, and one big
full-screen shot the moment a park is detected. Watch for the
first frame landing in the app's screenshot pane (tag SAM/32)
— that's the sender working.

## Before you launch (the PC logger — THE WITNESS)

1. On your PC, run the Witness app (it shows the screenshot
   pane; the wire format for the lines is unchanged from
   Build 31). Leave it running.
2. Install `sam3ds-BUILD32-178.cia` as usual and launch.

## The run

1. **TFE, New Game, and let the intro PLAY — do not skip it.**
   The flood's known ignition is mid-cinematic; that's the
   run this build is aimed at. If it locks: don't touch
   anything for ~10 seconds (the Witness is streaming the
   parked state the whole time), then power off.
2. If it survives the cinematic, play a free minute or two
   and quit normally.
3. TSE leg if you're up for it: same shape, intro played.

## What to send back

- **The receiver's capture file** (`witness-SAM-32-*.log`) —
  the primary deliverable, same as Build 31.
- Plus `build32.log` from the SD root if anything looks odd
  (the Witness file on SD, `build32-witness.log`, is the
  backup channel, same as before).

## What we're reading for

- If it floods: the W31 lines' `engwp` now stops at one of
  the four new names — LOOP_HEAD (DoGame's own tail),
  PACING (the frame-rate limiter's sleep), PUMP_DONE (the
  event pump), INPUT_DONE (the between-frames housekeeping).
  Whichever name it parks on is the occupant that owns the
  flood; the W31RING dump shows the road in.
- W31STEP lines in the capture/witness file: the intro
  chain's marker steps on the Witness channel — if one of
  the long in-tick stalls (Build 31 saw two: 20 s and 49 s)
  recurs, the steps bracket it.
- Carried over, in passing: PREP free-play receipts in
  build32.log, the NETRICSA map page if you open the
  computer (class 79), TEXARM still at arm=0.
- Screenshots: the app's screenshot pane (SAM/32) should show
  the game updating every few seconds; if it parks, one
  full-screen frame should land with the frozen scene. If the
  pane stays empty the whole run, say so — the W31SHOTSTAT
  lines in the capture will tell us whether the sender ran
  and its chunks failed, or never ran at all.
