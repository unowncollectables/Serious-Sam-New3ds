# Serious Sam 3DS — Build 4 test card (THE RENDERER, INSTRUMENTED)

**Your turn.** Build 4 is Build 3's citro3d renderer plus two things:
the fix for Build 3's crash, and instrumentation so no crash can ever
be silent again.

What killed Build 3 (proven from your dump, not guessed): the GPU
command queue filled up and libctru deliberately aborted the process
— and its reason went to a console the CIA throws away, so it died
mute. Build 4 (a) fixes the frame-state desync that let the queue
fill, (b) wraps the menu frame so a throwing frame degrades to the
background instead of killing the process, (c) hardens the texture
upload path, and (d) records markers through the whole first frame
plus captures any abort/assert/exception INTO build4.log with its
reason spelled out. If it still dies, the log will say exactly where
and why.

Package: `sam3ds-BUILD4-178.cia` (alongside it, `sam3ds-BUILD4-178.3dsx`
if you prefer the Homebrew Launcher). Title CTR-P-SAM5, UniqueId
0x53A05, title ID 0x00040000053A0500 — installs alongside Builds 0–3,
nothing is overwritten.

## Steps (~2 minutes)

1. Install `sam3ds-BUILD4-178.cia` with FBI.
2. **Data folder unchanged** — `sdmc:/sam3ds/data/` stays exactly as
   it is (same .gro set, same Scripts/PersistentSymbols.ini). Don't
   touch it; the build upgrades itself to the renderer in code.
3. Launch **Serious Sam 3DS Build 4** from the HOME menu.
4. Watch the boot. The engine should reach the **main menu — visible
   this time**.
5. Try the D-pad / A button: move the menu selection, open a submenu,
   back out with B/START.
6. Send back:
   - `sdmc:/sam3ds/boot.log`
   - `sdmc:/sam3ds/build4.log`
   - plus a new `crash_dump_*.dmp` from `sdmc:/luma/dumps/arm11/` if it
     crashes.
   - Delete nothing.

## What I need your eyes for (the whole point of this build)

1. **Is the main menu visible?** Background image, the Serious Sam
   logo, the menu list — what do you actually see? (If it's a black
   screen, that's data too: tell me black vs. frozen vs. crash.)
2. **Is the text legible?** Can you read the menu items (Single Player,
   Network, Options, ...)? Sharp, blurry, garbled, or missing?
3. **Orientation:** is everything upright — or rotated 90°, or upside
   down? (Two of my coordinate conventions are one-line flips if wrong;
   your answer picks the line.)
4. **Colours:** do they look right? Specifically — does anything look
   red/blue swapped, or washed out / too dark?
5. **Navigation:** does the selection highlight move with the D-pad,
   and does A open a submenu? Do submenus draw correctly too?
6. **Anything else odd:** flicker, garbage tiles, things drawn in the
   wrong place, slow menu, etc.

## Please don't

- **Don't open Video options** — same warning as Builds 2/3 (the
  API-switch path in that menu is still hazardous). Everything else in
  the menus is fair game.
- If it crashes, don't retry more than once — one dump + the two logs
  tell me more than five retries. This time build4.log will contain
  `SAM3DS F1 ...` markers up to the exact call that died, and an
  `SAM3DS ASSERT` / `SAM3DS TERMINATE` line if that's what killed it.

## What success looks like

Boot markers C0→M12 in boot.log, a "CTR context created" line and a
full run of `SAM3DS F1` markers (init-return, dogame, lock, fill,
fillz, menu-in, uploads, draws, menu-out, modeinfo, console, swap,
frame2) in build4.log, and a navigable main menu on screen. Even a
wrong-looking menu (rotated / colour-swapped / upside-down art) is a
WIN for this build — those are all one-line convention fixes, and
your answers are exactly what pins them down.
