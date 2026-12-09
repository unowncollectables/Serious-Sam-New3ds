# SERIOUS SAM — Build 43 design: the park is a wedged transfer engine, not a lost event

**Input:** B42 hardware logs (`build42.log` 2,745 lines, `build42-witness.log` 993 lines, `boot.log`), the B42 HEAL receipts, B35/B36 records, citro3d `renderqueue.c`, libctru `gxqueue.c`/`gspgpu.c`.
**Status:** source only (patch 50). Not compiled, not gated, not run.

## 1. What B42 proved

- F1 fired: 3 heal DMAs, `rc=0` each, `pend=1->1`, so no counted event ever arrived.
- The stuck entry is `type=3 args=14761c00,147bf800,00f00190,00f00190,00000008`: a **display transfer**, 400×240 in and out, **flags = 0x8 = `GX_TRANSFER_RAW_COPY(1)`**, RGBA8→RGBA8, both addresses in linear FCRAM (0x14…), not framebuffers.

## 2. Answering the brief's question: the GSP event thread and ring are alive

`vbt`/`vbb` are `C3D_FrameCounter(0/1)`. They are bumped only by citro3d's `onVBlank0/1` callbacks, which run **in `gspEventThreadMain`, after `popInterrupt()` takes a VBlank event out of the same 52-slot shared ring** that PPF and DMA events use. B42: `vbt` 590 → 22,788 over ~371 s, which is 59.8/s for the whole park. So for the entire session the event thread was running and the ring head was advancing. **A wedged ring head is falsified by data already in hand.** The PPF and DMA events were never *posted*, which means the commands never completed.

## 3. Conviction: the stuck command is the colour probe's known-answer raw copy

That exact call shape exists in one place in the tree: `Sam3DSColourKnownAnswer()` arm (1), `C3D_SyncDisplayTransfer(pSrc, GX_BUFFER_DIM(400,240), pDst, GX_BUFFER_DIM(400,240), RAW_COPY(1)|RGBA8→RGBA8)`, with both buffers `linearAlloc`'d. It runs on the shot thread immediately after colourB (`Sam3DSWitnessColourRun`). The log fits:

- `W31XF class=colourA pend=0->0` and `colourB pend=0->0` both printed. **`colourK1` never printed its after-line** (`Sam3DSShotXferNote(..., FALSE)`), and `W31COLOURK` is absent from B41 and B42. The shot thread entered K1 and never came back: it is parked in `gspWaitForPPF()` (renderqueue.c `C3D_SyncDisplayTransfer` out-of-frame path).
- The next sample (~4.7 s later) is `gxq=1/32` for the rest of the run, in both B41 and B42.
- **Why B39 to B42 and not earlier:** K1 was added in B36 (patch 43 C2 "B″"), but on B36's hardware run the colour arms never got a settled queue, so they never ran (verdict B36 §: "No W31COLOURB lines"). From B39/B40 on, the probe fires at gfx-init on a settled queue, so K1 runs on every boot, and every boot since has parked before frame one.
- **History repeating:** B35's RAW_COPY arm returned an all-zero buffer on hardware ("the transfer never landed"), and B35 then parked with `gxpend=1/32 lsub=disp`. Patch 43 ruled "**The RAW_COPY arm is REMOVED, not retried**", and then B″ reintroduced the same flags as a "known-answer" check.

**Mechanism (inference, stated as such):** flag bit 3 switches the transfer engine into TextureCopy mode, which takes its byte count and gap from the TextureCopy size/gap registers. GX command 4 (`GX_TextureCopy`) programs those registers; command 3 (`GX_DisplayTransfer`) carries no size field (gx.c: args are in/out/indim/outdim/flags only). So K1 runs TextureCopy with whatever size the register holds. B35 shows that it produces nothing, and B39 to B42 show it never signals PPF. The hardware-register detail is from 3DS documentation, not from source on disk. **The conviction does not depend on it:** the stuck entry is K1's, byte for byte.

**Why the heal DMAs vanished:** `gspSubmitGxCommand` only appends to the process's 15-slot command buffer in GSP shared memory and returns 0 (accepted, not executed). The GSP module works through that buffer in order. With the PPF transfer never finishing, nothing behind it starts, so the DMA never ran and no DMA event was ever posted. `rc=0` plus no event fits exactly.

## 4. Route: (b) prevention, by removing the submitter

Recovery would mean resetting a hung transfer engine from userland (writing GPU registers through `GSPGPU_WriteHWRegs`). Doing that under a GSP module that believes a command is in flight is not something I can argue safe from source. The command is a diagnostic that, in patch 43's own words, "nothing depends on". **Remove the call.** Once K1 is removed, the only remaining shot-thread transfers are colourA/colourB (PPF, `RAW_COPY(0)`), which retired cleanly on four hardware boots (`pend=0->0`). No other `RAW_COPY(1)` exists in the tree (grep-verified).

