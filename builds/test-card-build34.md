# SERIOUS SAM — Build 34 test card (v1.34.0)

**Your turn.** This is the fix build. Your Build 33 run
convicted the freeze: the game parked inside the touch
overlay's frame-open — an *unbounded* wait for the GPU,
running in the between-frames housekeeping, downstream of a
burst of graphics-queue distress. Build 34 removes the wait:

- **The bottom screen can no longer park the game.** Its
  frame-open is now a bounded poll (8 ms, then it gives up
  and skips that repaint). If the same distress recurs, the
  loop should survive it — the bottom screen may flicker or
  drop repaints, but the game keeps going, and the Witness
  counts every skip (`fbtimo=` on its lines) so we can see
  exactly what the fix absorbed.
- **The Witness now configures itself.** No config file, no
  IP, nothing to edit — see below.
- The texture-prep worker is retired (four runs, zero hits —
  it was preparing textures the game never asked it for).
  One line in the log says so; nothing for you to test.

## Before you launch (the PC logger — THE WITNESS)

1. **Use the updated Witness app** (the current download —
   it has the beacon and the screenshot fixes) and leave it
   running.
2. **About `witness.cfg`: you don't need it any more.** If
   there's one on your SD card from earlier testing, you can
   delete it — the app now announces itself and the console
   finds it on its own. (Leaving it there is harmless too;
   it's just ignored once the app is heard.) The stream
   should appear in the app with **no config file present** —
   that's one of the things this run proves.
3. Install `sam3ds-BUILD34-178.cia` as usual and launch.

## The run

1. **TFE, New Game, and let the intro PLAY — do not skip
   it.** Same ignition point as always: mid-cinematic, after
   the long load. If the distress shows up, this is the run
   where we find out whether the loop rides through it.
2. If it survives the cinematic, play a free minute or two.
   While you play: open the computer (NETRICSA) once and
   look at the map page — that exercise is still owed
   (class 79's proof), and the TEXARM vista pair rides
   along if a good viewpoint shows itself.
3. Quit normally if you can. If it locks anyway: don't
   touch anything for ~10 seconds (the Witness is streaming
   the parked state the whole time), then power off.

## What to send back

- **The Ghost Packet for the session** (the app's one-click
  bundle) — the primary deliverable.
- Plus `build34.log` from the SD root if anything looks odd
  (the Witness file on SD, `build34-witness.log`, is the
  backup channel, same as before).

## What we're reading for

- **Self-configuration**: a `W31DISC adopted target=…` line
  early in the stream, and `disc=1` on the Witness lines
  after it — the console found the app by itself. If the
  stream only ever ran on broadcast, that line's absence
  tells us too.
- **The fix, if the distress recurs**: `fbtimo=` climbing
  while the frame counters keep advancing = the wait
  starved and the loop skipped the repaint and carried on —
  the fix holding. If the game still parks, the last stamp
  should now be the engine's own frame-begin family, not
  the bottom UI — a different bug, finally distinguishable.
- **A clean run reads boring**: `fbtimo=0`, load narrated
  as LOAD with climbing counters, small screenshots
  arriving in the app every few seconds while you play
  (unicast now — they should actually assemble this time),
  at most one full-screen shot per park.
- In passing: the one-time `PREP lane closed` line in
  build34.log; the NETRICSA map page (above); TEXARM
  still at arm=0.
