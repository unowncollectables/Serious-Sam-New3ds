# Serious Sam: The First Encounter · New 3DS preview 1.53.0 (Build 53)

**Not built yet.** This build was written without a 3DS toolchain, so it has
not been compiled, packaged or run. Build it with
[the 1.53.0 build steps](../phase2/build53/BUILDING.md); if it fails to
compile, the log of the failure is the most useful thing to send back.

| Identity | Value |
|---|---|
| In-game log banner | Serious Sam 3DS Build 53 Dot QA0 |
| Main log | `sdmc:/sam3ds/build53-dotqa0.log` |
| Title ID | `00040000053A1300` (same app, installs over 1.52.0) |
| Raw title version | `1872` |

## What changed since 1.52.0

- **Stutter:** every ~10 seconds the game used to stop to write a burst of
  log lines to the SD card. Log lines are now written by a helper thread on a
  spare CPU core, so the game no longer waits for the card. Nothing is
  removed from the log.
- **Finding slow spots:** when a frame takes much longer than usual, the log
  gets a `SAM3DS B53 SPIKE` line saying where that frame's time went.
- **Water and fire cost (optional):** an SD marker lowers the resolution of
  animated water, fire and lava textures. Off unless you add the marker.

## What to try on the console

1. Back up `sdmc:/sam3ds/data/SaveGame/` and install over 1.52.0 as usual.
2. Play a few minutes of a level you know well, same save as on 1.52.0.
   **Does the odd stutter every ~10 s go away?**
3. Go to your known low-fps spots. Note the level and the place.
4. **Water/fire A/B:** create an empty file `sdmc:/sam3ds/fxlow.txt`, restart
   the game, and revisit the same spot (a water or fire area if you have one).
   Delete the file afterwards to get the full-quality look back.
5. Send back `build53-dotqa0.log` and which spots felt slow.

## Reading the log

- Near the top after the menu: `SAM3DS B53 LOG async core=2 ...` means the
  helper thread is running (core 1 is fine too). `LOG sync` means it is off.
- `SAM3DS B53 SPIKE ... ms=120 avg=33 ... scene=60 ... upl=5/40ms fx=2/3ms`:
  one slow frame. `upl` = textures uploaded the first time they appeared,
  `fx` = water/fire texture updates, `scene`/`walk`/`tick` = rendering, world
  walk and game logic. Whatever is biggest is the cause of that hitch.
- `SAM3DS B53 FRAME ... spikes=N ... logcore=2 ringfull=0` every ~10 s.
  `ringfull` above 0 means some lines still had to be written in place.

## If something goes wrong

- Crash hunt: create `sdmc:/sam3ds/synclog.txt` to go back to writing every
  line immediately (the old behaviour, with its stutter). With the helper
  thread on, a hard crash can lose the last few milliseconds of log lines.
- An out-of-memory stop still writes `build53-dotqa0-oom.log` and now waits
  briefly so the main log's last lines reach the card.

See [the patch record](../phase2/patches/59-build53.md) for the details.
