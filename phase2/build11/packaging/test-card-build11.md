# Serious Sam 3DS — Build 11 test card

**Your turn to test.** Install `sam3ds-BUILD11-178.cia` (Serious Sam
3DS Build 11, CTR-P-SAM12 — installs alongside Build 10). Your game
data is already on the card at `sdmc:/sam3ds/data/` — nothing to
copy. The log this build writes is `sdmc:/sam3ds/build11.log` —
please send it back after the run, whatever happens.

Two parts: the menu (with a colour test pattern for the first few
seconds), then — new in this build — a first attempt at loading the
actual first level.

## Part 1 — the menu + the orientation test (camera ready BEFORE you launch)

For roughly the first few seconds after the menu appears, **three
test squares** are drawn in a row across the middle of the screen,
on top of the menu. They vanish on their own. Please photograph them
if you can — one photo of the three squares is the single most
useful shot of this build.

Each square should look **exactly** like this:

- top-left quarter **red**, top-right **green**
- bottom-left quarter **blue**, bottom-right **white**
- a black **arrow pointing RIGHT** across the top half
- a black letter **F standing upright** in the bottom half

All three squares should be identical. If any square's arrow points
left, or the F is upside down / backwards, or the colours sit in the
wrong corners — that's the answer we need, and *which* square (left,
middle, right) is wrong matters. Photo tells us.

Then, the menu itself:

1. Is the SERIOUS SAM logo **readable now** (not backwards)?
2. Is the menu text readable? Can you move the selection with the
   D-pad and hear it respond, like before?

## Part 2 — NEW GAME: first level load attempt

From the menu: **NEW GAME → Tourist** (difficulty choice doesn't
matter, Tourist is fine). Expect a long load — this is the first
time the world renderer has ever run on the 3DS build. Three
outcomes are all useful:

- **The temple courtyard appears** — best case. Photo 1: the view
  you spawn with (walls textured, or flat colour?). Photo 2: turn
  180° and photo again. Watch for: see-through walls, inside-out
  geometry, garbage/spiky triangles. Walk a few steps if it feels
  stable.
- **It hangs on the loading screen** — give it a full minute, then
  HOME out. The log will say exactly which stage it reached.
- **It crashes or dumps you back to the menu with an error** —
  also fine, the log brackets name the failing stage.

## Rules for this run

- **Do NOT open Video options** — that path is still unaudited and
  can wedge the build.
- **Do NOT quicksave.**
- HOME button should exit cleanly at any point — if it doesn't,
  note where it stuck.

## What the log should contain (Ghost checks these)

- `ORIENT tex=.. crc=5bce0915` and `ORIENT stg` corners identical
  to `ORIENT src` (the upload fix, proven in numbers)
- `LOAD begin world=..` → `LOAD brushes done` → `LOAD state done`
  if the level loads; `LOAD FAILED` + the reason if it doesn't
- `WORLDCLIP` lines with z/w between -1000 and 0 once the world
  renders
