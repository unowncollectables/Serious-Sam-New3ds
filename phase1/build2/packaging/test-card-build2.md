# TEST CARD — Serious Sam 3DS, Build 2 (the argv fix + boot markers)

**Your turn, Nate.** One CIA, ~2 minutes. Build 2 is Build 1 plus the
fix for the crash you hit twice — the cause is no longer a guess: the
crash dumps were symbolicated against the engine binary, and Build 1
died on its very first line of `main()`, dereferencing the argument
vector that a CIA launch doesn't provide (full write-up:
`phase1/symbolication-build1.md` in the repo). Build 2 also writes
boot markers as it starts up, so even if something else dies, we'll
know exactly which startup segment it died in.

## Setup

- Install **sam3ds-BUILD2-178.cia** with FBI. It installs ALONGSIDE
  Build 1 (new title: "Serious Sam 3DS Build 2", CTR-P-SAM3) — nothing
  is overwritten.
- **Data folder: UNCHANGED.** Same `sdmc:/sam3ds/data/` with your TFE
  .gro set and `Scripts/PersistentSymbols.ini` where you left them.
  (Build 2 no longer depends on the ini for a safe boot — it's
  belt-and-braces now — but leave it in place.)
- A `.3dsx` variant (sam3ds-BUILD2-178.3dsx) is in the same folder if
  you prefer the Homebrew Launcher; the CIA is the primary ask.

## Run

1. **Launch "Serious Sam 3DS Build 2" from the HOME menu.** Note: does
   the console bounce/reboot on the way in? ("bounced" / "straight in")
2. **Screen stays dark — that is expected** (null graphics backend;
   the menu logic runs headless). Let it sit ~30 s.
3. **Press HOME.** Does the HOME menu come up normally?
4. Wait ~10 s, **reopen the game** (resume). Still alive?
5. **Press START** (or HOME → close). Clean exit back to HOME?
6. If it crashes at any point: note roughly when, keep the new crash
   dump, and **delete nothing** — the logs are the diagnosis.

## Send back

- `sdmc:/sam3ds/boot.log` — NEW in Build 2: one `MARK ...` line per
  startup segment (C0-ctor → M1-main → … → M12-gfxinit). The last
  marker present brackets where it got to.
- `sdmc:/sam3ds/build2.log` — the engine log (banner line 1 reads
  "Serious Sam 3DS Build 2").
- Any new `crash_dump_*.dmp`, if it died.
- One line: bounce? / HOME ok? / resume ok? / clean exit?

## One cheap check while you're in the file browser

Look inside `sdmc:/sam3ds/data/` for a stray **build1.log**. If one's
sitting there, Build 1's log was landing in the wrong folder all
along — tell me either way ("found" / "not there").

## What success looks like

boot.log runs to M12-gfxinit, build2.log carries the engine startup
past the banner, and the game sits at the (invisible) menu until you
exit it. If it still dies, the marker trail + dump will name the
segment — that's a good outcome too, just a different one.
