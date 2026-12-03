# TEST CARD — Serious Sam 3DS, Build 1 (Phase 1: the engine boots)

Your turn, Nate. One CIA, ~2 minutes. This is the real Serious Engine,
cross-compiled for the New 3DS on the 178 MB profile Build 0 proved out,
booting with the null (GAT_NONE) graphics backend — so the goal is **the
menu**, not gameplay graphics yet. What the screens show may be minimal;
the log is the real scoreboard for this build.

Setup: install `sam3ds-BUILD1-178.cia` with FBI, and make sure your
**TFE `.gro` set** (1_00c, 1_00_music, 1_04_patch, 1_00c_scripts,
1_00c_Logo) plus `Scripts/PersistentSymbols.ini` are in
`sdmc:/sam3ds/data/` — Ghost supplies the folder ready-made; see
`sd-layout-build1.md`. (Build 0's little `SE1_10b.gro` alone is *not*
enough for this build — the engine needs the real game data to reach
the menu.)

## Run it

1. **Launch "Serious Sam 3DS" (Build 1) from the HOME menu.** Note: does
   the console bounce/reboot on the way in? (One line: "bounced" or
   "straight in" — straight in is expected; the 178 profile did not bounce
   on Build 0.)
2. **Watch the boot for ~30 seconds.** Did anything appear on screen —
   a menu, text, a logo, anything at all? One line on what you saw, even
   if it's "black screen the whole time". With the null GFX backend a
   dark or plain screen is *not* automatically a failure — the log says
   how far the engine actually got.
3. **Sit on it for 30 seconds.** No touching. Does it stay alive (no
   freeze-frame judder change, no crash back to HOME)?
4. **Press HOME.** Does the HOME menu come up normally?
5. Wait ~10 seconds on the HOME menu, then **reopen the game** (resume).
   Does it come back?
6. **Exit:** if there's a menu on screen, use its Quit/Exit option. If the
   screen is dark/blank, just close it from the HOME menu (X / Close).
   Either way: did it close cleanly back to HOME? (yes/no)

## If it crashes

- **Don't retry, don't delete anything.** The log flushes per segment as
  the engine boots, so whatever got written before the crash is exactly
  what Ghost needs.
- If the console hangs hard: hold power, note which step you were on
  (boot / sitting / HOME / resume / exit).
- Send back whatever `sdmc:/sam3ds/build1.log` exists — a short log that
  stops mid-boot is a *good* result for diagnosing; it is not a failed test.

## Then send back

- The file `sdmc:/sam3ds/build1.log`.
- One line covering: launch bounce? / anything on screen? / survived the
  30 s sit? / HOME ok? / resume ok? / clean exit?

## What the log must show (Ghost checks these)

- Line 1: `Serious Sam 3DS Build 1` (the build banner the engine prints
  at log open — house style).
- Engine initialisation milestones in order (Serious Engine init, sound
  init or its graceful no-device fallback, display mode set with the
  null/GAT_NONE backend), ending at the **menu** state — the engine
  sitting in its main menu loop (or the last milestone before a stall,
  which pinpoints the wall).
- No `FatalError` line. If there is one, its text *is* the diagnosis —
  send the log as-is.
- A clean-shutdown trail if the exit path got that far.

## What this decides

- **Menu reached + clean HOME/resume/exit** → Phase 1's boot goal is met;
  the engine lives on real hardware and the next work is real graphics.
- **Boot stalls at a repeatable milestone** → that milestone is the next
  fix target; the segmented log names it.
- **Won't launch at all / instant crash with no log** → tell Ghost; that's
  a packaging or memory-profile problem on Ghost's side (the same RSF
  family Build 0 proved, so this is not the expected branch).
