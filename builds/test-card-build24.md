# SERIOUS SAM — Build 24 test card

**Build 24 (combined TFE+TSE, v1.24.0)** — `sam3ds-BUILD24-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B23).
Log to send back: `build24.log` from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump number.

What B24 is: B23 fixed what it aimed at (TSE's flavour routing, the
TFE skip-drain) and then died twice in new places. Both deaths are
this build's business:

- **TSE died seconds after game-on** in the session-start code that
  destroys entities the spawn flags exclude. Found and convicted on
  the host: in the combined build, every MP entity class that also
  exists in TFE had a **null deleting-destructor in its vtable** —
  the prefix step that renames MP symbols never renamed the
  destructor *COMDAT group signatures* (they're keyed by a symbol
  that isn't a defined global), so the final link threw the MP
  destructor copies away and bound them to 0. 366 symbols. The
  registration is fixed, a build-time check now fails any build
  where it recurs, and the shipped ELF's census shows **zero** null
  destructor slots. The destroy path also logs every entity it
  destroys by class, and skips (loudly, by name) instead of jumping
  to address 0 if a null ever appears again.
- **TFE hard-locked right after the skip-drain** at the intro's
  camera-watch → gameplay transition: frames stopped completing,
  ≥52 MB staged, the GX queue filled and broke the process. No
  mechanism was convicted on the host, so B24 ships the instruments
  instead of a guess: a frame-completion **watchdog** that names
  the waiting state, the **GX queue depth** in the heartbeat, and
  **PAA step logging** for the seconds after a drain.
- Also: the readahead bracket was stuck at its 2 MB floor in B23
  (it measured the ungrown arena) — it now sizes from grant
  headroom and sat at the **32 MB ceiling** in the gate. And the
  texture-wedge question (class 42) gets its discriminator: a
  **DEEPCHK** deepest-level readback (in the gate: readback matched
  staged on 10/10) plus a maxLevel=0 A/B arm you can flip live.

**Gate note, plainly:** the new TSE New-Game gate (drive to first
tick, one step past game-on) could not be completed in the
emulator — three attempts all lost their emulator window to
cross-crew display contention on this host, none of them in the
build's code. Class 77's pre-hardware proof is the link check +
vtable census above; your run below is its first live verdict.

## Test 1 — TSE New Game first (the class-77 receipt: does it tick?)

1. Pick **The Second Encounter** at the selector.
2. **New Game → "In the last episode"**, and let it run **past
   game-on into actual play** — B23 died seconds after game-on,
   before the first tick. A minute of play is the receipt.
3. Send `sdmc:/sam3ds-tse/build24.log`. What I'm reading for:
   `FILTER destroy` lines naming the destroyed entities, **zero**
   `CLASS77` lines, and the `S5 first-tick` stage line after
   game-on.
4. Stopwatch if handy: boot → game-on (B23 TSE partial: menu at
   ~106 s, load-done at ~444 s — beat or match is good news; the
   bracket change should show in the preload stages).

## Test 2 — TFE intro: skip → does the transition complete?

1. Pick **The First Encounter**, New Game → Hatshepsut, let the
   intro watch start.
2. **Skip the camera watch** (any action button) like last time —
   the drain should fire — and then **keep playing for a couple of
   minutes**. B23 hard-locked right there; B24 either completes
   the transition or the watchdog names what the frame is parked
   on. If it locks again, note roughly how long after the skip,
   and send `sdmc:/sam3ds/build24.log` (+ dump number if it dumps).
3. **The wedge A/B, same vista:** once you're standing in the
   intro vista (or anywhere with the big flat surfaces), take a
   photo of the top screen. Then open the console (bottom-screen
   KEYS toggle), type `sam_iTexMaxLevel0=1`, close it, and take
   the **same view again**. If the flat colour wedges change or
   vanish with the arm on, they're deepest-level sampling; if
   they're identical, they're not. Send both photos.
4. Fold-ins from B23's card (still owed, in passing): visit the
   **level list** once in either game (the lazy scan has never run
   on hardware); if NETRICSA opens in normal play, exit it and
   watch for the green screen (class 75's swallow); a voluntary
   START exit from each game keeps the class-44 evidence coming.

That's it — TSE tick first, TFE transition second, two photos if
the vista cooperates.
