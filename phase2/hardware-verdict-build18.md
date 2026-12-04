# Sam Build 18 hardware verdict — Nate's run, Dec 4, 2026

**The cmdbuf fix holds — no panic, fill never past 2.4%,
the FrameSplit path never fired — but the session ended in
a HARD LOCK (Nate's verdict: forced power-off, no dump) in
the staging-ring rewind burst at the log's tail. The waiting
party is identified by construction: the unbounded
`C3D_FrameSync()` inside the ring-rewind path, entered after
rewind #8 completed and never returned from.** The texture
question is now SETTLED in kind (not in mechanism): Nate
confirms the photo is the real in-world spawn view ("there-
ish, with messed-up textures") — hardware does NOT show
Azahar's single lavender; it shows per-face flat saturated
colours that match neither the bound textures' sampled
texels nor their averages. The failure is in draw-time
texture fetch, downstream of upload. Details per question
below.

Facts first (all line refs are build18.log, 1,571 lines;
boot-550fabc6.log is the cumulative boot log, its Build 18
banner at line 256):

- Boot → menu → Hatshepsut load → game-on all completed on
  hardware, for the second consecutive build. `LOAD state
  done / game on (freeguard skipped=0)` (line 1513); LAYOUT
  line exact (EventEType=4, m_strMessage=320, CTrigger=384,
  line 1515) — the short-enum root-cause fix holds.
- FREEGUARD v5 counts at state done (line 1514): insane=0
  regsize=0 regmiss=117 neighbour=0 total-skipped=0.
  regmiss=117 is the established-benign count (identical in
  every clean run since Build 16; registry mismatch=0 when
  the window closed in Build 17's run).
- **The one BREAK/insane-pattern match in the file is line
  1514 itself** — the FREEGUARD counts line printing
  `insane=0`. There is no svcBreak, no panic line, no BREAK
  line of any kind in Build 18's log. Classification: benign
  self-reference, not a second break.
- Session shape: 28 heartbeats, frames 300→8400 (the counter
  runs from boot; menu phase ≈300–1500, load between HB 1500
  and HB 1800, game-on at line 1513, first in-world heartbeat
  frame=2100, last frame=8400). In-world span ≈6,500 frames
  plus the post-8400 window — at/past Build 17's in-world
  death span (~6,300–6,600), with none of Build 17's ending
  signature. Draws booked: 211,537 cumulative (≈175k
  in-world). A quicksave was written successfully in-world
  (line 1538, QuickSave000001.sav) — the save path works.
- Session ending — **HARD LOCK** (Nate's verbal verdict,
  folded in Dec 4): forced power-off class, no dump
  arrived, matching the Citadel-hang signature from the
  Jak programme. The log's final lines are the two
  `gx-budget reset at draw` events (lines 1559, 1563) and
  RING rewinds #1–#8 (lines 1564–1571, cumulative staged
  total 685,515,232 bytes), then EOF — the freeze point's
  neighbourhood. Nate's photo (see Q2) shows the console
  displaying rewinds #4–#8 over the live world view: the
  game was alive at rewind #8 and locked immediately
  after. Full lock analysis at Q4.

## Q1 — CMDBUF: fix verified as a bounded gauge; the flood did not recur

- Fill at every heartbeat: menu 2,738–3,698 words; load
  3,552; in-world 2,482–6,416. Session peak **6,416 /
  262,144 words = 2.4%** of the enlarged buffer (and only
  9.8% of the old 65,536-word buffer that Build 17 filled
  to within 2 words of the end).
- `splits=0` in all 28 heartbeats and nowhere else in the
  log: the C3D_FrameSplit high-water path (fires at 75% =
  196,608 words) **never triggered** — it was never within
  a factor of 30 of triggering.
- The pre-existing gx-budget mechanism did its quiet work:
  14 `gx-budget reset` events (2 at draw in the menu phase,
  10 at upload during the load burst, 2 at draw in-world),
  each flushing before accumulation. Per-draw booking
  (CTR_GxBookDraw) recorded every draw of the session —
  the gauge that was missing when Build 17 died now exists
  and reads bounded at every sample.
- Honest weighting: Build 17's fatal frame accumulated
  >65k words inside a single frame; no frame in this
  session came close, so this run does not prove the split
  would have saved that exact frame — it proves the
  accumulation is now measured at every draw entry, capped
  by the reset cadence, and backed by a split that arms at
  75%. The Build 17 death mechanism (unmeasured
  accumulation → libctru panic) is closed by construction;
  the split itself remains an untriggered safety net. The
  session nevertheless died — by a different failure class
  (a hang, not a panic) in the same rewind burst; see Q4.
  The split path is specifically EXONERATED for the lock:
  splits=0 at every heartbeat including the last (frame
  8400, fill 3,216), the session peak fill was 6,416
  (2.4% — the 75% split threshold was never within a
  factor of 30), and no split state appears anywhere in
  the log. A split-loop deadlock requires the split to
  have run; it never did.

## Q2 — TEXTURE: settled in kind by the photo; mechanism audit attached

Nate's photo (EB105C66-….jpg) is the settling observation
the spec asked for, and Nate's verbal verdict pins it down:
**this IS the in-game view** — he reached the level intro
and was in the world at spawn; "it was there-ish, with
messed-up textures." Not a transition artifact, not a menu
state: the flat-colour world is the real spawn rendering.
It settles AGAINST the Azahar picture in an informative
way:

- **Not lavender, not sandstone.** The world view is large
  flat polygons in saturated, mutually unrelated colours —
  yellow, white, cyan, royal blue, red, grey, peach —
  radiating as a fan from a point right of centre. Every
  visible face is a single flat colour. One triangle
  carries a smooth green gradient: per-vertex (primary)
  colour interpolation is alive and varying across that
  face while its texture sample does not vary at all.
- Read with the log's WORLDCLIP samples (lines 1528–1537,
  first hardware capture of the new instrumentation): the
  bound world textures' level-0 source texels are real and
  varied — tex 201 (125,112,145) muted mauve, tex 210
  (123,123,123) and tex 208 (156,156,156) greys, tex 209/
  211/339/341 dark blue-violets, tex 402 (167,155,130)
  warm sandstone tan. **None of these is the yellow, cyan,
  royal blue, or red that fills the screen**, and the .gro
  level-0 averages (night-shift analysis) are the warm
  sandstone family — also not the screen's colours.
- Therefore: the on-screen colour is NOT the bound
  texture's content — not its corner texel, not its
  average, not a collapse of its own data. Combined with
  Azahar (same uploads, same code: every face one lavender
  hue × per-face shade), the constant each face samples
  differs between platforms while the uploaded content is
  identical — so the failure is **downstream of upload, in
  draw-time fetch**: what the GPU actually samples per face
  is a single texel from somewhere that is not the bound
  texture's level-0 image as uploaded. Upload content is
  exonerated; content-collapse is dead on both platforms.
- texmtx row 3 is identity on all 8 sampled draws and uv0
  values are sane projective coordinates (tex 201:
  (1333,−2166,0,1000) milli, q=1.0) — the matrix-collapse
  and garbage-UV theories stay dead. texon=1 / alloc=1 on
  every textured draw: this is not an untextured path.
- The capture anomaly is RESOLVED — **the capture is
  sound** (source audit of Gfx_wrapper_CTR.cpp:1489–1493):
  srcCC's offset is `((pixLH/2)·pixLW + pixLW/2)·4` bytes
  into the pre-swizzle linear staging buffer, with correct
  pitch and genuinely distinct pointers/arrays; the dims
  are the level-0 staging dims (never 0/1), so for a
  256×256 texture the centre read sits 131,712 bytes from
  the corner and cannot alias it. The conversion loop that
  builds the staging buffer advances correctly per texel
  and per row, and the ORIENT probe passes through the
  same loop with four DISTINCT corners in this very log
  (line 101: TL red / TR green / BL blue / BR white) — the
  staging path provably does not flatten content.
  Therefore the equality is real in the buffer the
  capture read — and the texture-engine investigation
  (phase2/build19/texture-engine-investigation.md) then
  proved the sharper point: **that buffer was not the
  intended `.tex` image at all.** The engine's `.tex`
  path (Texture.cpp: FRMS parsing, frame creation, mip
  generation, frame selection) is exonerated line by
  line — an offline re-parse of the real .gro data
  reproduces rich, varied level-0 images in which corner
  ≠ centre for every Hatshepsut texture — and the eight
  sampled values match NO Hatshepsut `.tex` corner,
  centre, or (one irrelevant grey exception aside) any
  of 1,189 textures' level-0 averages. What the capture
  sampled was some other buffer. The investigation's
  ranked reading: (H1, most likely) the first world
  draws are multi-pass layers sharing one vertex —
  diffuse + shade + lightmap + shadow + reflection — and
  only the diffuse is a `.tex`; the generated layer
  textures are plausibly flat/muted at the sampled
  points (the exactly-grey samples look like lighting
  data, and diffuse sandstone is never exactly grey in
  this data set); (H2) the capture is last-upload-wins
  per object, so a later smaller upload into the same
  object silently overwrites the stored pair; (H3) a
  benign biased-population variant of H1. The
  discriminator is one checksum at three seams
  (post-FRMS / at-upload / at the wrapper capture) plus
  texture names — specified in the investigation's §4
  and carried into Build 19's scope below. And none of
  this explains the screen colours by itself: even a
  perfectly flat source would render as its own muted
  colour, not the photo's saturated yellow/cyan/red —
  the draw-time fetch defect stands independently, and
  the scene-path audit addresses it.

## Q3 — CONTROLS: no log evidence exists, by construction

- The log contains no controls-loader lines of any kind:
  the only input mentions are the engine's joystick
  enumeration at startup (lines 29–33 and repeat at 47–51:
  joy 1 'Nintendo 3DS', 4 axes, 23 buttons). Per the
  night-shift controls audit, the engine's controls loader
  logs nothing on any path — success or failure — so the
  absence is structural and confirms nothing either way.
- The .ctl's verdict remains Nate's hands: whether the
  Circle Pad / C-Stick / buttons actually drove the player
  during this session is not observable in any log line.
  (The session demonstrably progressed through menus into
  the world and a quicksave was triggered in-world, which
  is consistent with working input but does not isolate
  the preset.)

## Q4 — THE LOCK: waiting party convicted; the GPU's silence is not

Failure signature: after ~6,500 in-world frames with zero
ring rewinds, a burst of 8 rewinds lands inside the final
<300-frame window (lines 1564–1571; ~67 MB staged,
cumulative 685.5 MB), the photo shows the game alive at
rewind #8 — and then nothing, forever, until Nate's forced
power-off. No BREAK line (a native spin trips no panic
guard), no dump (a hang raises no exception for Luma to
capture). Both absences are themselves evidence: this is a
wait, not a fault.

The candidates, judged:

- **cmdbuf split path — EXONERATED.** splits=0 in all 28
  heartbeats including the last; session peak fill 6,416
  words vs the 196,608-word split threshold (never within
  30×); a Build 17-class flood (~65k words) would still
  only reach ~25% of the enlarged buffer. The split never
  ran, so it cannot have looped. (See Q1.)
- **Draw-path spin — no evidence for, none needed.** Every
  heartbeat to frame 8400 is normal (draws advancing
  ~5.6–11.5k per 300-frame window, gxsub steady at 4). A
  spin in arbitrary draw code would be a guess; the log
  points somewhere specific instead:
- **The staging-ring rewind's GPU sync — the waiting
  party, convicted by construction.** The rewind code
  (Gfx_wrapper_CTR.cpp, CTR_StageAlloc :567 and
  CTR_StageEnsure :607) does exactly one unbounded wait:
  `C3D_FrameSync()` — wait for the GPU to finish — called
  when the 8 MB staging ring fills mid-frame, BEFORE the
  rewind is taken and BEFORE the telemetry line prints
  (sync at :568/:608, note at :570/:609). Every printed
  rewind line therefore certifies a sync that RETURNED.
  Rewind #8's line printed (line 1571); the process then
  entered the burst's next sync — the 9th — and it never
  returned, so nothing ever printed again. The frozen
  tail names the waiting party precisely: **the process
  is parked inside `C3D_FrameSync()` in the ring-rewind
  path, during the texture-streaming burst, after rewind
  #8.** The ring code was exonerated for Build 17's panic
  (it was a bystander to the cmdbuf flood) — a hang is a
  different failure class, and here the ring's sync is
  the scene of it.
- **Why the GPU stopped answering — NOT convicted by
  this log.** The log carries no GPU/queue state at the
  freeze. Live hypotheses for Build 19's discriminators:
  (a) the GPU stalled on a malformed or oversized draw
  submitted during the burst, so the completion event
  FrameSync waits on never fires; (b) the budget
  machinery's force-cycled FrameEnd+Begin pairs (46,077
  rebegins by frame 8400) desynced citro3d's frame
  bookkeeping, so a later FrameSync waits on an event
  that was already consumed or never armed; (c) GX queue
  saturation interacting with the 4× command buffer under
  burst load. What IS convicted independent of which:
  **an unbounded wait on the GPU, on the main thread, in
  a path the world renderer hits under sustained load,
  is itself the defect class** — it converts any GPU-side
  stall, whatever its cause, into a forced power-off.

