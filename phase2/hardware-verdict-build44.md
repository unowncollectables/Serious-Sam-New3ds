# Build 44 — HARDWARE VERDICT (Dec 8, 2026)

Inputs: `build44.log` (3,605 lines), `build44-witness.log`, `boot.log`. Nate: "the textures seem to explode a bit farther into the cutscene now".

## What B44 fixed
- **Memory:** `B43 MEM heap=65536KB linear=106576KB linfree=94425KB`. **Zero MEMFAIL** (B43 had 113). Heap high-water 28 MB of 64.
- **GPU vertex window:** `VTXWIN linear=20000000-26814000 ring=20314800-20b14800 ring_ok=1 linear_ok=1`. The whole linear heap sits inside the window.
- **Further, faster:** 9,630 frames (B43: 3,321). Intro ran at 10–14 ms per engine frame (B43: ~30 ms).
- **Font:** no `FONTHEAL` line, so the atlas memory was never overwritten. If the text is still blocks, the draw state is the cause, not the data.

## What killed it
- At t=333.9 s the intro reached its next step (PAA #3, chain 3). Over the next ~30 s, vertex staging per frame grew from ~70 KB to **8–14 MB**. Draws per frame went from ~40 to **~450**. The 8 MB ring rewound every frame (RINGFENCE #1–#8, each bounded sync succeeded).
- Then the same wedge as B43: `BEGINFRAME_IN`, `gxpend=3/32`, `lsub=disp`, vblanks alive.
- The W44 census was spent on a load dwell with an empty queue (`cur=num=last=9`), so it said nothing about the freeze.

## Reading
- The wrapper copied **every** vertex of the bound array for every indexed draw. The model renderer draws a model surface by surface from one array, so N surfaces cost N whole copies. That multiplies with every model in view, which matches the growth. It does not by itself explain the visual "explosion".
- The explosion means vertices land in the wrong place. The candidates the wrapper can see are indices past the array end (the GPU then fetches whatever follows in the ring) and NaN/huge positions. Both are also the classic inputs that wedge the PICA. B45 checks both on every draw.
