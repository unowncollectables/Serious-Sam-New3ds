# SERIOUS SAM — Build 26 test card

**Build 26 (combined TFE+TSE, v1.26.0)** — `sam3ds-BUILD26-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B25).
Log to send back: `build26.log` from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump number
(or a note that none appeared).

What B26 is: B25's fence **demoted** the staging-race theory — it
fired three times inside the terminal flood with the GX queue at
0–4/32 and the flood didn't care. The GPU was never backlogged;
what's left is a CPU-side busy-wait somewhere in the render path:
draws keep submitting, texture binds keep firing, but the engine
never gets back to the call that ends the frame. B26 doesn't guess
which sub-state it is — it **names** it, four ways:

- **Every marker dispatch in the opening chain is logged by name.**
  Three TFE floods in a row ignited within lines of the
  camera-skip drain at the STARTCOMPUTER marker, and no log has
  ever named the marker the intro dispatches NEXT. B26 logs each
  of the first 160 dispatches (`PAA dispatch #n action=… (Name)`)
  and prints a `PAA chain end` line when a chain completes — so
  the next flood log shows the exact marker sequence up to the
  park, and whether the chain even finished.
- **The PAA trail rides the heartbeat.** Every heartbeat now has
  an `HB2` companion line carrying the last dispatch, its age,
  the drain/invoke counts and the chain count — the trail reaches
  the file on the one line class that has never been lost.
- **A render sub-state trace.** Seven bracketed states (tick /
  view / scene / scene-walk / shadow / mirror / swap) keep entry
  counts, the currently-open state and its age, carried on HB2
  and dumped in full (`WDTRACE`) when a stall episode opens.
  Whichever state is open when the engine parks is the state the
  log names.
- **The watchdog OPEN can't be lost the way B25's was.** B25's
  OPEN payload truncated mid-word (~305 chars in — the PAA fields
  never reached the file). B26 splits it into short lines (OPEN /
  WDOPEN2 / WDSTATE / WDTRAIL / WDTRACE), polls the watchdog from
  the ring fence's entry too (a path proven to run inside flood
  tails), and timestamps the tail line classes (budget resets,
  RINGFENCE, OPEN/CLOSE) so a tail's duration is measurable.
- Carried whole from B25: the queue-drain fence, depth-48
  readahead, the engine-only watchdog counter, class-76/77 fixes.

**Gate note, plainly:** the emulator gate passed both runs again
— TFE loaded to "game on" through the menu, TSE reached its first
tick — with every B26 instrument live in the gate logs (HB2
heartbeats with the trace counters moving, the dispatch log
naming the intro markers). The emulator has still never
reproduced the flood, so your two runs below are the verdict
that counts — same two runs as B25's card, nothing new to learn.

## Test 1 — TFE intro (flood site #1, 3-for-3 at this door)

1. Pick **The First Encounter**, New Game → Hatshepsut, let the
   intro watch start.
2. **Skip the camera watch** (the drain should fire, NETRICSA
   stays closed) — then **keep playing for a few minutes**. This
   transition flooded in B23, B24 and B25. If it locks: leave it
   ~10 seconds (the watchdog, the fence-entry poll and the
   timestamps all need a few seconds of tail to narrate), then
   close it, note whether a dump appeared, and send
   `sdmc:/sam3ds/build26.log` (+ dump number or "none").
3. **The wedge A/B, in passing** (fifth card running — one line,
   as agreed): if you reach the intro vista or anywhere with the
   big flat surfaces, photo the top screen; then console
   (bottom-screen KEYS toggle) → `sam_iTexMaxLevel0=1` → photo
   the **same view** again. Wedges change/vanish =
   deepest-level sampling; identical = not.

## Test 2 — TSE early play (flood site #2)

1. Pick **The Second Encounter** at the selector.
2. **New Game → "In the last episode"** and play for a few
   minutes — B24's TSE flooded in plain early play with no
   warning event; B25's TSE leg never got its run. Same freeze
   protocol if it locks: ~10 s, close, dump number or "none",
   send `sdmc:/sam3ds-tse/build26.log`.
3. Fold-ins, in passing as ever: a **level-list** visit in
   either game (the lazy scan has still never run on hardware);
   if NETRICSA opens in normal play, exit it and watch for the
   green screen; a voluntary START exit from each game keeps
   the class-44 evidence coming.

That's it — TFE intro first, TSE play second, two photos if the
vista cooperates. If either run floods, the log is the test
result this time more than ever: B26 was built so the flood has
to introduce itself. Send it exactly as it lies.
