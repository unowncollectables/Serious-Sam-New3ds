# Sam Build 8 hardware verdict — Nate + log + photo, Dec 3, 2026

NATE: screen still green, BUT with a small dark smudge in the TOP-LEFT
corner (photo: top screen green, one small dark rectangular artifact
at the upper-left edge, ~20x20 px; bottom screen dark). Follow-up
evidence from Nate: when he changes menu option (navigation beeps
audible), "the thing changes" — the artifact CHANGES with menu
selection. So the smudge is a genuine piece of menu UI being drawn
(selection-responsive), landing in the wrong place.

LOG (build8.log): the promotion-rule condition from the Build 8 pass
is met EXACTLY — CLIPLOG z/w = -1000 for menu vertices, textures
bound (tex=1,3,5,7,9..., alloc=1, texon=1), clip coords varying
sensibly per vertex across the screen, zero stale-frame lines, canvas
handles real, endframes proceeding (120+). CPU-side math is correct;
(almost) nothing renders.

READING: content exists and is state-responsive; it is landing wrong.
Per the rule on record, the prime suspect is the GPU-side uniform
path (CTR_MtxToC3D / what the shader actually receives — the CPU
recomputes clip from its own matrix copy, which cannot see a scramble
between that copy and the shader registers). Build 9 executes the
promotion rule: uniform-path audit (Lane A) + hard-coded identity-MVP
TESTQUAD probe with known texture/flat colour at a known position
(Lane B). One run discriminates: test quad present + menu absent =>
matrix/uniform path; test quad also broken => downstream
(submission/attribute/TEV).
