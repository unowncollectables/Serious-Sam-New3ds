# Sam Build 9 hardware verdict — Nate's photos + log, Dec 3, 2026
PHOTO 2 IS THE DISCRIMINATOR: the magenta TESTQUAD is VISIBLE (clean
solid rectangle, upper-centre) — untextured submission + identity MVP
+ present at the EndFrame seam all WORK. Below it a black rectangle
holds a white partial shape (an engine element rendering fragmentarily).
Photo 1: plain green field with a dark band at top.
Per the Build 9 outcome map: magenta visible + menu absent => the
engine's per-draw EmitState path is PRIME (TESTQUAD bypasses it with
direct citro3d state; engine draws go through the wrapper's state
emission from GFX_* globals). Log: textured TESTQUAD half was skipped
("no bound texture and name 1 unresolvable" at the seam) — the probe
needs to bind through the backend registry explicitly next time.
Build 10: EmitState audit + forced-flat bisect (pre-agreed follow-on).
