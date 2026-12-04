# Sam Build 6 — test card

**What this build is:** the frame-pairing + menu-gate fix. Build 5's
log proved the engine's SwapBuffers never ran (the main window was
never reopened for the new renderer, so every frame ended one frame
late at the next frame's start — the flicker), and that the main
menu only started when you pressed a key (its start gate sits inside
the message pump, and the 3DS queue is empty until you touch a
control). Both are fixed at the source. Diagnosis:
phase2/crash-analysis-build5.md.

**Install:** `sam3ds-BUILD6-178.cia` via FBI (installs alongside the
earlier builds — new title CTR-P-SAM7). **Data folder unchanged**
(sdmc:/sam3ds/data/ as-is). No file changes needed.

**Run (~2 min):**
1. Launch Build 6. **Don't touch any controls yet.** Watch the
   screen for ~15 seconds.
2. Then press **DOWN** on the D-pad a couple of times, and A once.
3. HOME → resume → exit (or START/quit as offered).

**Questions (one line each is plenty):**
- At boot, WITHOUT touching anything: does the main menu come up on
  its own this time?
- Menu background / logo visible? Menu text **legible**, or coloured
  blocks / blank items?
- When you press DOWN now: does the selection move, and is the
  **flicker gone**?
- Upright or rotated? Colours right, or red/blue swapped?
- D-pad/A navigation working? HOME/resume/exit clean?

**Send back:** `sdmc:/sam3ds/boot.log` + `sdmc:/sam3ds/build6.log`
+ any new crash dump. Delete nothing.

**Don't open Video options** in the menu (known untested path).

What a healthy log looks like on our side: a canvas line with two
real handles, "menus started" at boot, `endframe` lines, and ZERO
"stale-frame" lines. If the menu items are blank/coloured blocks
instead of text, that names the remaining texture-upload break —
Build 6's log carries markers that identify exactly where uploads
stop, so report what you see either way.