## 5. Safety

The change removes one call. Nothing reads its result, and the function stays compiled but unused (`__attribute__((unused))`). The B41 gate and B42 heal stay in as fallbacks; on a healthy boot neither prints.

## 6. Named falsifiers (`build43.log` / witness)

- **G1 (design wrong):** any `B41 FIRSTBEGIN ... not settled` or `B42 HEAL` line on a TFE boot. Something else still leaves the queue short before frame one.
- **G2:** a `B42 HEAL` stuck entry that is *not* type 3 with flags 0x8 names a different culprit; read its type and args.
- **G3 (the win):** `engframes>0`, `frames>0`, and the menu on Nate's screen. Anything after that, such as the world texture question, the registry, or the HUD, becomes reachable for the first time since B38.
- Witness: colourA/colourB `W31XF` lines present, **no** `colourK` lines.

## 6b. Item 2: no shot-thread GX after the first frame (the next wall, pre-empted)

The witness shot thread submits GX through `C3D_SyncDisplayTransfer` for stills (every ~5 s while frames flow), video, the colour bars, and SAMPLERCHK. citro3d is not thread-safe. That call reads the global `inFrame` and then does one of two things:
- **Main thread mid-frame:** it runs `C3D_FrameSplit` on the *main thread's* command buffer and adds to its queue.
- **Main thread between frames:** it runs `C3Di_SafeDisplayTransfer`, which Stop+Clears the one shared queue (`gxCmdQueueClear` zeroes numEntries/curEntry/lastEntry with no lock).

The guard (`Sam3DSWitnessWaitFrameClosed` then the transfer) is check-then-act, so the main thread can open a frame in between. Once B43 produces frames, that race fires about every 5 seconds. B36, the last build to run the loop on hardware with the shot path live, parked in-game with a stuck **type=1 command list** (B36 verdict §, slotidx=2), which is the in-frame half of this race.

**Change (final form):** `Sam3DSShotGxAllowed()` sits at the top of both capture funnels (`Sam3DSShotXfer565`, `Sam3DSWitnessCaptureTopRGBA8`) and **always refuses**, logging `W31SHOTGX off` once. An earlier draft kept the gfx-init colour arms A/B, but they race the main thread's first `C3D_FrameBegin`: both threads run WaitAndClear/Stop/Clear on the one queue, and the entry check cannot be made atomic from outside citro3d. **Invariant for B43: only the main thread ever calls citro3d/GX.** It was verified by grep: every remaining GX submit site is either main-thread (frame path, the B42 heal) or unreachable (park probe, disabled). **Cost, named:** no gfx-init colour census, no witness stills, video, bars census or SAMPLERCHK readback after the first frame. The text stream (W31/W31LIVE) is unaffected. Restoring pictures properly means having the main thread perform the capture at frame end. That is a separate build.

**Falsifier H1:** a park after frames flow with `gxpend` pinned, and `W31SHOTGX off` present with no `W31XF` after it. The second submitter is then acquitted, and the cause is in main-thread code.

## 6c. Item 3: the park-probe kick is disabled

`Sam3DSWitnessParkProbe` fires from the sampler thread when the engine dwells 2 s or more, which happens during loads and long ticks. It calls `gxCmdQueueAdd`+`gxCmdQueueRun` on citro3d's queue, which makes the sampler a third GX submitter racing the main thread. On B36 hardware it showed up as `pend=3->4 outcome=added` in the terminal park. It also cannot heal anything (B42 design §2.3). Its call site is now `if( FALSE && ...)`, so it never fires. The W31SLOT census it printed goes with it.

## 6d. Item 4: the flat world may be a gate memory-mode artefact (memory receipt added)

**Observation:** the B41 gate log has **159 `C3D_TexInit ... failed` lines**, nearly all during the world load, including large world textures: 4×512×512×1, 3×512×512×7, 35×256×512, 12×256×256×6, 66×64×64×4. A texture whose `TexInit` fails stays `bAllocated=FALSE`, and `CTR_EmitState` then draws it **untextured** (`bTextured` false: primary colour only), which is a flat per-polygon slab. B40's conviction log saw the same failures (19 of 48 SHDCENS shadow rows, ~147 per run) and set them aside as "emulated linear-heap exhaustion".

