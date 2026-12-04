# Sam Build 8 — test card

**What this build is:** the "stable green" fix. Build 7 proved the
pairing and texture fixes on hardware — flicker gone, frames
presenting cleanly, menu audible — but the screen stayed solid green.
The inquest (two parallel lanes, phase2/crash-analysis-build7.md)
found the last fault, and it was a single sign error:

**Every picture was being thrown away by the graphics chip.** Our
renderer converts the engine's coordinates into the 3DS chip's
format, and the depth part of that conversion had its sign flipped:
every menu vertex landed *outside* the range the chip will draw, so
the chip discarded every triangle of every frame — while the green
background fill, which bypasses that check, showed perfectly. That's
why the logs were flawless and the screen was green. The conversion
is corrected (near geometry now lands exactly on the chip's near
boundary, where the engine intends it), and a new log line (CLIPLOG)
records the converted coordinates of the first 32 draws so we can
verify the fix from the log itself. One more tidy-up: a safety check
that could interrupt a texture upload halfway through has been
removed — the upload path was proven innocent, and the interruption
was pure risk.

**Install:** `sam3ds-BUILD8-178.cia` via FBI (installs alongside the
earlier builds — new title CTR-P-SAM9). **Data folder unchanged**
(sdmc:/sam3ds/data/ as-is). No file changes needed.

**Run (~2 min):**
1. Launch Build 8. **Don't touch any controls yet.** Watch the
   screen for ~15 seconds.
2. Then press **DOWN** on the D-pad a couple of times, and A once.
3. HOME → resume → exit (or START/quit as offered).

**Questions (one line each is plenty):**
- At boot, WITHOUT touching anything: does the main menu come up on
  its own — background, logo, menu items?
- Menu text **legible**, or coloured blocks / blank items?
- When you press DOWN: does the selection visibly move (with the
  beeps)?
- Upright or rotated? Colours right, or red/blue swapped? Textures
  right-side up or upside down?
- HOME/resume/exit clean?

**Send back:** `sdmc:/sam3ds/boot.log` + `sdmc:/sam3ds/build8.log`
+ any new crash dump. Delete nothing.

**Don't open Video options** in the menu (known untested path).

What a healthy log looks like on our side: `CLIPLOG` lines with
`z/w=-1000` (the corrected depth coordinate — Build 7's arithmetic
gave +1000, outside the drawable range), ZERO "upload dropped", ZERO
"bind unresolved", ZERO "stale-frame", and no "gx-budget reset at
upload-level" (that check no longer exists).
