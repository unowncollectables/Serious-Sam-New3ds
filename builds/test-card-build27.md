# SERIOUS SAM — Build 27 test card

**Build 27 (combined TFE+TSE, v1.27.0)** — `sam3ds-BUILD27-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B26).
Log to send back: `build27.log` from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump number
(or a note that none appeared).

What B27 is: **Build 26, whole, plus one guard.** B26's run never
reached either of its tests — it died *in the Hatshepsut load* on a
crash that had nothing to do with the flood: the loading screen's
map page force-loads **both** encounters' NETRICSA map icons, and in
a TFE session the Second Encounter icons don't exist in the TFE data
root. Their load calls leave them empty without an error, and the
retail code then dereferences the empty result — dump 36, a clean
null-pointer abort partway through the state-preload window. On the
retail PC install both icon sets ship together, so the missing check
never mattered there; in the combined build one set is always absent.
B27 NULL-checks every one of those force-loads (all 37): an absent
icon is skipped and logged once (`SAM3DS B27 MAPICON missing …` —
expect a block of those lines for the SE icons in the TFE log, and
for the FE icons in the TSE log; they are the fix working, not an
error). Everything else is B26 exactly: the queue-drain fence,
depth-48 readahead, and the instruments below, which are proven live
and still waiting for their first flood.

**This card is B26's card re-issued unchanged** — its two tests
never executed (the run died in the load), so this is their first
execution, not a retest.

What the carried-over B26 instruments do:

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
tick. One honest limit: the MAPICON lines do **not** appear in the
gate logs, because the emulator load never reaches the loading
hook's map render at all — proven by B26's gate completing the
same load with the *unguarded* code (had the map render run
there, B26's gate would have died exactly as your hardware did).
So the guard's first true exercise is Test 1's load below: the
load that killed B26 should now sail through, and its log should
carry the MAPICON block for the SE icons. The emulator has still
never reproduced the flood either, so your two runs below are
the verdict that counts — same two runs as B26's card, nothing
new to learn.

## Test 1 — TFE intro (flood site #1, 3-for-3 at this door)

1. Pick **The First Encounter**, New Game → Hatshepsut, let the
   intro watch start.
2. **Skip the camera watch** (the drain should fire, NETRICSA
   stays closed) — then **keep playing for a few minutes**. This
   transition flooded in B23, B24 and B25. If it locks: leave it
   ~10 seconds (the watchdog, the fence-entry poll and the
   timestamps all need a few seconds of tail to narrate), then
   close it, note whether a dump appeared, and send
   `sdmc:/sam3ds/build27.log` (+ dump number or "none").
3. **The wedge A/B, in passing** (sixth card running — one line,
   as agreed): if you reach the intro vista or anywhere with the
   big flat surfaces, photo the top screen; then console
   (bottom-screen KEYS toggle) → `sam_iTexMaxLevel0=1` → photo
   the **same view** again. Wedges change/vanish =
   deepest-level sampling; identical = not.

## Test 2 — TSE early play (flood site #2)

1. Pick **The Second Encounter** at the selector.
2. **New Game → "In the last episode"** and play for a few
   minutes — B24's TSE flooded in plain early play with no
   warning event; B25's and B26's TSE legs never got their run.
   Same freeze protocol if it locks: ~10 s, close, dump number
   or "none", send `sdmc:/sam3ds-tse/build27.log`.
3. Fold-ins, in passing as ever: a **level-list** visit in
   either game (the lazy scan has still never run on hardware);
   if NETRICSA opens in normal play, exit it and watch for the
   green screen; a voluntary START exit from each game keeps
   the class-44 evidence coming.

That's it — TFE intro first, TSE play second, two photos if the
vista cooperates. If either run floods, the log is the test
result this time more than ever: B26 was built so the flood has
to introduce itself, and B27 removes the crash that stopped it
getting the chance. Send it exactly as it lies.
