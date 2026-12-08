# SERIOUS SAM — Build 28 test card

**Build 28 (combined TFE+TSE, v1.28.0)** — `sam3ds-BUILD28-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B27).
Log to send back: **`build28.log`** — the log now names itself
after its own build (see below), from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump
number (or a note that none appeared).

What B28 is: **Build 27, whole** (the class-79 map-icon guard,
the fence, depth-48 readahead, every B26 instrument) plus three
things aimed at the flood and at your "crazyy slow" read:

- **The flood has to narrate itself now.** Twice running, the
  watchdog's one-shot episode report never reached the log —
  the diagnosis (from the source, in patch 35) is that a single
  emission 2 s into a stall can land in the log's final
  unflushed seconds and nothing ever tries again. B28 adds a
  **repeating stall snapshot**: every second while no frame
  completes, the log gets the stall's age and the full render
  sub-state split (which phase is open, how long, how often
  each has run) — from the budget path *and* from the fence
  entry, whichever is executing. The budget-reset lines also
  carry the live stall age now, so any fragment of a flood
  tail says how old the stall was. If it floods, the parked
  state finally gets named — that's the WALK suspect's trial.
- **The log stamps its own build.** Line 1 of `build28.log`
  reads `Serious Sam 3DS Build 28`, the boot banner matches,
  and the number is compiled from the same single definition
  the CIA's version is stamped from — no more attribution by
  filename (B27's run arriving as `build26.log` is what this
  closes).
- **Phase pricing.** Every ~300 completed frames the
  heartbeat gains a `PHASE` line: how the frame's CPU time
  split across tick / view / scene / walk / shadow / mirror /
  swap, plus the mean frame time. Your "running off cpu and
  1 core" read is confirmed from the source, by the way —
  during play everything runs on the one main thread (cores
  1–2 only serve the load windows and are gone by game-on);
  the PHASE lines price *which* phase eats the frame, so the
  biggest one is the one that moves first.

**Gate note:** both flavours passed the emulator gate on
this binary — TFE through its own menus to game-on (log
line 1 reads `Serious Sam 3DS Build 28`, so the stamp is
proven end-to-end), TSE to first tick with the flavour
routing clean. No stall occurred in the emulator, so the
new stall snapshot stayed silent there — its first real
exercise is your run, below.

## Test 1 — TFE: intro run + the NETRICSA map exercise

1. Pick **The First Encounter**, New Game → Hatshepsut, let
   the intro watch start. **Skip the camera watch** (the drain
   should fire, NETRICSA stays closed) — then **keep playing
   for a few minutes**. This transition has flooded four
   builds running. If it locks: leave it ~15 seconds this
   time (the new snapshot repeats every second — a longer
   tail is more snapshots, and more is better), then close
   it, note whether a dump appeared, and send
   `sdmc:/sam3ds/build28.log` (+ dump number or "none").
2. **The class-79 exercise (new, deterministic):** at any
   point in play — right after game-on is fine — **open
   NETRICSA yourself and view the map page**. Rendering the
   map loads *both* encounters' icon sets on any build; on
   this guarded build the absent SE icons should be skipped
   and logged: expect a `SAM3DS B27 MAPICON missing …` block
   in the log (the guard's string kept its B27 tag). That
   block is the receipt that closes class 79 — it no longer
   depends on the load happening to render the map. Close
   NETRICSA with the polled exit as usual.
3. **A minute of free play after game-on is data** — the
   PHASE summary needs completed frames, so a minute of
   just playing (anywhere, doing anything) prices the
   slowness by phase. No special route needed.
4. **The wedge A/B, in passing** (one line, as ever): if
   you reach the intro vista or anywhere with the big flat
   surfaces, photo the top screen; then console
   (bottom-screen KEYS toggle) → `sam_iTexMaxLevel0=1` →
   photo the **same view** again.

## Test 2 — TSE early play (promoted: door #2's first run)

1. Pick **The Second Encounter** at the selector.
2. **New Game → "In the last episode"** and play for a few
   minutes. TSE has never actually gotten its flood run —
   three batches arrived TFE-only — and a park entered from
   plain early play, with no intro anywhere near it, finishes
   separating the flood from the sequence's neighbourhood
   for good (the TFE chain is already fully narrated and
   acquitted). The manual NETRICSA map exercise from Test 1
   works here too, mirrored: the absent set is the FE icons,
   and the MAPICON block is the same receipt. A minute of
   free play prices TSE's phases the same way.
3. Same freeze protocol if it locks: ~15 s, close, dump
   number or "none", send `sdmc:/sam3ds-tse/build28.log`.
4. Fold-ins, in passing as ever: a **level-list** visit in
   either game (the lazy scan has still never run on
   hardware); a voluntary START exit from each game keeps
   the class-44 evidence coming.

That's it — TFE with the map exercise first, TSE second.
If either run floods, this log is the first one that cannot
stay silent about it: the snapshot repeats every second
until you close the process, so send it exactly as it lies.
