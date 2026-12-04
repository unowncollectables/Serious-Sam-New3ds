# Sam Build 9 — test card

**What this build is:** a probe, not a fix. Build 8 proved (from its
own log) that our renderer's coordinate maths is correct — every menu
vertex converts to exactly the right place — yet the screen is still
the green background fill plus one small dark blob top-left. So this
build asks the graphics chip one direct question, bypassing all of
the engine's own drawing:

For the first ~2 seconds of frames, after the engine has drawn
whatever it draws, the build draws **two extra rectangles whose
position is hard-coded directly in the chip's own coordinate
system** — no engine matrices, no engine state:

- a **bright MAGENTA (pink-purple) rectangle, right of centre**,
  untextured, and
- a **textured rectangle, left of centre**, showing whatever texture
  the menu had bound (menu art if textures work, garbage if they
  don't).

Where those rectangles land — or whether they appear at all — splits
the remaining suspects cleanly (uniform upload vs. draw submission
vs. screen-mapping vs. texture data). The build also logs the exact
matrix values the chip's library is holding (UNIFLOG) so we can
compare them 1:1 against the CPU-side values Build 8 logged.

**Install:** `sam3ds-BUILD9-178.cia` via FBI (installs alongside the
earlier builds — new title CTR-P-SAM10). **Data folder unchanged**
(sdmc:/sam3ds/data/ as-is). No file changes needed.

**Run (~2 min):**
1. Launch Build 9. **Don't touch any controls yet.** Watch the
   screen for ~15 seconds — the two probe rectangles only draw
   during the first ~120 frames, so look early and keep watching:
   do they stay, flicker, or vanish?
2. Then press **DOWN** on the D-pad a couple of times, and A once.
3. HOME → resume → exit (or START/quit as offered).

**Questions (one line each is plenty):**
- (a) Is there a **MAGENTA rectangle right-of-centre**? (bright
  pink-purple, solid)
- (b) Is there a **TEXTURED rectangle left-of-centre**? If yes,
  what does it show — recognisable menu art, or garbage/blocks?
- (c) The usual menu questions: does the main menu itself come up
  (background, logo, items)? Text legible? Does DOWN visibly move
  the selection (with the beeps)? Upright or rotated? Colours right?
- (d) Is the small dark **top-left artifact still there**? Does it
  still react when you press DOWN?

**Send back:** `sdmc:/sam3ds/boot.log` + `sdmc:/sam3ds/build9.log`
+ any new crash dump. Delete nothing.

**Don't open Video options** in the menu (known untested path).

What a healthy log looks like on our side: `SAM3DS B9 TESTQUAD drawn`
lines for the first 10 frames, `SAM3DS B9 UNIFLOG` rows for the first
8 matrix uploads (identity menu matrices should read as clean
0 / ±1000 milli values), CLIPLOG still showing `z/w=-1000`, ZERO
"upload dropped", ZERO "bind unresolved".
