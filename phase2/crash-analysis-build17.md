# Sam Build 17 — Luma crash analysis (dump 30), Dec 4, 2026

Analyst pass on `crash_dump_00000030.dmp` (1,916 B, from Nate's
hardware, Sam Build 17 run). Companion file: `build17.log`
(1,586 lines). Symbolicated against the preserved Build 17 ELF
(`phase2/runs/ssam-tfe-BUILD17.elf`); libctru/citro3d sources
from the toolchain tree (`~/workspace/toolchain/src/`).

**Headline: the level finally loads clean — and the game then
runs for 7,500+ frames before dying of success.** Hatshepsut
loaded with **zero FREEGUARD interventions across all 1,585
entities** (the `-fno-short-enums` fix is confirmed on
hardware), reached game-on, rendered past heartbeat frame
7500, and then died — not on a CPU fault, and not in the
staging ring the log tail points at. The dump convicts
**libctru's GPU command-buffer guard**:
`GPUCMD_AddInternal`'s "shouldn't happen" `svcBreak` at
`gpu.c:28`, fired because the 64K-word citro3d command buffer
was **full to within 2 words** when `C3Di_EffectBind` tried to
add a routine 2-word write (`GPUREG_DEPTHMAP_SCALE`) for the
next draw. The port's Build 5 GX budget — the safety net built
after Builds 3/4 died in a neighbouring libctru guard —
counts GX *queue submissions*, and `ctr_DrawElements` never
books a submission for a draw. A draw flood is therefore
invisible to the budget while it fills the one buffer the
budget doesn't measure. The five `RING rewind` lines are the
same flood seen from the other side (≥42 MB of vertex staging
with no frame cycle in between), not the cause.

## 1. How far the run got (log)

- Load: `LOAD state begin entities=1585` → all markers →
  `LOAD state done / game on (freeguard skipped=0)`;
  `FREEGUARD v5 counts … insane=0 regsize=0 regmiss=117
  neighbour=0 total-skipped=0`. The 117 regmiss lines are the
  known pre-window population; **zero insane frees, zero
  neighbour catches** — the first completely clean Hatshepsut
  load in the programme's history.
- Game-on: `STAGE S5 first-tick`, `WORLDCLIP armed (first
  RenderScene)`, heartbeats every 300 endframes from 1200 to
  **7500** (`gxsub=4`, `rebegins=44022`), all healthy.
- Tail (log lines 1575–1586, in full):

```
1575  gx-budget reset at draw (gxsub was 20)
1576  HB frame=6900 gxsub=8 rebegins=41022
1577  HB frame=7200 gxsub=4 rebegins=42522
1578  HB frame=7500 gxsub=4 rebegins=44022
1579  gx-budget reset at draw (gxsub was 20)
1580  gx-budget reset at draw (gxsub was 20)
1581  RING rewind #1 staged=8359376 total=585215920
1582  RING rewind #2 staged=8387104 total=594770960
1583  RING rewind #3 staged=8364304 total=604761216
1584  RING rewind #4 staged=8367840 total=614921696
1585  RING rewind #5 staged=8379184 total=625579728
1586  BREAK type=0 (libctru svcBreak -- a panic guard fired)
```

  Between the last budget reset (1580) and the break there is
  **no heartbeat and no further budget reset**, but five ring
  rewinds, each at `staged≈8.38 MB` — a completely full 8 MB
  staging ring, five times over. The `total` counter grows
  ≈40.4 MB across the five prints. Whatever happened after
  line 1580 staged ≥42 MB of vertex/index data and submitted
  it as draws without a single frame cycle the log can see.

## 2. Dump 30 — verification

A genuine Luma dump, format v1.3, but **not** a CPU-exception
dump like 26–29: total **1,916 B** = 40 header + 92 registers
+ 96 code + **1,672 stack** + 16 additional data. The stack
section is small because the "fault" is a deliberate
`svcBreak`, taken on a shallow stack.

- Header: magic `DEADC0DE/DEADCAFE`, version `0x00010003`,
  processor **11**, exception type **2**, section sizes
  92/96/1672/16 summing exactly to the file size ✓
