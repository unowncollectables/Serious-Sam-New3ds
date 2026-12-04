# Sam Build 10 — test card

**What this build is:** a fix, aimed at the exact fault Build 9's
probe photographed. Build 9 proved the graphics pipeline works (the
magenta test rectangle drew perfectly, and the textured test
rectangle showed a real texture — the small font atlas, which is why
it looked like a black box with a white fragment). Two independent
code audits then found the bug, and they agree:

**The engine's texture-coordinate matrix was all zeros.** On a PC,
that matrix defaults to "identity" (no change) and the game never
sets it outside terrain rendering — so nothing ever set it here
either, but our renderer started it at all-zeros instead of identity.
The graphics chip's shader divides by that matrix's output, so every
textured draw the engine made got garbage texture coordinates and
sampled nothing — while untextured draws (which never sample) drew
fine. That is the whole green-screen story since the menu first
rendered: background, logo and text are all textured; the one dark
blob that reacted to your D-pad is the one untextured element.

Build 10 initialises that matrix to identity at startup, exactly
like the PC default. It also keeps Build 9's two test rectangles
(the textured one now picks its texture straight from the renderer's
registry, so it runs from the first frame a texture exists) and adds
a log line (TEXMTXLOG) that reads the matrix back from the chip's
library — Build 10's log must show the identity pattern
(1000s on the diagonal) where Build 9's would have shown zeros.

**Install:** `sam3ds-BUILD10-178.cia` via FBI (installs alongside
the earlier builds — new title CTR-P-SAM11). **Data folder
unchanged** (sdmc:/sam3ds/data/ as-is). No file changes needed.

**Run (~2 min):**
1. Launch Build 10. **Don't touch any controls yet.** Watch the
   screen for ~15 seconds: does the main menu come up on its own —
   background, logo, menu items?
2. Then press **DOWN** on the D-pad a couple of times, and A once:
   does the selection visibly move (with the beeps)?
3. HOME → resume → exit (or START/quit as offered).

**Questions (one line each is plenty):**
- (a) Is the **main menu visible** — background art, Serious Sam
  logo, menu items?
- (b) Is the **text legible** (menu items readable, not blocks)?
- (c) Does **DOWN visibly move the selection**? Flicker gone
  entirely?
- (d) The two test rectangles still draw for the first ~120 frames:
  magenta right-of-centre, and a textured one left-of-centre — what
  does the textured one show now (it should be the menu's own
  background texture)?
- (e) Upright or rotated? Colours right, or red/blue swapped?
  Textures right-side up or upside down?

**Send back:** `sdmc:/sam3ds/boot.log` + `sdmc:/sam3ds/build10.log`
+ any new crash dump. Delete nothing.

**Don't open Video options** in the menu (known untested path).

What a healthy log looks like on our side: `SAM3DS B10 TEXMTXLOG`
rows reading as the identity matrix (1000 on the diagonal, 0
elsewhere) for the first 8 matrix uploads, UNIFLOG unchanged,
CLIPLOG still showing `z/w=-1000`, ZERO "upload dropped", ZERO
"bind unresolved".
