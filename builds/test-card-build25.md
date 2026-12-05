# SERIOUS SAM — Build 25 test card

**Build 25 (combined TFE+TSE, v1.25.0)** — `sam3ds-BUILD25-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B24).
Log to send back: `build25.log` from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump number
(or a note that none appeared).

What B25 is: B24 proved TSE fixed (New Game → first tick → real
play) and then the **draw flood** (class 78) took both runs anyway
— TFE right after the skip-drain, TSE in early play with no drain
at all. So the flood is this build's whole business, in two parts:

- **The watchdog can now see the flood.** B24's watchdog watched
  a frame counter that the GX-budget resets also increment — so
  during the flood, the resets kept the counter moving while no
  real frame ever completed, and the watchdog stayed silent. B25
  watches an engine-only counter, logs stall episodes **OPEN and
  CLOSE**, carries the last stall in every heartbeat, and dumps a
  **frame-event ring** (the last 48 endframes / budget cycles /
  splits / ring rewinds / fences, timestamped) when an episode
  opens. A frozen run now narrates its own last seconds.
- **The staging ring's rewind fence was waiting on the wrong
  thing — convicted and fixed.** The cross-port audit (the same
  sweep that convicted Jedi Knight's geometry-staging race in its
  own engine) found Sam's version of the class: JK rewrote its
  staging buffer per draw; Sam appends properly and its
  frame-begin rewind is genuinely fenced — but the **mid-frame
  rewind** "synced" by polling the display's vblank counters,
  which prove a screen refresh ticked and say nothing about
  whether the GPU finished fetching the ring bytes that pending
  and in-flight draw commands point at. The rewind could recycle
  staging memory under the GPU exactly like JK's. B25 replaces
  the poll with a real fence: submit everything pending, then
  wait (bounded, 500 ms) for the GX command queue to actually
  drain. A rewind that can't be fenced is logged as **forced**
  (`RINGFENCE TIMEOUT … rewind UNFENCED`) instead of passing
  silently.
- Also: the readahead lookahead goes **12 → 48 items** (B24
  proved the 32 MB byte bracket no longer binds; the item count
  was the constraint). Residency should roughly quadruple inside
  the same bracket — the preload stopwatch reads whether it pays.

**Gate note, plainly:** the emulator gate passed both runs —
TFE loaded to "game on" and TSE reached its first tick — with
the new fence exercised live (every mid-frame rewind fenced,
none forced) and the deeper readahead visibly engaged (48
buffers in flight, ~12 MB resident in the load window vs B24's
~4 MB). The emulator has never reproduced the flood, so your
two runs below are still the verdict that counts.

## Test 1 — TSE early play (flood site #1)

1. Pick **The Second Encounter** at the selector.
2. **New Game → "In the last episode"** and play for a few
   minutes — B24's TSE flooded in early play after first view,
   with no warning event. B25 either plays, or the log narrates
   the flood from inside (watchdog episode + FEVT dump +
   RINGFENCE lines).
3. If it freezes: leave it ~10 seconds (let the watchdog and
   fences print), then close it, note whether a dump appeared,
   and send `sdmc:/sam3ds-tse/build25.log` (+ dump number).
4. Stopwatch if handy: boot → game-on, and the preload stage in
   particular (B24 TSE preload-textures: 87.0 s; B22: 72.0 s —
   the deeper lookahead is aimed at this number).

## Test 2 — TFE intro (flood site #2)

1. Pick **The First Encounter**, New Game → Hatshepsut, let the
   intro watch start.
2. **Skip the camera watch** like the last two builds (the drain
   should fire, NETRICSA stays closed) — then **keep playing for
   a few minutes**. This transition flooded in B23 AND B24. Same
   freeze protocol as Test 1 if it locks: ~10 s, close, dump
   number or "none", send `sdmc:/sam3ds/build25.log`.
3. **The wedge A/B, in passing** (third card running — it rides
   along, it doesn't summon a run): if you reach the intro vista
   or anywhere with the big flat surfaces, photo the top screen;
   then console (bottom-screen KEYS toggle) →
   `sam_iTexMaxLevel0=1` → photo the **same view** again. Wedges
   change/vanish = deepest-level sampling; identical = not.
4. Fold-ins, in passing as ever: a **level-list** visit in either
   game (the lazy scan has still never run on hardware); if
   NETRICSA opens in normal play, exit it and watch for the green
   screen; a voluntary START exit from each game keeps the
   class-44 evidence coming.

That's it — TSE play first, TFE intro second, two photos if the
vista cooperates. If either run floods, the log is the test
result: send it exactly as it lies.
