# SERIOUS SAM — Build 31 test card (v1.31.0)

**Your turn.** This build is the new logger itself: nothing about
the game changed from Build 30 — what changed is that the console
now talks while it runs, so the flood's next run narrates its own
lock-up live instead of leaving us a truncated file.

## Before you launch (new — the PC logger)

1. On your PC, in the folder where you keep these builds, run:
   `python witness-receiver.py`
   (It's in builds/ next to the CIA. It listens on UDP 39731 and
   files everything it hears into timestamped captures, one per
   game/build. Leave it running.)
2. Install `sam3ds-BUILD31-178.cia` as usual and launch.

No config needed on either side: the console broadcasts, the
receiver catches. If nothing arrives (some routers eat
broadcast), say so — there's a one-file fallback (a
`witness.cfg` with your PC's IP) and the SD files below still
work exactly like always.

## The run

1. **TFE, New Game, and let the intro PLAY — do not skip it.**
   Build 29's flood ignited mid-cinematic; that's the run this
   logger was built for. If it locks: don't touch anything for
   ~10 seconds (the logger is streaming the parked state the
   whole time), then power off.
2. If it survives the cinematic, play a free minute or two and
   quit normally.
3. TSE leg if you're up for it: same shape, intro played.

## What to send back

- **The receiver's capture file** (`witness-SAM-31-*.log` in the
  folder you ran it from) — this is the primary deliverable now.
- Plus the usual `build31.log`, and `build31-witness.log` from
  the same SD root (the logger's own file — the backup channel),
  if the stream stayed dark.

## What we're reading for

- The stream arriving at all (W31HEAD/W31NET lines in the
  capture) — the first live proof of the PC logger.
- If it floods: W31 lines at 250 ms cadence with `engdwell`
  climbing, `engwp` naming where the engine layer stopped
  (RENDER_START vs SWAP_CALL is the whole question), draws
  still climbing underneath, and the W31RING dump — the road
  into the park.
- PREP receipts in build31.log (the B30 widening's free-play
  hits, split opening vs free) — carried over from B30's card.
- In passing, same as ever: the NETRICSA map page if you open
  the computer (class 79), TEXARM still at arm=0.
