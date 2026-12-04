# Sam Build 4 — Luma crash analysis (dump 22), Dec 3, 2026

Analyst pass on `crash_dump_00000022.dmp` (700 B, from Nate's hardware,
Build 4 = sam3ds-BUILD4-178.cia, title ID 0x00040000053A0500 /
CTR-P-SAM5 — confirmed from the dump's
additional-data section: process "Serious ", title word 0x053A0500).
Companion file: `build4-b64a6b98.log` (98 lines). Nate's report: the
menu frame rendered in a loop, then it "crashed Luma after a bit".
Symbolicated against the Build 4 ELF (preserved before any rebuild as
`phase2/runs/ssam-tfe-BUILD4.elf`, 12,381,736 B — the size recorded in
the Build 4 work log).

## 1. What Build 4 achieved (from the log)

The first frame COMPLETED for the first time in the port's history:
`F1 init-return → dogame → lock → fill → modeinfo → draw vtx104
idx156 → console → swap → frame2`, then the same 104-vert/156-index
draw repeated. Read against DoGame's source, that draw is
**PrintDisplayModeInfo's text** — 156 indices = 52 triangles = 26 glyph
quads, the display-mode line at the bottom of the screen. It is NOT
the menu: `bMenuRendering` was FALSE on frame 1 (no `fillz` /
`menu-in` markers), so the menu background/logo/buttons had not
rendered yet in the logged window. What was on screen: the dark-green
Fill + one line of small text, looping. The GX-queue fix (F0) worked
in the narrow sense — frame 1 no longer died at its first Fill.

## 2. Dump parse (Luma3DS exception dump, format v1.3)

Header: magic/version as before, processor 11, total 700 B, register
dump 92 B, code dump 96 B, stack dump 456 B, additional 16 B
(40+92+96+456+16 = 700 ✓).

| Reg | Value | Note |
|-----|-------|------|
| r0 | 0x00000000 | svcBreak argument 0 (USERBREAK_PANIC) |
| r1 | 0x08007E50 | stack pointer into the faulting thread's frame |
| r2/r3 | 0x20 / 0x20 | 32 / 32 — the queue's maxEntries/numEntries pair |
| r4/r12 | 0x005AAB30 | in-image (.data/.bss) |
| r5 | 0x1F300000 | VRAM depth-buffer base |
| r7 | 0x255F24FF | packed colour word (the Fill colour) |
| r8/r11 | 0x00585010 / 0x00585044 | in-image .data cluster |
| sp | 0x08007E38 | |
| lr | 0x0047D8E0 | **gxCmdQueueAdd** (see §3) |
| pc | 0x00488874 | **`svc 0x3C` = libctru `svcBreak`** (code window is the same SVC-stub stream as dump 21, PC = last word, calibration from crash-analysis-build3.md §2) |
| cpsr | 0x68000010 | user mode |

The post-cpsr words (0x18FF, 0x2, 0xFFFFFFED, 0x40000700, float
tails) are, as in dump 21, not a reliable fault record in a break
dump and are not built on.

## 3. Symbolication (Build 4 ELF)

| Addr | Resolution |
|------|-----------|
| PC 0x488874 | libctru `svcBreak` stub (svc 0x3C) |
| LR 0x47D8E0 | **`gxCmdQueueAdd`, gxqueue.c:66 — the `numEntries == maxEntries` full-queue guard's svcBreak** |
| sp+20 0x47D538 | `submitGxCommand`, gx.c:29 |
| sp+60 0x3E4BA0 | `C3D_FrameBufClear`, citro3d framebuffer.c:93 (via GX_MemoryFill) |
| sp+100 0x2318E4 | `DoGame()` — disasm-proven: the return address after `bl CDrawPort::Fill(...)` at DoGame+0x328 (the instruction stream shows the F1 "fill" marker CPrintF immediately before it) — **DoGame's Fill, again** |
| sp+284 0x234504 | `SubMain` |
| sp+380 0x234C04 | `CommonMainline` |
| sp+404 0x234CD4 | `SDL_main` (SDL_n3ds_main.c:41 chain via `main` at sp+436 0x3E6388) |
| sp+0 0x18F940 | `ctr_SetOrtho` — a stack-resident address, not a live frame (stale word) |

**Verdict: the SAME death as Build 3, one frame-discipline later.**
The GX command queue was full (32/32) when DoGame's Fill →
CTR_ClearColor → C3D_RenderTargetClear → C3D_FrameBufClear →
GX_MemoryFill submitted one more entry. Not a wild pointer, not heap
corruption, not an exception: libctru's own guard, reached by
accumulation.

## 4. Why the queue filled despite the F0 fix

The mechanics (libctru `gxqueue.c` + citro3d `renderqueue.c`, read
from the toolchain sources this pass):

- `gxCmdQueueAdd` panics when `numEntries == maxEntries` (32).
  Entries drain asynchronously (GSP interrupts advance
  curEntry/lastEntry), but **`numEntries` is only ever reset by
  `gxCmdQueueClear`, which runs inside `C3Di_WaitAndClearQueue` —
  called from `C3D_FrameBegin`** (and RenderQueue teardown paths).
  There is no other public reset: `C3D_FrameSync` only waits for
  vblank events; it does not clear the queue.
