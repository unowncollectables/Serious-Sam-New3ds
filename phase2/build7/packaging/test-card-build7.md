# Sam Build 7 — test card

**What this build is:** the "make the menu VISIBLE" fix. Build 6's
log proved the menu was alive (you heard the beeps) but invisible for
two separate reasons, both now fixed at the root
(phase2/crash-analysis-build6.md):

1. **Textures never loaded.** Every menu texture is loaded before
   the renderer starts, and the engine's texture loader *skips the
   pixel data* when no graphics driver exists yet — on this port the
   driver starts late, so every texture arrived empty and every
   upload was dropped. Textures now always load their pixels.
   (A second break in the same chain — deleted helper textures
   leaving stale handles behind — is fixed too.)
2. **Three pictures per frame.** The menu unlocks/relocks the screen
   twice per frame as part of its normal drawing; our renderer
   treated each relock as a new frame and showed each half-finished
   picture immediately — green fill, menu, and text flashing in
   rotation. That was the fast green flicker. A relock now just keeps
   drawing into the same frame; only the finished frame is shown.

**Install:** `sam3ds-BUILD7-178.cia` via FBI (installs alongside the
earlier builds — new title CTR-P-SAM8). **Data folder unchanged**
(sdmc:/sam3ds/data/ as-is). No file changes needed.

**Run (~2 min):**
1. Launch Build 7. **Don't touch any controls yet.** Watch the
   screen for ~15 seconds.
2. Then press **DOWN** on the D-pad a couple of times, and A once.
3. HOME → resume → exit (or START/quit as offered).

**Questions (one line each is plenty):**
- At boot, WITHOUT touching anything: does the main menu come up on
  its own?
- Is it **stable** this time — flicker gone?
- Menu background / logo visible? Menu text **legible**, or coloured
  blocks / blank items?
- When you press DOWN: does the selection visibly move (with the
  beeps you heard last time)?
- Upright or rotated? Colours right, or red/blue swapped?
- HOME/resume/exit clean?

**Send back:** `sdmc:/sam3ds/boot.log` + `sdmc:/sam3ds/build7.log`
+ any new crash dump. Delete nothing.

**Don't open Video options** in the menu (known untested path).

What a healthy log looks like on our side: `F1 upload` lines during
menu start (textures actually uploading), "menus started" at boot,
`endframe` lines with heartbeat `rebegins` counting up — and ZERO
"upload dropped", ZERO "bind unresolved", ZERO "stale-frame" lines.
