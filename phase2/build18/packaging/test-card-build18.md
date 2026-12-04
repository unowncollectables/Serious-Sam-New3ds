# Sam Build 18 — test card

**Build 18 = the fix for the crash that ended Build 17's
run, plus the instrumentation that settles the lavender
question** (patch 24; conviction:
phase2/crash-analysis-build17.md). CIA:
`sam3ds-BUILD18-178.cia` — CTR-P-SAM19, title
0x00040000053A1300. Installs ALONGSIDE Build 17; **copy
nothing new** — the data folder is unchanged
(`sdmc:/sam3ds/data/`, including the `Levels` folder and
the `Controls/Controls0.ctl` preset from before, which
stays exactly as it is).

## Why this build exists

Your Build 17 run was the port's best ever — clean load,
zero guard interventions, ~6,500 frames of actual play —
and then it died at ~frame 7,500. The crash dump convicted
it precisely: not a CPU fault, not the staging ring. The
citro3d **command buffer filled to within 2 words of its
end** and libctru's panic guard pulled the plug mid-draw.
The port's GX budget (built after Builds 3/4) counts GX
queue submissions — but draws never book a submission, so
a burst of several hundred world draws filled the one
buffer nobody was measuring while every gauge read
normal. Build 18 budgets the right resource: the budget
check now watches the command buffer's own fill level
and, at 75% full, splits/submits the accumulated command
list mid-frame (`C3D_FrameSplit`) so the buffer can never
fill. The buffer is also 4× bigger — headroom only; the
split is the fix. Draws are now booked too, and the
heartbeat line carries `draws=`, `cmdbuf=used/total` and
`splits=`, so a flood shows up in the log long before it
could kill anything.

Build 18 also carries the one instrumentation line that
can settle the lavender-texture question from a log: the
first 8 world draws now print their UVs, texture-matrix
row, and the bound texture's actual uploaded texel
colours (read back at upload time). Build 17's log was
structurally blind to world-texture content; this one
isn't.

## The test

1. Install `sam3ds-BUILD18-178.cia` (FBI), launch it.
2. Single Player → New Game → Tourist → Hatshepsut.
3. **When the game comes on, take ONE PHOTO of the top
   screen before you move.** This is the money shot — the
   lavender-settling evidence. Sandstone-coloured world =
   the purple was an Azahar artifact. Lavender facets +
   black text bars = a real port bug, and this build's
   log will say which kind.
4. Then play PAST the old death point: Build 17 died
   ~6,300 frames into the session, so give it **several
   minutes** — walk around, turn, look up/down, wander
   into new views (the fatal burst was a draw-dense view
   change). The more scenery changes, the better the
   test.
5. While playing, actually try the controls — Circle Pad
   to move, C-Stick to look, the button bindings. The
   Build 17 log could not verdict the Controls0.ctl
   preset at all (the engine logs nothing about input);
   your hands are the only verdict it can get. Note
   anything that feels wrong or unbound.
6. Send back `sdmc:/sam3ds/build18.log`, the photo, and
   a crash dump if one appears.

**Standing warnings: don't open Video options; don't
quicksave.**

## What the log will show

- The Build 17 proof lines, rebranded: `SAM3DS B18
  LAYOUT …`, state done with FREEGUARD v5 counts
  insane=0, the S0–S6 stage ladder, `WORLDCLIP armed`.
- WORLDCLIP lines now end with `uv0=(…) texmtx3=(…)
  src00=(r,g,b) srcCC=(r,g,b)` — the texture verdict
  data.
- Heartbeats every 300 frames:
  `SAM3DS HB frame=… gxsub=… rebegins=… draws=…
  cmdbuf=used/total splits=…`. Healthy = cmdbuf bounded
  well under total, splits climbing during heavy views
  instead of a BREAK. Passing frame 7,500 — and keep
  going — is the fix's hardware proof.
