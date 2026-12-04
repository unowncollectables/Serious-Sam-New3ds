# Serious Sam 3DS — Build 3 test card (THE RENDERER)

**Your turn.** Build 3 is the first build with a real graphics backend —
the citro3d renderer (GAT_CTR) behind the engine's Gfx wrapper. Build 2
proved the engine boots and runs invisibly; this one should be VISIBLE.

Package: `sam3ds-BUILD3-178.cia` (alongside it, `sam3ds-BUILD3-178.3dsx`
if you prefer the Homebrew Launcher). Title CTR-P-SAM4, UniqueId
0x53A04 — installs alongside Builds 0–2, nothing is overwritten.

## Steps (~2 minutes)

1. Install `sam3ds-BUILD3-178.cia` with FBI.
2. **Data folder unchanged** — `sdmc:/sam3ds/data/` stays exactly as
   Build 2 left it (same .gro set, same Scripts/PersistentSymbols.ini).
   Don't touch it; the build upgrades itself to the new renderer in code.
3. Launch **Serious Sam 3DS Build 3** from the HOME menu.
4. Watch the boot. The engine should reach the **main menu — visible
   this time**.
5. Try the D-pad / A button: move the menu selection, open a submenu,
   back out with B/START.
6. Send back:
   - `sdmc:/sam3ds/boot.log`
   - `sdmc:/sam3ds/build3.log`
   - plus a new `crash_dump_*.dmp` from `sdmc:/luma/dumps/arm11/` if it
     crashes.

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

- **Don't open Video options** — same Phase 1 warning as Build 2 (the
  API-switch path in that menu is still hazardous). Everything else in
  the menus is fair game.
- If it crashes, don't retry more than once — one dump + the two logs
  tell me more than five retries.

## What success looks like

Boot markers C0→M12 in boot.log, a "CTR context created" line in
build3.log, and a navigable main menu on screen. Even a wrong-looking
menu (rotated / colour-swapped / upside-down art) is a WIN for this
build — those are all one-line convention fixes, and your answers are
exactly what pins them down.
