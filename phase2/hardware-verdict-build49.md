# Build 49 — HARDWARE VERDICT (Dec 9, 2026)

Inputs: `build49.log` (4,132 lines), `build49-witness.log` (7,508 lines), `boot.log`. Nate: "still having trouble getting to the next level and the stylus aiming n such needs work it feels delayed and such atm . and still better frame time and loading".

## What B49 settled
- **Level end works.** Level 1 ended, the stats screen closed, and `LOAD begin world=Levels/02_SandCanyon.wld` followed. The B48 `WM_NULL`/`WM_CLOSE` fix holds.
- **Aim styles cycle.** `B49 AIMSTYLE 2`, `0`, `1` in the log: SELECT reaches all three.
- **Zip refill fix.** `INFLATESPLIT refill_ms` at level-1 `state-done`: 24,234 (B47: 45,513). Decode is 4,692.
- **FPSCR:** `boot=03000000`. The kernel already runs VFP in RunFast, so B48's FPSCR change did nothing.

## Level 2: the brush load slows down until it stops (same as B45)
- Textures preloaded fine (`preload-textures dt=8731`, 39/39 items). Then the brush stage (`loading_brushes`) began.
- Witness load bar (‰) against time from the start of the brush stage: 69 → 294 in 3 s, 427 at 22 s, 711 at 32 s, 764 at 44 s, 818 at 85 s, 871 at 334 s, 898 at 451 s. No further progress for the remaining ~6 minutes; engine frames stopped at 8,768.
- Level 1's brush stage ran 0 → 955 in ~27 s at a steady rate. Level 2 starts at that rate and keeps slowing. B45 showed the same curve and stopped at 786.
- It is not I/O: the world file is slurped into memory at open, so brush reads are `memcpy`. It is not the GPU: `fbtimo` stays at 836 throughout.
- The level-2 load runs on the heap level 1 left behind: `mallinfo free=18236856` (18 MB in free fragments) at the readahead bracket. newlib's malloc (dlmalloc 2.6.x) keeps free chunks of 512 bytes and up in size-sorted bins that every malloc and free walks, so its cost grows with fragmentation. A brush load is hundreds of thousands of small allocations. **Most likely cause: allocator degradation.** Not proven: the log has no per-brush timing. B50 adds it.

## Level 1 load: where the 125 s goes
load-begin → state-done = 125.0 s:
- textures 12.4 s
- brushes 29.5 s
- state-preload 16.3 s
- entities 4.0 s
- **pass2-read 56.9 s** (entity properties for 1,585 entities)
- precache 5.0 s

The heap guards cost 7.2 s of it (`guard_ms=7153`, of which `texuntag_ms=6551`: a 4,096-entry scan on every free).

## Stylus: why it feels delayed
`CControls::CreateAction` (B48) cleared the stylus drag only on the real per-tick action. The per-frame prescan call also adds its rotation into `m_aLocalRotation`, so every prescan frame added the whole uncleared drag again. The result was overshoot, then a snap back at the 20 Hz tick. Also, sharp turning (`PSF_SHARPTURNING`, the engine's prescan view) may be off in profiles that came from PC data.

## FPS (B48 RSPLIT, in game, ms/frame)
- all 31–56: vis 15–21, of which **init 12.5–15** (the viewer's sector plus the entities in it), portals 0.6–3.8, scan 1–2.5.
- models 2.4–12.6: full LOD is back, as Nate asked.
- particles 1.4–3.6
- rest 9–26

The init bucket is the target. B50 splits it into sector geometry, sector entities and sky background.
