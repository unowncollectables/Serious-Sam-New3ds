# Sam Build 3 — Luma crash analysis (dump 21), Dec 3, 2026

Analyst pass on `crash_dump_00000021.dmp` (692 B, from Nate's hardware,
Build 3 = sam3ds-BUILD3-178.cia, title ID 0x00040000053A0400 /
CTR-P-SAM4 — confirmed from the dump's additional-data section:
process "Serious ", title word 0x053A0400). Companion files:
`build3-6da4e524.log` (engine log, ends at the prefs-adjustment line),
`boot-d9226a3e.log` (all 12 boot markers, C0-ctor → M12-gfxinit).

**Blocker note (same pattern as Build 1→2):** during this session the
sam-3ds-port tree again failed a runtime execution-risk check. Under
that notice this pass is read-only: dump parsed, sources read, Build 4
fully specified — but NOT built/packaged/pushed, and the dump was NOT
symbolicated against the Build 3 ELF. One approval from Nate
("process the Sam tree: symbolicate + build + push Build 4") unblocks
the mechanical chain, and the symbolication step (§4) runs FIRST,
before the fix bundle is finalised — exactly the Build 2 flow.

## 1. Dump parse (Luma3DS exception dump, format v1.3)

Header (10 u32, 40 B): magic `0xDEADC0DE`/`0xDEADCAFE`, version 1.3,
processor 11 (ARM11), word[4] = 2, total size 692, register dump 92 B
(23 u32), code dump 96 B, stack dump 448 B, additional data 16 B.
Sections sum exactly: 40 + 92 + 96 + 448 + 16 = 692. (The stack dump
is 448 B here vs 40 B in dumps 17/18 — a deep, real call chain this
time, vs Build 1's near-empty stack.)

Register dump (same calibrated layout as dumps 17/18 —
r0–r12, sp, lr, pc, cpsr, then fault/FPU words):

| Reg | Value | Note |
|-----|-------|------|
| r0 | 0x00000000 | = svcBreak argument 0 (USERBREAK_PANIC) — see §2 |
| r1 | 0x08007E58 | pointer into the faulting thread's stack |
| r2 | 0x00000020 | 32 |
| r3 | 0x00000020 | 32 |
| r4 | 0x005ACB18 | in-image (.data/.bss range) — also in r12 |
| r5 | 0x1F300000 | VRAM address (PICA VRAM aperture 0x1F000000–0x1F600000) |
| r6 | 0x00000000 | |
| r7 | 0x255F24FF | data-shaped word (packed colour/fields) |
| r8 | 0x00587034 | in-image; a .data cluster (0x586F48–0x587084) recurs on the stack |
| r9 | 0x004D3DD8 | in-image |
| r10 | 0x00000000 | |
| r11 | 0x00587028 | in-image, 12 B below r8 |
| r12 | 0x005ACB18 | = r4 |
| sp | 0x08007E40 | app-memory stack |
| lr | 0x0047D2D0 | in-image return address — the svcBreak caller's neighbourhood |
| pc | 0x00488264 | **= `svc 0x3C` = libctru `svcBreak`** — see §2 |
| cpsr | 0x68000010 | user mode |

The word after cpsr reads 0x0000082C (bit pattern: write + external
abort if read as a DFSR) and the tail words are float-shaped
(0x7FFF3CDD, 0xEEF47A60 ×2). In a svcBreak dump these slots are NOT a
reliable fault record — a break is not a memory fault, and no FAR is
carried. The load-bearing evidence is the PC identification in §2;
the DFSR-shaped word is reported for completeness and deliberately
not built on.

Stack dump in-image words (call-chain candidates, in stack order):
0x47CF28 (libc-range, near LR), 0x3E4590, 0x555A84, 0x231338,
0x55E968, 0x55EE68, 0x5369EC, 0x4D5B68, 0x5B4F8C, 0x234654, 0x234720,
0x3E5D78, 0x4A3680, plus VRAM words 0x1F000000 / 0x1F05DC00 /
0x1F300000 (render-target colour base, colour+0x5DC00 = depth base,
and r5's address). All resolve against the Build 3 ELF in §4's step.

## 2. PC identification — the code-dump window calibration

The Luma code dump's anchor was calibrated against KNOWN ground truth
from dumps 17/18: in dump 17, the ELF-proven `SDL_main` prologue
(`push {r4–r8, lr}` = 0xE92D41F0) sits at code-dump offset 76 and the
ELF-proven faulting instruction (`ldr r2, [r1]` = 0xE5912000) at
offset 92. So the window is **[PC−92, PC+4)** — PC is the LAST word of
the dump, not the centre. (A centred reading of dump 21 would put PC
on a `str r1, [r3]` inside an SVC stub with r3 = 0x20 — a combination
that cannot produce the recorded fault pattern, and the calibration
rules it out anyway.)

Applied to dump 21 (base = 0x488264 − 92 = 0x488208), the window is a
perfectly coherent stream of libctru SVC stubs in ascending order, and
every stub's identity AND shape was verified against the installed
libctru's own `svc.o`:

| Addr | Stub | Shape in dump | libctru truth |
|------|------|---------------|----------------|
| 0x488208 | svc 0x28 | plain | svcGetSystemTick — plain ✓ |
| 0x488210 | svc 0x2D | push/pop/store | svcConnectToPort (Handle* out) ✓ |
| 0x488224 | svc 0x32 | plain | svcSendSyncRequest ✓ |
| 0x48822C | svc 0x37 | push/pop/store | svcGetThreadId (u32* out) ✓ |
| 0x488240 | svc 0x38 | push/pop/store | svcGetResourceLimit (Handle* out) ✓ |
| 0x488254 | svc 0x39 | plain | svcGetResourceLimitLimitValues ✓ |
| 0x48825C | svc 0x3A | plain | svcGetResourceLimitCurrentValues ✓ |
| **0x488264** | **svc 0x3C** | **plain — PC is HERE** | **svcBreak** ✓ |

**Conclusion: the process was not killed by a wild pointer. It called
`svcBreak(0)` — USERBREAK_PANIC — i.e. something on the first-frame
path deliberately aborted**: an `abort()`/`assert()`/terminate chain,
or one of libctru's own "impossible condition" svcBreak guards
(libctru.a callers of svcBreak include `GPUCMD_Add`, `gxCmdQueueAdd`,
`gxCmdQueueClear`, `ERRF_ExceptionHandler`; release libcitro3d.a has
exactly one, in `C3D_RenderTargetDelete`, not in play here). r0 = 0
is the PANIC break type (ASSERT would be 1). No engine-log line
precedes the death because assert/abort diagnostics go to stderr,
which on this CIA goes nowhere we can see — the engine log is a
different channel. That also explains why the log ends cleanly at a
print boundary with no partial line.

## 3. Localisation — what runs after the log's last line

The log ends inside `StartNewMode` (SeriousSam.cpp:1899): the last
line, "No matching preferences found! Automatic adjustment disabled!",
is `ApplyGLSettings(FALSE)` returning via GLSettings.cpp:139.
Everything before it is exonerated by the log itself — including,
importantly, the renderer's first frame begin: `InitDriver_CTR` ran
during the display-mode set (the "* CTR context created" print,
Gfx_CTR.cpp), and `SetCurrentViewport_CTR` immediately called
`CTR_BeginFrame()` → `C3D_FrameBegin` + `C3D_FrameDrawOn` +
`C3D_RenderTargetClear(CLEAR_ALL)` all executed BEFORE the prefs
print. Clears and frame-begin are therefore proven on hardware.

What remains between the last log line and the crash (source order):

1. `StartNewMode` tail: `_pTimer->GetRealTimeTick()` — trivial.
2. `Init()` tail (SeriousSam.cpp:802–872): first-started flag,
   `HideSplashScreen()` (SDL stub, documented fail-soft in Phase 1),
   `StartNextDemo()` — **exonerated by source**: with patch 08/F4's
   compiled-in `sam_bAutoPlayDemos = FALSE` it returns immediately
   (SeriousSam.cpp:346–349).
3. The main loop's first iteration → `DoGame()` (SeriousSam.cpp:935):
   `_pNetwork->GameInactive()`, then the first real frame:
   - `pdp->Lock()` → `SetCurrentViewport_CTR` (frame already open);
   - `pdp->Fill(C_dGREEN|CT_OPAQUE)` → CTR arm → `CTR_ClearColor`
     (same RenderTargetClear call already proven — low risk);
   - `pdp->FillZBuffer(ZBUF_BACK)` → `CTR_ClearDepth` (same);
   - **`DoMenu(pdp)` — the first menu render: the first
     `UploadTexture_CTR` calls (menu font, background, button art)
     and the first `ctr_DrawElements` submissions of the port's
     history;**
   - `PrintDisplayModeInfo()` → `PutText` with the display font
     (more uploads/draws);
   - `_pGame->ConsoleRender(pdp)`;
   - `pdp->Unlock()` → `SwapBuffers` → `CTR_EndFrame()` →
     `C3D_FrameEnd(0)` — also a first-ever call in this window.

The crash window is therefore: **the first menu frame's upload/draw/
present work** — all of it new Phase 2 code or first-time-through
citro3d paths, none of it previously executed on hardware.

## 4. Ranked causes

1. **An abort-class death inside the first menu frame's GPU work —
   most likely the first `ctr_DrawElements` submission or the first
   `C3D_TexLoadImage` DMA** (Gfx_wrapper_CTR.cpp). First execution of
   the staging ring + BufInfo + DrawElements path and of the texture
   DMA path; libctru's GX/GPUCMD layer svcBreaks on command-queue
   invariant violations instead of returning errors, which matches a
   death with no fault address and no log line. LR (0x47D2D0, libc
   range) + the stack chain will confirm or kill this in one
   addr2line pass (§5, step 0).
2. **Heap corruption from `CTR_SwizzleLevel` surfacing as an abort in
   a later allocation during the same frame.** The swizzle trusts
   `C3D_TexCalcLevelSize` to agree with our staging dims
   (pixLW/pixLH); the tile loop is bounded by the destination size,
   but if citro3d's level size ever exceeds the staging extent the
   loop writes past the heap buffer, and newlib's malloc detects the
   corruption on a subsequent alloc/free in the same frame → abort →
   svcBreak. Fits "dies a little into the frame, not at the first
   call".
3. **An uncaught engine exception (`throw char *`) in the first menu
   render** — SE1 throws `char*` on asset-load failures, and
   `DoGame`'s frame body has no handler at that level; an uncaught
   throw reaches `std::terminate` → `abort` → svcBreak. The menu's
   first render loads/binds several assets for the first time.
4. **A libc-level `assert()`** in first-frame stdio/malloc/string
   work (message lost to stderr, then abort). Indistinguishable from
   (1)/(3) until Build 4's capture hooks land — which is precisely
   what they are for.
5. **Ruled out:** argv/SDL/console/filesystem (Build 2-proven; full
   log + all markers present), StartNextDemo/autoplay (source
   no-op), frame-begin and hardware clears (executed pre-prefs
   during the mode set), CPU writes into VRAM texture memory (the
   design never does them — heap staging + `C3D_TexLoadImage`; and a
   recurrence of the JK Build 4 fault would be a permission-fault
   data abort, not a svcBreak), the prefs module itself (its print
   is the log's last complete line and its remaining path is a
   `return`).

## 5. Build 4 — specified, NOT built (approval blocker, §0)

Step 0 (on approval, before finalising the fix): symbolicate dump 21
against the Build 3 ELF (`arm-none-eabi-addr2line` on LR 0x47D2D0 and
the §1 stack chain). If the chain names a specific function, the fix
bundle absorbs it and this analysis gets an addendum — the Build 2
pattern.

Patch 09 — first-frame markers + death capture (the Build 2
boot-marker philosophy extended into the renderer):
- Flush-per-line markers (CPrintF already flushes per call on this
  port) at: Init-return, first `DoGame` entry, `pdp->Lock`,
  Fill, FillZBuffer, `DoMenu` enter/exit, first `UploadTexture_CTR`
  (with texture dims/levels), first `ctr_DrawElements` (with vertex/
  index counts), `PrintDisplayModeInfo`, `ConsoleRender`,
  `Unlock`/SwapBuffers, and frame-2 entry. The last marker before a
  death names the call — no third silent crash is possible.
- A strong `__assert_func` override (newlib calls it as a weak
  symbol) that writes file/line/expression into the engine log with
  fflush, then chains to the stock abort path; plus a
  `std::set_terminate` hook installed at the M1 marker that logs a
  terminate banner before aborting. If the death is an assert or an
  uncaught exception, Build 4's log NAMES it instead of dying mute.

Patch 10 — fix bundle (mechanism-level, evidence-ranked):
- F1 (cause 2): swizzle hardening — bound the tile loops by BOTH the
  destination size and the staging extent; cross-check
  `C3D_TexCalcLevelSize` against the staging byte count before
  swizzling and, on mismatch, log + upload level 0 only; add a heap
  canary word after the staging buffer and verify it post-swizzle
  (a stomp becomes a named log line, not a later abort). Also log
  (don't silently return) on the malloc-failure exits in
  `UploadTexture_CTR`.
- F2 (cause 1): first-submission conservatism — call
  `C3D_FrameSync()` once after the first `C3D_TexLoadImage` batch and
  once after the first `C3D_DrawElements`, gated to the first frame
  only (zero steady-state cost); if a queue invariant was being
  tripped by async overlap, this serialises the exact window.
- F3 (cause 3): wrap `DoMenu(pdp)` and the `PrintDisplayModeInfo()`
  call in `DoGame` in a `try/catch (char*)` that logs the error
  string and skips the menu for that frame instead of terminating
  the process — behaviour-preserving for every non-throwing path.
- Whatever step 0's symbolication adds.

Packaging: title slot CTR-P-SAM5 (0x00040000053A0500), installs
alongside Builds 1–3; engine log `build4.log`; banner "SAM3DS
BUILD 4"; boot markers unchanged. Test card: same as Build 3's
(install, data folder unchanged, launch; menu visible? text legible?
upright or rotated? red/blue swapped? D-pad/A navigation?) plus
"don't open Video options", and send back `boot.log` + `build4.log`
+ any new dump.

## 6. Nate's retest (once Build 4 is built)

Install the Build 4 CIA, data folder unchanged, launch, ~2 minutes.
Send back both `sdmc:/sam3ds/boot.log` and `sdmc:/sam3ds/build4.log`
plus any new crash dump — delete nothing. If it dies again, the last
marker + any assert/terminate line in build4.log names the exact call
or condition; that is the designed worst case.

## Addendum — step-0 symbolication (Build 4 pass, Dec 3, 2026)

Dump 21 resolved against the Build 3 ELF (backed up as
`phase2/runs/ssam-tfe-BUILD3.elf` before any rebuild):

| Addr | Resolution |
|------|-----------|
| PC 0x488264 | libctru `svcBreak` stub (svc 0x3C) — as established in §2 |
| LR 0x47D2D0 | **`gxCmdQueueAdd` +0xe8, gxqueue.c:66 — the `numEntries == maxEntries` full-queue guard's svcBreak** |
| 0x47CF28 | `submitGxCommand`, gx.c:29 |
| 0x3E4590 | `C3D_FrameBufClear`, citro3d framebuffer.c:93 (via GX_MemoryFill) |
| 0x231338 | `DoGame()` +0xf0 — disasm-proven: the instruction after `bl CDrawPort::Fill(...)`, itself right after the virtual `pdp->Lock()` call — **DoGame's first menu-frame Fill** |
| 0x234654 / 0x234720 / 0x3E5D78 | CommonMainline / SDL_main / main (SDL_n3ds_main.c:41) |
| 0x555A84, 0x55E968, 0x55EE68, 0x5369EC, 0x4D5B68 | data words on the stack (string/object pointers), NOT return addresses — no hidden frames |

**Verdict: ranked cause #1 CONFIRMED in kind, refined in detail.** The
death is libctru's GX command-queue-full guard: citro3d's queue holds
**maxEntries = 32** (base.c:91) and `numEntries` is only reset inside
`C3D_FrameBegin` (via C3Di_WaitAndClearQueue). The queue was already
full when DoGame's first Fill → CTR_ClearColor →
C3D_RenderTargetClear → C3D_FrameBufClear → GX_MemoryFill submitted
one more entry. It was NOT a texture DMA and NOT a draw submission —
a clear found the queue full, so the accumulation happened under a
frame that never got its FrameBegin clear. Contributing design flaw
in our glue: `CTR_BeginFrame` **discards C3D_FrameBegin's return
value** — if citro3d is still in-frame (returns FALSE), our
CTR_bInFrame desyncs from citro3d's inFrame, the queue never clears,
and submissions accumulate across engine frames until the guard
fires. (The exact accumulation path — which submissions filled the
32 slots — is what Build 4's F1 markers + per-frame submission
counters will name if it ever recurs.)

**Step-0 fix folded into patch 10 as F0** (see 09-10-build4.md
execution notes in phase2/work-log.md): CTR_BeginFrame honours
C3D_FrameBegin's return — on FALSE it logs `SAM3DS F1
beginframe-false`, force-recovers (C3D_FrameEnd + one retry), and
only sets CTR_bInFrame on success; CTR_ClearColor/CTR_ClearDepth log
their first-frame submissions under the F1 markers.