- Additional data: ASCII `Serious ` + title-ID
  **0x00040000053A1200** (Build 17's per-build title ID;
  Build 14's was …0F00) ✓
- Code dump (file offset 132, 96 B) is a byte-exact copy of
  ELF .text **0x0048A108–0x0048A167** (verified word for
  word); its final word is the instruction at PC, as in
  dumps 27/29. No build/artifact mismatch.
- The fault-class registers (DFSR/IFSR/FAR slots:
  0x18FF / 2 / 0xBFFFFFFF) are residue, not a fault record:
  no load or store faulted. CPSR 0x680F0010, user mode.

## 3. The break, register by register

| Reg | Value | Symbol / note |
|-----|-------|---------------|
| r0 | 0x00000000 | break type **0 = USERBREAK_PANIC** ✓ (matches log) |
| r1–r3 | 1 / 0 / 0 | wrapper residue (snprintf/DeathLog path) — not caller state |
| r4 | 2 | `GPUCMD_Add`: remaining paramlength = **2** (callee-saved, survives the wrapper) |
| r5 | 2 | `GPUCMD_Add`: this chunk's paramlength = **2** |
| r6 | 0x006F7FA8 | **`&gpuCmdBufOffset`** (pointer constant loaded by `GPUCMD_Add`) |
| r7 | 0x006F6F28 | param pointer = **`&ctx->effect.zScale`** (.bss) |
| r8 | 1 | chunk − 1 = 1 ✓ (consistent with r5 = 2) |
| r9 | 0x800F004D | command header: reg **0x004D**, bit 31 set (incremental writes) |
| r10 (sl) | 0x006F7FAC | **`&gpuCmdBufSize`** |
| r11 (fp) | 0x006F7FB0 | **`&gpuCmdBuf`** |
| r12 | 0x5D8 | residue |
| sp | 0x08007978 | see §4 |
| lr | 0x00230FF8 | **`__wrap_svcBreak + 0x28`** — return from the `bl svcBreak` at +0x24 |
| pc | 0x0048A164 | **`svcBreak`** — the `svc 0x3C` stub itself |

Reg 0x004D is `GPUREG_DEPTHMAP_SCALE` (libctru
`registers.h:90`). There is exactly one 2-word incremental
write of that register in citro3d: `C3Di_EffectBind`'s
`GPUCMD_AddIncrementalWrites(GPUREG_DEPTHMAP_SCALE,
(u32*)&e->zScale, 2)` — and r7 points at a `zScale` field in
.bss. The identification is not probabilistic; the header,
the length, and the param address all name the same call.

Two stack artefacts corroborate the path independently:

- **sp+8…sp+67 holds the ASCII string** `SAM3DS BREAK type=0
  (libctru svcBreak -- a panic guard fired)\n` — the
  `__wrap_svcBreak` snprintf buffer itself (wrapper frame:
  push {lr}; sub sp,#172; buffer at sp+8, size 160). The log
  line and this dump are the same break, and the wrapper's
  print path (not its early-boot direct path) ran.
- **sp+172 = 0x0047EB78** — the wrapper's saved LR slot
  (push at entry, 172-byte frame below it):
  **`GPUCMD_Add + 0xB8`**, the return address of the
  `bl __wrap_svcBreak` at 0x47EB74. The original caller of
  `svcBreak` is `GPUCMD_Add` (which inlines
  `GPUCMD_AddInternal` in this build), full stop.

## 4. The guard, instruction by instruction

`GPUCMD_Add` at 0x47EAC0, guard block at +0x80 (gpu.c:28,
inlined `GPUCMD_AddInternal`):

```
47eb40: ldr r2, [fp]          ; r2 = gpuCmdBuf   (fp = &gpuCmdBuf)
47eb44: cmp r4, #256          ; chunk = min(remaining, 0x100) -> r5
47eb50: cmp r2, #0
47eb54: beq 47eb70            ; gpuCmdBuf == NULL  -> break
47eb58: ldr r0, [r6]          ; r0 = gpuCmdBufOffset (r6 = &offset)
47eb5c: ldr ip, [sl]          ; ip = gpuCmdBufSize  (sl = &size)
47eb60: add r1, r0, #1
47eb64: add r1, r1, r5        ; r1 = offset + paramlength + 1
47eb68: cmp r1, ip
47eb6c: bls 47eb80            ; fits -> write the command
47eb70: mov r0, #0            ; USERBREAK_PANIC
47eb74: bl  __wrap_svcBreak   ; <-- dump LR chain lands here
47eb78: ldr r2, [fp]          ; (never reached)
```

Source form (libctru `gpu.c:27-28`):

```c
if (!gpuCmdBuf || gpuCmdBufOffset+paramlength+1 > gpuCmdBufSize)
    svcBreak(USERBREAK_PANIC); // Shouldn't happen.
```

**Which branch fired — proven by elimination.** The
`gpuCmdBuf == NULL` branch cannot be it: the buffer pointer
is installed by `GPUCMD_SetBuffer` at every
`C3D_FrameBegin` and cleared only at `C3D_FrameEnd`, this
call sits inside an open frame's draw (see §5), and the game
had already rendered 7,500+ frames through the same pointer.
That leaves the overflow branch, with paramlength = 2
(r4/r5, callee-saved and intact):

> `gpuCmdBufOffset + 3 > gpuCmdBufSize`, where
> `gpuCmdBufSize` = `C3D_DEFAULT_CMDBUF_SIZE` = 0x40000
> **bytes** ÷ 4 = **0x10000 words** (citro3d `base.c:85`).

So at the moment of the break, **`gpuCmdBufOffset` was
within 2 words of the end of the 65,536-word command
buffer** — the buffer was ≥99.995 % full, and a 2-word
depth-map-scale write for the *next* draw's effect bind was
the straw. (The exact offset value itself was in r0/ip at
the guard and was clobbered by the wrapper's print path
before the real break; the bound above is what the dump
proves, and it is sufficient.)

## 5. The live call chain (saved-LR slots)

Each hop below sits at the frame-base+36 saved-LR slot of
the function under it; the first hop is arithmetic-proven
(§3), the rest follow the identical slot pattern and the
citro3d call graph:

| Return address | Function | Site |
|---|---|---|
| 0x0047EB78 | `GPUCMD_Add` (+0xB8) | guard, gpu.c:28 |
| 0x003E60D0 | `C3Di_EffectBind` | effect.c:95 — the DEPTHMAP_SCALE write |
| 0x003E56B4 | `C3Di_UpdateContext` | base.c:212 — `C3DiF_Effect` bind |
| 0x003E5C80 | `C3D_DrawElements` | drawElements.c:13 — `C3Di_UpdateContext()` |
| 0x0019278C | `ctr_DrawElements` | Gfx_wrapper_CTR.cpp — the `C3D_DrawElements` call (line 851) |

Above `ctr_DrawElements`, deeper stack words are consistent
with the usual engine render path (`ProcessGameTick` /
`MainLoop` / `DoGame` / `main` all appear at plausible
slots), but those slots are not frame-proven and are not
needed: the chain already establishes that the break fired
**inside an ordinary in-game draw**, during the per-draw
context update, after the wrapper had staged that draw's
vertices and indices into the ring.

## 6. Mechanism: a flood the budget cannot see

The command buffer's lifecycle, in this build:

- `C3D_FrameBegin` → `GPUCMD_SetBuffer(ctx->cmdBuf,
  ctx->cmdBufSize, 0)`: offset resets to 0, size back to
  0x10000 words. **This is the only reset.**
- Every `C3D_DrawElements` appends: `C3Di_UpdateContext`
  (effect bind ≈14 commands, tex/bufinfo binds, shader
  uniform uploads) + the draw-elements command block ≈16
  commands. Order of **80–150 words per draw** depending on
  dirty state (estimate from the citro3d sources, not
  measured).
- `C3D_FrameEnd` → `C3Di_SplitFrame` → `GPUCMD_Split`:
  submits what's accumulated. Nothing mid-frame submits or
  splits — **except** the port's own budget force-cycle.

The port's safety net (`CTR_GxBudgetCheck`, Gfx_CTR.cpp:168)
was built after Builds 3/4 died in `gxCmdQueueAdd`'s
32-entry queue guard, and it guards *that* resource: it
force-cycles the frame when `CTR_ctGxSinceBegin` reaches
20. But the counter is booked by clears (1), uploads (1 per
level), the orient quad (1) and endframe (2) — and
**`ctr_DrawElements` never calls `CTR_GxSubmit` at all**
(Gfx_wrapper_CTR.cpp:728–862; the budget check at its entry,
line 737, therefore reads a counter that draws do not move).
A frame — or an un-ended run of draws — that emits thousands
of draws raises `gxsub` by ~4 while appending ~100 words of
GPU commands per draw to a 65,536-word buffer. The budget is
a gauge wired to the wrong tank.

The tail is exactly that signature. After the 1580 budget
reset force-cycled the frame (fresh buffer), the fatal
burst staged **≥42 MB** through the 8 MB ring (five full
rewinds; the rewind path calls `C3D_FrameSync`, which waits
for the GPU but does **not** split or reset the command
buffer) with no budget reset and no heartbeat intervening.
At ~80–150 cmd words/draw, filling 65,536 words takes
roughly **450–800 draws**; at the ring's 44 B/vertex staging,
42 MB is ~950K vertices — a few hundred large world draws
is the same order of magnitude. The two estimates corroborate
each other: **one open frame (or draw run) of several
hundred world draws** — plausibly a newly entered draw-dense
view in Hatshepsut — exhausted the command buffer while
every port gauge read normal (`gxsub` would still have been
in single digits).

What the evidence does **not** decide: whether those draws
were one engine frame or several frames whose `CTR_EndFrame`
pairing failed silently (no `beginframe-false` or
stale-frame line appears anywhere in the log, and heartbeats
— which count endframes — stop being informative 300 frames
at a time). Both shapes are the same defect: per-draw
command-buffer consumption is unbudgeted, and any fixed
buffer size loses to a big enough burst. The fix (§8) covers
both.

## 7. Guard verdict

- **The firing guard is libctru's, and it fired as
  designed.** `GPUCMD_AddInternal`'s panic is a
  "can't-happen" assertion against command-buffer overrun;
  the dump proves the buffer genuinely had ≤2 words free.
  This is not a libctru bug and not a spurious guard.
- **Classification: (a) a real port bug — in the port's own
  instrumentation layer.** The Build 5 GX budget measures
  GX queue submissions and leaves the resource that actually
  ran out — command-buffer words, consumed per draw —
  completely unmeasured, because the draw path was never
  booked into it. The engine did nothing wrong either: it
  asked for several hundred ordinary draws; a GL backend
  absorbs that without a fixed-size intermediate buffer.
- **Not (b): the RING/WORLDCLIP instrumentation is not
  unsafe.** The ring code is nowhere in the crash chain; its
  rewind path (`C3D_FrameSync` + offset reset, combined
  vertex+index reservation per patch 17/B2) behaved exactly
  as logged, and the rewind prints are how we can size the
  flood at all. The ring is a fellow victim of the burst,
  not its cause. (One honest caveat: `C3D_FrameSync` inside
  a rewind does not relieve command-buffer pressure — it was
  never meant to; see the fix.)
- **Not (c): not an expected/recoverable trip.**
  USERBREAK_PANIC is terminal by design; there is no resume
  path in libctru for a full command buffer mid-frame.

Comparison with prior svcBreak deaths: Builds 3/4 died in
`gxCmdQueueAdd`'s *queue-entry* guard (32 submissions);
Build 17 dies in `GPUCMD_Add`'s *command-word* guard
(65,536 words). Same family — a fixed-size libctru GPU
resource exhausted by unbounded per-frame work — one resource
over. The Build 5 net caught the first resource and, in
doing so, documented the assumption that submissions were
the scarce thing. They weren't; words are.

## 8. The quicksave is not related

`Saved game: SaveGame/Player0/Quick/QuickSave000000.sav`
sits at log line 1554 — **before heartbeat frame 1200**,
i.e. more than 6,300 endframes (and the whole observed
Hatshepsut session) before the break at line 1586. It is
the level-start quicksave (the `SaveGame/Player0/Quick`
directories are created immediately above it). No save,
file, or stream symbol appears anywhere in the dump's call
chain or stack, and the break's mechanism (§4, §6) is fully
accounted for without it. Coincidence of the same run, no
causal path. Ruled out.

## 9. Recommended fix (Build 18)

1. **Budget the resource that ran out.** In
   `CTR_GxBudgetCheck` — already called at every
   `ctr_DrawElements` entry (line 737) — also test the
   command buffer: when `gpuCmdBufOffset` crosses a
   high-water mark (suggest 0xC000 of 0x10000 words), call
   **`C3D_FrameSplit(0)`**, citro3d's intended mid-frame
   release valve: it appends the flush/invalidate commands,
   `GPUCMD_Split`s and submits the accumulated list, and
   drawing continues in the same frame with the remainder
   of the buffer. No repaint, no clear, no pairing risk —
   strictly safer than the existing FrameEnd force-cycle,
   which stays as the queue guard.
2. **Book the draws.** Add a per-draw counter next to
   `CTR_GxSubmit` (or count draws in the heartbeat line), so
   the next flood is visible in the log *before* it is
   fatal, and print `gpuCmdBufOffset/gpuCmdBufSize` in the
   heartbeat alongside `gxsub`.
3. **Forensics, one line:** in `__wrap_svcBreak`, the port
   already logs before dying — including the three
   `gpuCmdBuf*` globals in that line would have made this
   dump's one unproven number (the exact offset) a log fact.
   Cheap; do it while the wrapper is open.
4. **Optional headroom, not a fix:** raising `C3D_Init`'s
   buffer from 0x40000 to 0x100000 bytes (256K words) moves
   the cliff ~4× and costs 768 KB of linear heap. Worth
   taking *with* item 1; alone it only postpones the same
   death to a bigger room.

No change is recommended to the staging ring: its size,
rewind policy, and combined-footprint reservation all
behaved as designed under the flood.

---

*Evidence index: dump 30 header/registers/code/stack as
parsed above; ELF disassembly of `GPUCMD_Add`
(0x47EAC0–0x47EBF8) and `__wrap_svcBreak`
(0x230FD0–0x231028); libctru `gpu.c:22–48`; citro3d
`effect.c:92–108`, `base.c:85,195–215,311–330`,
`drawElements.c:11–13`, `renderqueue.c:163–215`; port
`Gfx_CTR.cpp:96–200`, `Gfx_wrapper_CTR.cpp:521–620,728–862`;
`build17.log` lines 1526–1586.*