- Therefore the queue depth at any moment = GX submissions since the
  last successful `C3D_FrameBegin`. A healthy frame submits ~4
  (begin-clear, Fill, FrameEnd's command-list + display transfer).
  Reaching 32 at a Fill — a frame's FIRST body submission, right
  after CTR_BeginFrame's own clear — means **at least ~31 submissions
  had accumulated in a citro3d frame that never went through a
  queue-clearing FrameBegin**: i.e. frames were submitted into one
  long-open citro3d frame, or a burst landed inside one frame.

What the log proves and doesn't prove:

- **No `beginframe-false` line ever printed** → every
  `CTR_BeginFrame` call in the run had `C3D_FrameBegin` succeed (or
  was never called). F0's desync direction is exonerated.
- **The death-capture hooks did not fire** — expected, in hindsight:
  this death is libctru calling `svcBreak` directly from
  `gxCmdQueueAdd`. It never passes through `abort()`,
  `__assert_func`, or `std::terminate`, so Build 4's hooks are
  structurally blind to it. That is a coverage gap in the capture
  design, closed in Build 5 (§5).
- **The log went blind before the death.** The DoGame markers are
  first-frame-only (menu markers first-3-frames), and the draw/upload
  markers cap at 8 lifetime prints. After draw #8 the log records
  nothing, so the dying frames are invisible: we cannot see from the
  log whether `bMenuRendering` ever turned true, whether texture
  uploads burst, or whether SwapBuffers kept pairing. The exact
  accumulation path is therefore NOT provable from this dump+log —
  and the report says so rather than inventing one.

Ranked accumulation paths (both closed by Build 5's discipline):

1. **Frame pairing broke after the logged window** — CTR_bInFrame
   stuck TRUE (a SwapBuffers that stopped reaching CTR_EndFrame, or
   an engine path that submits clears outside the DoGame block),
   so `CTR_ClearColor`'s safety net (BeginFrame only when
   !CTR_bInFrame) never re-opened a frame and every subsequent
   frame's clears/uploads accumulated in the one open citro3d frame
   until 32. Fits the Fill call site exactly.
2. **The first true menu frame's texture-upload burst** — when
   `bMenuRendering` turns true, DoMenu's first frame uploads the
   font, background, logo and button textures; each mip level is
   one `C3D_TexLoadImage` = one GX entry. A burst of ~25+ levels
   inside a frame already carrying entries (e.g. path 1's residue,
   or a frame that began during the mode set) could cross 32 — but
   a pure burst would be expected to die at an upload call site,
   not at a Fill, so this ranks second and likely acts as an
   accelerant to path 1 rather than the sole cause.

Ruled out: the argv/SDL/filesystem layer (full startup log, all
markers), heap corruption (no malloc involvement in the chain; the
swizzle canary never reported), an engine exception (F3's catch
prints would have logged; terminate hook silent), the F2 first-frame
syncs (gated to frame 1, long past).

## 5. Build 5 — the fix (frame discipline, not another patch on a flag)

Design principle: **the queue must be structurally unable to fill**,
enforced inside the backend at its own choke points, not delegated
to engine call patterns:

- **B5-1 Self-healing begin.** `CTR_BeginFrame` no longer trusts
  that the previous frame ended: if CTR_bInFrame is TRUE on entry,
  it ends the stale frame itself (`C3D_FrameEnd`) and logs
  `SAM3DS B5 stale-frame ended at begin` before opening the new
  one. Every begin therefore starts from a known-closed citro3d
  frame, and `C3D_FrameBegin` (the only queue reset) provably runs.
- **B5-2 Submission budget.** The backend counts its own GX
  submissions since the last successful FrameBegin (begin-clear,
  each clear, each texture level upload, FrameEnd). At the entry
  of CTR_ClearColor / CTR_ClearDepth / UploadTexture_CTR /
  ctr_DrawElements, if the count is at the budget (20 — a healthy
  frame is ~4, the cap is 32), it force-cycles the frame:
  FrameEnd + FrameBegin + FrameDrawOn (no repaint clear), logs
  `SAM3DS B5 gx-budget reset (count was N, at <site>)`, and
  continues. Worst case becomes one extra present + a loud log
  line that names the accumulation rate — the two candidate paths
  in §4 are discriminated by whether/where this line ever fires.
- **B5-3 Death capture extended to the svcBreak class.** A strong
  `svcBreak` override in BootMark3DS.cpp: writes
  `SAM3DS BREAK type=%d` to build5.log via the dependency-free
  writer (guarded by a ready flag set at the boot ctor, so a
  pre-SD break still breaks immediately), then issues the real
  `svc 0x3C`. Every libctru panic guard (GX queue, GPUCMD, …) now
  leaves a named line before dying. The Build 4 __assert_func /
  set_terminate hooks carry over unchanged.
- **B5-4 Instrumentation that cannot go blind.** DoGame markers
  extended from frame 1 to the first 60 frames (lock/fill/fillz/
  menu-in/menu-out/modeinfo/console/swap), an `endframe` marker in
  CTR_EndFrame for the first 60 frames (pairing is now directly
  observable), upload markers raised from 8 to 200 lifetime prints,
  draw markers likewise 8 → 200, and a heartbeat every 300 frames:
  `SAM3DS HB frame=N gxsub=M` (M = submissions since last begin).
- Identity: banner "SAM3DS BUILD 5 (…)", engine log `build5.log`,
  title slot CTR-P-SAM6 (0x00040000053A0600), installs alongside.

The visible-menu target is unchanged and now honestly stated: Build
4 proved Fill + mode-info text; the menu itself (background, logo,
buttons) renders when `bMenuRendering` turns true, which Build 5's
markers will show explicitly (`menu-in` within the first 60 frames).
No menu-logic changes are made — the blocker was never the menu, it
was the frame discipline underneath it.

## 6. Nate's retest (Build 5)

Install the Build 5 CIA, data folder unchanged, launch, ~2 minutes:
menu visible? background/logo? text legible? upright or rotated?
red/blue swapped? D-pad/A navigation? **Don't open Video options.**
Send back `boot.log` + `build5.log` + any new dump — delete nothing.
If it dies again, build5.log's last markers + any `SAM3DS B5` /
`SAM3DS BREAK` line name the mechanism; that is the designed worst
case.
