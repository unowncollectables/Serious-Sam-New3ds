# SERIOUS SAM — Build 21 test card

**Your turn.** Install `sam3ds-BUILD21-178.cia` (installs over
Build 20 — same title). No zip, no file shuffling: nothing on the
SD card changes this build; both data roots stay exactly as they
are.

Build 21 is the PROGRESS build: the load pipeline now works on
cores 1 and 2 as well as core 0 (they were idle in every build so
far), plus the loading-presentation fixes from your Build 20 run,
plus NETRICSA round 3. One run, two games, stopwatch optional —
the log carries the timers either way.

## Part 1 — TSE FIRST (it still has zero hardware contact)

1. Boot the game. At the selector, pick **THE SECOND ENCOUNTER**.
   - In passing: after you pick, the bottom screen should show a
     "STARTING" card with a bar — no more dead black gap while
     the game loads. (Photo welcome.)
2. Let it reach the TSE menu. Note roughly how long the
   pick→menu leg took (Build 20's TFE leg was ~54 s with no
   indicator at all).
3. Start **"In the last episode…"** (New Game) and let a level
   load all the way in.
   - During the load, check the bottom screen: stage in plain
     words, a percentage, and counts (FILES n/n, then ENTITIES
     n/n). The top screen should show only the game's own
     loading art — no log text anywhere.
   - If the load offers a level list at any point, that's the
     first-ever exercise of the level scan on your Warped-mod
     root — just let it happen.
4. In-world: take one photo of what the world looks like
   (the flat-colour question from Builds 18–20 is still open —
   any in-world photo answers it in passing).

## Part 2 — TFE + the stopwatch (in passing)

1. Quit to the selector (or reboot) and pick **THE FIRST
   ENCOUNTER** → New Game → Hatshepsut, like Build 20.
2. Build 20's numbers to beat (same level, from its log):
   - preload-textures **103.5 s** (Build 19: 73.4 s)
   - state-preload **65.0 s**
   - boot → in-game **475 s total**
   The log times it precisely; your stopwatch is just a sanity
   check if you feel like it.
3. **NETRICSA, scripted open (the Build 19/20 trap):** when the
   intro camera watch starts, let it run — don't skip. The level
   intro opens NETRICSA by script. Once it's up:
   - Press **B** — it should exit. (Fallbacks if it doesn't:
     START, then X.)
   - This is the exit that failed in both B19 and B20; B21 polls
     the buttons directly inside the computer's own rendering,
     off the message layer entirely.
4. **NETRICSA, skipped intro:** restart the level (or next
   level) and this time **skip the intro camera watch** with the
   pad. The computer should now NOT open at all afterwards —
   skipping the watch skips the whole intro.
5. Controls checks from the Build 20 card stay as they are
   (Use on SELECT, NETRICSA entry by X still works in the field,
   etc.) — in passing only.

## Send back

- `sam3ds-tse/build21.log` (TSE's first hardware log ever)
- `sam3ds/build21.log`
- `sam3ds/boot.log`
- Any photos you took (selector card, bottom load screen,
  in-world).

If anything hangs or crashes, the logs + a photo of where it
stopped are enough — don't re-run it.