## Build 19 — SHIPPED

Build 19 shipped as `sam3ds-BUILD19-178.cia` (frozen
identity: CTR-P-SAM19, title 0x00040000053A1300, CIA
version 1.19.0 — installs over Build 18 as an update).
Full record: phase2/patches/25-build19.md and the
Build 19 entry in phase2/work-log.md. A class-44
exit-path fold-in (audit-class44.md §1) joined the
scope below at convergence.

Scope, from this verdict:
1. **The lock (this section's half):** bound the wait and
   name the waiter. (i) A pre-sync entry marker in the
   rewind path (sequence number + ring offset + cmdbuf
   fill at entry) printed BEFORE `C3D_FrameSync()`, so a
   frozen tail shows "sync #N entered, never returned"
   instead of inferring it. (ii) Ring state added to the
   heartbeat (CTR_slStageOff, CTR_slStageTotal, rewind
   count, last sync duration). (iii) The rewind path's
   unbounded FrameSync replaced with a bounded wait:
   poll with a timeout; on expiry, log the timeout with
   queue state and recover (force FrameEnd+Begin) rather
   than parking forever — a GPU stall becomes a logged
   hitch, not a power-off.
2. **The texture mechanism:** two-part scope. (a) The
   texture-engine investigation's checksum bracket
   (its §4): one FNV-1a/CRC32 checksum of frame 0
   printed at three existing seams — end of FRMS
   handling in Texture.cpp Read_t, in SetAsCurrent
   immediately before the gfxUploadTexture calls, and
   at the existing capture in UploadTexture_CTR — each
   with the texture NAME and dims, which no Build 18
   line records for world textures. One run brackets
   where variation dies (or proves it doesn't) and
   separates H1 (generated multi-pass layer textures)
   from H2 (last-upload-wins capture overwrite) from
   H3 (benign flat population). Texture.cpp itself is
   exonerated on current evidence — no fix is briefed
   there. (b) The draw-time fetch defect — the scene-path
   audit (this session) exonerated texcoord delivery
   (scene diffuse submits plain 2-component s,t computed
   on the CPU; the wrapper's expansion is proven by
   WORLDCLIP's own uv0), unit-0 binding identity, and
   the diffuse TEV. **One area stands unexonerated, and
   it is the only structural menu/world divergence in
   the code: mip/LOD.** Menu draws sit at LOD ≈ 0 and
   never touch levels ≥1; minified world faces sample
   the mip chain — and the upload's mip walk, on a
   level-size mismatch at level >0, BREAKS, leaving the
   remaining allocated levels as uninitialised
   linearAlloc memory. Hatshepsut's texture sets are
   dominated by exactly the non-square/sub-8-axis shapes
   whose level sizes can mismatch. Uninitialised heap
   differing between Azahar and hardware fits the whole
   signature: same per-face flatness, different hue
   families per platform, hues matching neither level-0
   corners nor averages. Build 19 therefore ships the
   principled fix — clamp the texture's LOD maxLevel to
   the last level actually written, and log every
   mismatch-break with the texture's name — plus the
   audit's three one-line discriminators (staged UVs of
   vertices 1–2, EmitState bind identity, pass/blend
   fields in WORLDCLIP) so a surviving defect is named
   in the same run, and a small convicted side-fix: the
   ORIENT probe leaves unit 0 bound to the probe texture
   at frame end; it must restore the engine's bind.
3. **Load times (Nate's ask, Dec 4):** the profiling
   audit (night-shift lane, this session) established
   that the log contains NO wall-clock data at all — the
   load's cost split is currently unmeasurable, which
   orders the work: (i) LOADTIMER stage timers
   (svcGetSystemTick at the enumerated seams: boot /
   archives / gfx-init / menu / load-begin / preload /
   brushes / state / entity markers / S0–S6) plus guard/
   upload/stream sub-timers printed on existing lines;
   (ii) two semantics-identical guard wins that ship on
   the source model alone: `Sam3DSTexUntag` early-out
   when the TEXHIT table is empty (it currently scans
   4,096 entries on EVERY free — ≥128,955 frees in the
   load window, the ledger's dominant modelled term at
   ~0.5–3 s), and registry-slot reuse in
   `Sam3DSRegRemove` (today every hit free pays two full
   lookups). Everything else (per-level GxSubmit
   accounting, the 10 load-window force-cycle drains,
   the 3-copy conversion chain, archive-handle caching,
   tiny-texture coalescing — 143 of ≥188 load uploads are
   ≤4 texels and ~100% fixed overhead) is measure-first:
   the timers decide in Build 20. The guard itself is
   NOT weakened blind: it is the tripwire that caught
   the Build 11–16 corruption class, and an observe-only
   A/B is specified if its measured share justifies one.
4. **Loading bar (Nate's ask, Dec 4) — BOTTOM screen.**
   The audit found the bottom screen has no path at all
   in the CTR frontend (single top target, no console) —
   absence, not contention, exactly as Nate said; Build
   19 creates it: a GFX_BOTTOM render target drawn
   inside the same citro3d frame (FrameDrawOn + restore;
   a private FrameBegin/End pair is forbidden — that
   desync class killed Builds 3–5), a frontend-owned
   mini-font (ORIENT-probe pattern; no engine text path
   reaches the bottom), and — the load-bearing detail —
   a dedicated one-time linearAlloc vertex buffer for
   the bar, so a bar draw can NEVER trigger a staging-
   ring rewind or its unbounded FrameSync (the Q4 lock
   wait). The pump is the engine's own CallProgressHook
   (real fractions + real stage descriptions already
   firing throughout the load: textures / brushes /
   models / creating entities n-of-1585 / preparing
   world), consumed via the existing LoadingHook_t with
   its 0.2 s throttle; the 3DS branch draws bar + stage
   label + done/total counts on the bottom and leaves
   the top screen to the game. Per-stage fill in B19;
   a global weighted % waits for the LOADTIMER stage
   shares in B20 — inventing weights now would be fake
   progress.
