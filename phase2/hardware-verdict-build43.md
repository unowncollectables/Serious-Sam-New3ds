# Build 43 — HARDWARE VERDICT (Dec 8, 2026)

**Inputs:** `build43.log` (3,640 lines), `build43-witness.log` (3,116 lines), `boot.log`, Nate's video IMG_5867 (reviewed as 6 stills).

## Headline: first frames since B36, and a TEXTURED world on the real GPU

- **The first-frame park is gone.** Zero `FIRSTBEGIN` / `B42 HEAL` lines. `INITSPAN first CTR_BeginFrame returned inframe=1`, then the menu, then the load. B43's conviction of the RAW_COPY probe holds (falsifier G1 did not fire).
- **Hatshepsut loaded and ran:** `LOAD state done / game on`, **3,321 engine frames**, 78,732 draws, ~30 fps (`meaneng=29-31ms`).
- **Video (Nate's eyes):** the intro flyover shows sky, clouds and sun, rock and sand textures, and the temple gate, all textured. The B38 TSFIX fix finally reached a screen. The pre-B38 video (IMG_5842) showed flat pastel slabs.
- **Bottom screen:** text renders as garbled blocks in-game (title, status, pill). This is the same "bottom text tiles" signature the Azahar gate showed, so it is a real defect, not an emulator artefact.

## The new wall: an in-game freeze at the intro-to-gameplay handoff

- At t=245.7 s the player skipped the intro camera (`SKIP camera watch ended`). About 10 s later the engine froze inside a frame begin (`wp=BEGINFRAME_IN`, `engwp=FRAME_BEGIN`) and stayed there for 219 s until the session ended.
- `gxpend=3/32`, `lsub=disp`: a whole frame-end batch (command list + 2 display transfers) never completed. Vblanks advanced throughout (event thread alive).
- The last frame before the freeze staged far more than any other: ringoff **897,200** (normal is 25–150 K), and staged total jumped about 10 MB in one frame.
- Right before: `bottom-UI frame-open timed out` (the queue was already busy).

## Memory receipt (B43 item 4)

- `B43 MEM heap=98304KB linear=73812KB` under the CIA. The **linear heap was exhausted during the level load** (`MEMFAIL linfree=98KB`, 113 `C3D_TexInit` failures, small textures mostly).
- App heap high-water was only **~31 MB** (`heap_hw=31396816`) of 96 MB.
- Falsifier M1 (the gate memory-mode theory) is moot for hardware: the CIA itself runs out of linear, because libctru's auto split parks 65 MB of unused app heap.

## What B44 changes (patch 51)

1. `__ctru_heap_size = 64 MiB` (strong override in SeriousSam.cpp). Linear grows from ~72 MB to ~104 MB. The app heap keeps 2× its measured peak.
2. A read-only queue census (`W44CENSUS` / `W44SLOT`) at the first ≥2 s engine stall, naming the three stuck entries and the cursor state. With `cur==num` and entry[last] of type 1, the GPU hung on the command list; otherwise completions were lost.