**Why the heap would differ (inference; the new receipt settles it):**
- The port does not set `__ctru_heap_size` or `__ctru_linear_heap_size`, so libctru's `__system_allocateHeaps` auto-splits whatever the process was granted.
- **Under the CIA's 178 MB grant** (RSF `SystemModeExt: 178MB`), the split works out to app heap capped at 96 MiB and the excess spilled to linear, which is **about 75 MB linear (≈ remaining − 96 MiB)**.
- **The Azahar gate boots the `.3dsx`** (`azahar-visual-gate.sh --rom …3dsx`; the research doc already notes a .3dsx "inherits its host's mode"). Under a default 64 MB application grant the same code gives 24→32 MB, so **about 32 MB linear**.
- Every texture is RGBA8 with a full mip chain, all from linear. 32 MB runs out mid-level. The gate log's failed requests total about 34 MB, which fits inside the extra ~43 MB the CIA gets.
- This fits the timeline: B38's TSFIX stopped textures being stripped to 1×1, which multiplied texture memory, and the world went from 1×1 average-colour flat to allocation-failure flat.

**Verified from Azahar source** (`src/core/loader/loader.h`, `LoadKernelMemoryMode`): a loader with no exheader (the .3dsx loader has no override) returns `MemoryMode::Dev1` = 96 MB app memory, with New-3DS caps `Legacy`. The CIA's NCCH exheader carries the 178 MB `NewDev1` grant. Nate boots the CIA.

**Gate fix landed:** `tools/azahar-visual-gate.sh` now takes `--rom <.cia>`. It installs the CIA into the run's emulated SD, boots the installed NCCH content (so the exheader memory mode applies), and forces `is_new_3ds=true`. A `.3dsx` boot prints a warning that its in-world frames are not evidence. Untested here (no Azahar in this environment). If Azahar refuses to boot the `.app` path, boot the installed title from Azahar's game list instead.

**Receipt (cheap, no hardware needed to read):** `SAM3DS B43 MEM heap=… linear=… linfree=… vramfree=…` at gfx-init, and `SAM3DS B43 MEMFAIL linear=… linfree=…` on the first 4 `TexInit` failures.

**Falsifier M1:** the gate's MEM line shows linear ≈ 75 MB (same as the CIA should). The memory-mode explanation is then dead, and the failures are real exhaustion or fragmentation that will also hit hardware.
**If M1 does not fire** (gate linear ≈ 32 MB): the gate should boot the CIA's memory mode, not the bare .3dsx, before any world verdict. Separately, the hardware run's MEM and MEMFAIL lines tell whether the CIA has headroom.

## 6e. Item 5: witness linear buffers are allocated on the main thread

libctru's linear allocator (`source/allocator/linear.cpp`: one static `MemPool`, **no lock**) is not thread-safe. The shot thread allocated its staging buffers lazily on its first capture (`Sam3DSWitnessShotEnsureBuffers`, `Sam3DSWitnessProbeStageEnsure`, the video pair). That capture is the gfx-init colour probe, which runs **while the main thread's TSFIX reload is calling `C3D_TexInit` → `linearMemAlign` on the same pool**. Two threads mutating one unlocked free-list can corrupt it silently, causing later allocation failures or overlapping blocks. **Change:** `Sam3DSWitnessInit` (main thread, before either witness thread is created) now performs all of those allocations, so the lazy paths only ever see non-NULL pointers. Cost: ~0.4 MB of linear, allocated up front instead of later.

## 6f. Item 6: TouchKB no longer steals button edges from SDL

SDL's n3ds backend owns `hidScanInput` (`N3DS_PumpEvents`), and its joystick driver turns `hidKeysDown`/`hidKeysUp` (edges since the *previous* scan) into button events. B40's KEYS arbitration added a **second `hidScanInput()` every frame** in `TouchKB_Frame`. Any press or release landing between SDL's pump and that line had its edge consumed there and never reached SDL, which means **randomly lost presses and stuck buttons on real hardware**. (The B41 audit flagged this as behavioural and left it.) Azahar's gate drives input in a way that can mask it. **Change:** TouchKB reads `hidKeysHeld()` from SDL's latest scan and edge-detects SELECT itself. It is read-only, so SDL's edges are untouched. `TouchKB3DS.cpp` compiles for ARM11.

**Falsifier T1:** SELECT no longer toggles the keyboard overlay in menus. That would mean the held mask is stale at this point in the loop, and the next step is to move the check to just after the pump.

## 7. Knowledge-spend

**Spends:** B42 HEAL receipts (stuck-entry type and args), vblank counters as event-thread liveness, B35 arm-B zero result, patch 43's removal ruling, B36's never-ran record.
**Not touched:** the main-thread capture redesign (deferred), the B41 gate and B42 heal (kept as fallbacks), colourA/B arms, the world fetch-span question, and every held item in patch 48's register.
