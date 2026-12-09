# SERIOUS SAM — B37 spend 2 (E2 wedge split): instrument design

**Date:** Dec 7, 2026. **Kind:** DESIGN ONLY — paper, no code
changed, no build. Draft code below is ready to paste when the
B37 brief authorises it.
**Sources read:** `phase2/b37-mechanism-research.md` §E2;
libctru source `~/workspace/toolchain/src/libctru/libctru/`
(`source/services/gspgpu.c`, `source/gpu/gx.c`,
`source/gpu/gxqueue.c`, `include/3ds/services/gspgpu.h`,
`include/3ds/gpu/gx.h`, `source/gfx.c`,
`source/synchronization.c`); citro3d source
(`source/base.c`, `source/renderqueue.c`,
`source/framebuffer.c`); the linked library actually shipped
(`/opt/devkitpro/libctru/lib/libctru.a`, symbol-checked with
`arm-none-eabi-nm`); the B37 tree
(`phase2/build37/Sources/Engine/Graphics/Gfx_CTR.cpp` — the
park-probe region is byte-identical to build36's, same line
numbers).

---

## 0. Where the B36 park probe lives, and how classification triggers

Everything is in **one file**:
`Sources/Engine/Graphics/Gfx_CTR.cpp` (the Witness client is
compiled into the engine, not a separate TU).

- **Sampler thread:** `Sam3DSWitnessSamplerProc` (line **2488**),
  created at line **2892** (`threadCreate`, core 2 if granted
  else 1, caller's priority). It samples the witness cell every
  250 ms.
- **Park classification:** inside the sampler loop,
  `bParked = (iEngDwellMs>=1000)` (line 2672) drives the
  heartbeat/shot logic; the **probe classification** is the
  stricter line **2795**:

  ```c
  if( iEngDwellMs>=2000 && !Sam3DS_bParkProbed) {
    Sam3DSWitnessParkProbe( tmNowMs);
    ... W31SHOTSTAT ...
  }
  ```

  i.e. engine layer still for ≥ 2 s, once per episode.
  `Sam3DS_bParkProbed` re-arms only on the live edge (line
  2661, when the engine layer proves live again), so each
  episode gets exactly one probe pass.
- **The probe:** `Sam3DSWitnessParkProbe` (line **2425**):
  reads `curEntry/numEntries/lastEntry` raw off the citro3d
  queue via the existing `extern gxCmdQueue_s __C3D_Context;`
  trick (line 134 — the queue is member 0 of the citro3d
  context), copies `entries[lastEntry % maxEntries]`, adds ONE
  DMA kick entry via `gxCmdQueueAdd` + `gxCmdQueueRun`
  (lines 2460–2461), sleeps 250 ms, re-reads pending, and
  prints the `W31PARK probe=kick …` line (printf at line
  **2472**, format string line 2473). A second outcome line
  (`paid-but-parked` / `no-complete`) follows 1 s later at
  line 2817 in the sampler loop.

**How the three B37 instruments slot in:** all three live
inside `Sam3DSWitnessParkProbe`, in this order, all before
the function returns:

1. **Module-header read** — with the existing raw queue reads
   (lines 2448–2456), *before* the kick is added. (The kick's
   `gxCmdQueueRun` can call `gspSubmitGxCommand`, which
   rewrites the module header; a post-kick read would price
   our own submission, not the wedge.)
2. **Full outstanding-slot dump** — immediately after the
   existing single-slot copy (line ~2456), *before*
   `gxCmdQueueAdd` (line 2460) appends the kick and mutates
   `numEntries`.
3. **Immediate-mode PPF probe** — *after* the existing
   `W31PARK probe=kick` line prints (so the B36-comparable
   line keeps its shape and position, extended only by the
   two new fields from instrument 1), still inside the same
   park episode. It reads its own `lastEntry` baseline
   immediately before submitting, so the kick's payment (if
   any) cannot contaminate the before/after pair.

**Sampler-safety invariant:** the sampler thread must never
park itself. Every new wait is bounded: the only blocking
call added is `LightEvent_WaitTimeout(..., 2 s)` (§3). The
header read and slot dump are plain memory reads. The
registration IPC in §1 happens at *arm time* on the healthy
path (top of the sampler loop, once), never first at a park.

---

## 1. Instrument 1 — GSP module header read

### 1.1 The threadId answer

There is exactly **one** interrupt-relay-queue registration
per process, and citro3d's queue submits through it:

- `gspInit()` (`gspgpu.c:157`) is refcount-guarded
  (`AtomicPostIncrement(&gspRefCount)`, line 160) and calls
  `GSPGPU_RegisterInterruptRelayQueue(gspEvent, 0x1,
  &gspSharedMemHandle, &gspThreadId)` exactly once
  (line 176). It stores the results in the file-statics
  `gspSharedMem` / `gspThreadId` (lines 21–22).
- The caller is `gfxInit()` (`gfx.c:141`), i.e. whichever of
  SDL's n3ds backend (`gfxInitDefault`) or the game-select
  screen (`gfxInit`, GameSelect3DS.cpp:518) runs first, on
  the **main thread**. Every later `gfxInit`/`gspInit` call
  is a refcount no-op. *Which* thread called it does not
  matter: the ID is a process-global, not a per-thread
  value.
- citro3d never registers anything. `C3D_Init`
  (`base.c:76`) only builds its `gxCmdQueue_s` (32 entries,
  `base.c:94–95`) and binds it (`renderqueue.c:120–122`:
  `GX_BindQueue`, `gxCmdQueueRun`). Submission funnels
  through `gxCmdQueueDoCommands` (`gxqueue.c:11–20`) →
  `gspSubmitGxCommand(entry->data)` → the statics above.
  **So the header the queue uses is at
  `gspSharedMem + 0x800 + gspThreadId*0x200`, where
  `gspThreadId` is the process's sole registration ID** —
  assigned by the GSP module in registration order, and
  since libctru's registration is the first (and only
  pre-existing) one in the process, it is ID **0** in
  practice. The design below does not hard-code 0; it
  derives the ID by elimination (§1.3) and prints its
  working in an arm line so a wrong derivation is visible
  in the log before any park.

### 1.2 What is NOT callable/readable from the app

- **`gspSharedMem` and `gspThreadId` are `static` in
  gspgpu.c and are NOT exported.** No header declares them
  (contrast `csndSharedMem`/`hidSharedMem`, which *are*
  `extern` in their headers). Verified against the library
  Sam actually links — `/opt/devkitpro/libctru/lib/
  libctru.a`, `gspgpu.o`: both symbols are local `b`
  (BSS, lowercase = local binding). An
  `extern void *gspSharedMem;` in app code will **not
  link** (the B24 `extern gxCmdQueue_s __C3D_Context;`
  trick works only because that symbol is a global in
  citro3d). Do not attempt it.
- Sam links devkitPro's **prebuilt** libctru
  (`build-cia-build36.sh:41` sets `DEVKITPRO=/opt/
  devkitpro`); `~/workspace/toolchain/src/libctru` is the
  reference source checkout, not a build input. So "just
  add an accessor to libctru" is a toolchain change, not
  an app change (kept as fallback Route B, §1.4).

### 1.3 Route A (primary): the app registers its own relay queue and maps the same block

`GSPGPU_RegisterInterruptRelayQueue` **is** exported
(`gspgpu.h`, implemented `gspgpu.c:594`) and callable from
app code — it issues its IPC over libctru's existing
`gsp::Gpu` session handle. A second registration from the
same process returns (a) a handle to the **same** shared
memory block and (b) our own new thread ID. Mapping that
handle read-only in our own address space (the exact
`mappableAlloc` + `svcMapMemoryBlock` sequence `gspInit`
itself uses, `gspgpu.c:186–187`) gives us the whole 0x1000
page, including libctru's command-buffer header at
`+0x800 + itsTid*0x200`. We never submit through our
registration, never wait on its event, and never
unregister (process exit cleans up). Its only cost is one
extra relay queue the GSP module also posts interrupts
to — the same thing every additional homebrew GSP user
in a process does.

Identification of libctru's slot: registrations are
numbered densely from 0 in registration order, and
libctru's is the only one predating ours, so
`itsTid = (myTid == 0) ? <impossible — flag it> : myTid-1`
in every reachable case reduces to: ours will be 1,
libctru's is 0. The arm code nevertheless **scans and
prints all four header words** the page can hold
(`0x800 + tid*0x200`, tid 0..3) plus `mytid=` in a one-time
`W31GSPARM` line, and latches `itsTid` as the tid ≠ myTid
whose header is *plausible* (totalCommands ≤ 15 — the
module's own cap, `gspgpu.c:442`) preferring the lowest
such tid. If the scan is ambiguous the line shows it and
the park line prints `modidx=-2 modtot=-2` (unlatched)
rather than a confident wrong number.

Arm placement: a `Sam3DSGspArmIfNeeded()` call at the top
of each sampler-loop iteration (before the 250 ms sleep is
fine too — pick the top of the loop body, right after the
`while( !Sam3DS_bWitnessStop)` opens, ~line 2555). It is a
flag check after first success; before first success it
retries once per 250 ms sample. Arming requires `gspInit`
to have already run (the IPC needs the session handle);
the sampler is created after graphics init, and the retry
makes even a racy start self-healing. All arming happens
while the engine is healthy — by the time any ≥2 s park
classifies, the map has been live for seconds.

#### Draft code — declarations (paste beside the B36 probe statics, after line 2423)

```c
/* SAM3DS B37 (E2 instrument 1): the GSP module's own command-
 * buffer header for the queue citro3d submits through.
 * gspSharedMem/gspThreadId are statics inside libctru's
 * gspgpu.c -- local symbols in the linked libctru.a, NOT
 * linkable from the app (nm-verified). But
 * GSPGPU_RegisterInterruptRelayQueue IS exported: a second
 * registration from this process returns a handle to the
 * SAME shared-memory block plus our own thread id. Map the
 * block ourselves (the mappableAlloc+svcMapMemoryBlock
 * sequence gspInit uses) and read libctru's slot by
 * elimination: registrations are numbered densely from 0,
 * libctru's is the only one predating ours. We never submit
 * through our registration and never wait on its event. */
static void    *Sam3DS_pGspShm       = NULL;  // our mapping of the GSP shared block
static Handle   Sam3DS_hGspShm       = 0;
static int      Sam3DS_iGspMyTid     = -1;    // our registration's id
static int      Sam3DS_iGspQueueTid  = -1;    // libctru's id (the citro3d queue's)
static BOOL     Sam3DS_bGspArmTried  = FALSE;

static void Sam3DSGspArmIfNeeded( void)
{
  if( Sam3DS_pGspShm!=NULL || Sam3DS_bGspArmTried) return;
  Sam3DS_bGspArmTried = TRUE;   // one attempt per sampler start is
                                // enough in practice; the park path
                                // re-arms if this failed (see below)
  Handle hEvent = 0;
  if( R_FAILED( svcCreateEvent( &hEvent, RESET_ONESHOT))) return;
  u8 bTid = 0xFF;
  Handle hShm = 0;
  Result rc = GSPGPU_RegisterInterruptRelayQueue(
                hEvent, 0x1, &hShm, &bTid);   // flags 0x1: same as gspInit
  svcCloseHandle( hEvent);   // we never wait on it; the registration
                             // itself is what we needed. (If a future
                             // libctru/GSP build requires the event to
                             // outlive the registration, keep the handle
                             // in a static instead -- the W31GSPARM line
                             // below is the canary either way.)
  if( R_FAILED( rc) || bTid==0xFF) return;
  void *pMap = mappableAlloc( 0x1000);
  if( pMap==NULL) return;
  if( R_FAILED( svcMapMemoryBlock( hShm, (u32)pMap,
                MEMPERM_READ, MEMPERM_DONTCARE))) {
    mappableFree( pMap);
    return;
  }
  Sam3DS_pGspShm    = pMap;
  Sam3DS_hGspShm    = hShm;
  Sam3DS_iGspMyTid  = (int)bTid;
  /* Latch libctru's slot: the plausible header (totalCommands
   * <= 15, the module cap in gspSubmitGxCommand) at the
   * lowest tid that is not ours. Print ALL four headers so a
   * wrong latch is visible in the log, not silent. */
  const volatile u32 *pBase = (const volatile u32 *)pMap;
  int iLatch = -1;
  char strHdrs[96]; int iOff = 0;
  for( int t=0; t<4; t++) {
    const u32 ulH = pBase[(0x800 + t*0x200)/4];
    iOff += snprintf( strHdrs+iOff, sizeof(strHdrs)-iOff,
                      "%s%08x", (t?",":""), (unsigned)ulH);
    if( t!=(int)bTid && ((ulH>>8)&0xFF)<=15 && iLatch<0) iLatch = t;
  }
  Sam3DS_iGspQueueTid = iLatch;
  Sam3DSWitnessPrintf(
    "W31GSPARM mytid=%d modtid=%d hdrs=%s",
    Sam3DS_iGspMyTid, Sam3DS_iGspQueueTid, strHdrs);
}

/* The header word for the citro3d queue's module buffer:
 * bits 0-7 commandIndex, bits 8-15 totalCommands
 * (gspSubmitGxCommand, gspgpu.c). Plain aligned volatile
 * read -- the module updates it concurrently; a u32 read
 * cannot tear. Returns FALSE if unarmed/unlatched. */
static BOOL Sam3DSGspModuleHeader( int *piIdx, int *piTot)
{
  if( Sam3DS_pGspShm==NULL || Sam3DS_iGspQueueTid<0) return FALSE;
  const volatile u32 *pHdr = (const volatile u32 *)
    ((const u8 *)Sam3DS_pGspShm + 0x800 + Sam3DS_iGspQueueTid*0x200);
  const u32 ulH = *pHdr;
  *piIdx = (int)(ulH & 0xFF);
  *piTot = (int)((ulH>>8) & 0xFF);
  return TRUE;
}
```

> **Design risk flagged, not hidden:** closing our event
> handle immediately after registration is the one
> behaviour not directly attested in libctru source
> (libctru keeps its event for the process lifetime). If
> the Azahar gate or first hardware arm shows the
> registration evaporating (W31GSPARM present but the
> latched header frozen at its arm-time value across a
> healthy run), keep the handle in a static instead —
> one-line change, noted in the code above. The fallback
> if Route A misbehaves entirely is Route B (§1.4).

#### Draft code — call site (top of sampler loop) and read site (in ParkProbe)

In `Sam3DSWitnessSamplerProc`, first statement inside the
`while( !Sam3DS_bWitnessStop)` loop (before the 250 ms
sleep at line ~2558):

```c
    Sam3DSGspArmIfNeeded();
```

(And drop the `Sam3DS_bGspArmTried` one-shot if the arm
must retry after a transient failure: change the guard to
retry while `Sam3DS_pGspShm==NULL`, at most once per
sample — the IPC is a single sync request, the same class
of call the sampler's neighbouring code already makes.
Author's choice at paste time; the once-per-start version
above plus a re-arm attempt at the head of
`Sam3DSWitnessParkProbe` — `Sam3DS_bGspArmTried = FALSE;
Sam3DSGspArmIfNeeded();` — covers the realistic failure
orderings without per-sample IPC.)

In `Sam3DSWitnessParkProbe`, with the existing raw reads
(after line 2452, `const u16 usNum = …`), **before** the
kick:

```c
  int iModIdx = -1, iModTot = -1;
  const BOOL bModOk = Sam3DSGspModuleHeader( &iModIdx, &iModTot);
  if( !bModOk) { iModIdx = -2; iModTot = -2; }  // unarmed/unlatched
```

And extend the existing `W31PARK probe=kick` printf
(line 2472) — insert `modidx=%d modtot=%d ` after
`last=%d ` and before `ok=%d `, with `iModIdx, iModTot`
added to the argument list at the matching position:

```c
    "W31PARK probe=kick pend=%d->%d slotidx=%d type=%d "
    "args=%08x,%08x,%08x cur=%d num=%d last=%d "
    "modidx=%d modtot=%d ok=%d "
    "shotsite=%d shotxfers=%d outcome=%s",
```

**Reading the result** (research §E2.4): `modtot=0` →
module consumed everything incl. the list → accounting
loss (a) convicted. `modtot>=1` with `modidx` standing at
the list's position in the module buffer → completion
stop (b) convicted. `modidx/modtot=-2` → instrument
unarmed; the park's other two instruments still speak.

### 1.4 Route B (fallback, only if Route A fails its gate)

Patch the reference libctru (gspgpu.c/h) with two exported
accessors —

```c
// gspgpu.h
void *gspGetSharedMemBase(void);
u8    gspGetThreadId(void);
// gspgpu.c
void *gspGetSharedMemBase(void) { return gspSharedMem; }
u8    gspGetThreadId(void)      { return gspThreadId; }
```

— then rebuild libctru from `~/workspace/toolchain/src/
libctru` and install it over `/opt/devkitpro/libctru`
(new packaging step in `build-cia-build37.sh`). This is
exact and removes the elimination logic, but it changes
the build's toolchain for **every** B37 item, so it is
the fallback, not the primary.

---

## 2. Instrument 2 — full outstanding-slot dump

The B36 probe copies only `entries[lastEntry % maxEntries]`.
The outstanding set is `entries[lastEntry .. numEntries)` —
direct indices, no wrap: citro3d's queue is a per-batch
array (`maxEntries = 32`, `base.c:94`) cleared at
FrameBegin, and `gxCmdQueueAdd` panics rather than wrap
(`gxqueue.c`). The existing `% maxEntries` on the single
slot is defensive only. Dump **before** the kick is added
(the kick appends at `numEntries` and would otherwise
appear as a fake outstanding entry — and its DMA type 0
would pollute the census).

Note the known artefact (research §E2.1): when
`lastEntry == numEntries` (pend = 0) the loop body never
runs and the pre-existing `slotidx=/type=` fields describe
a stale slot — the dump makes that case self-evidently
empty instead of misleading.

#### Draft code — insert in `Sam3DSWitnessParkProbe` after the `eSlot` copy (line ~2456), before `gxCmdEntry_s eKick;`

```c
  /* SAM3DS B37 (E2 instrument 2): the FULL outstanding
   * census -- every entry the module has not retired,
   * entries[lastEntry..numEntries), type + all 7 args,
   * dumped BEFORE the kick below appends its own entry.
   * One W31SLOT line per entry; at most maxEntries (32)
   * lines, once per park episode. When lastEntry==num the
   * census is empty and the slotidx= field on the W31PARK
   * line is the known stale-slot artefact -- the absence
   * of W31SLOT lines is the tell. */
  for( u16 usI = usLast; usI<usNum; usI++) {
    const gxCmdEntry_s &e = __C3D_Context.entries[usI];
    Sam3DSWitnessPrintf(
      "W31SLOT idx=%d type=%d args=%08x,%08x,%08x,%08x,"
      "%08x,%08x,%08x",
      (int)usI, (int)e.type,
      (unsigned)e.args[0], (unsigned)e.args[1],
      (unsigned)e.args[2], (unsigned)e.args[3],
      (unsigned)e.args[4], (unsigned)e.args[5],
      (unsigned)e.args[6]);
  }
```

Type byte decoding for the reader (gx.c command IDs):
0=DMA, 1=ProcessCommandList, 2=MemoryFill,
3=DisplayTransfer, 4=TextureCopy. Research §E2.1's
best-fit batch `[fill, fill, LIST, transfer, transfer]`
becomes a census, not a fit.

---

## 3. Instrument 3 — immediate-mode PPF probe

### 3.1 API determination (what is and is not usable)

- **`gspSubmitGxCommand(const u32 gxCommand[0x8])`** —
  exported (`gspgpu.h`), implemented `gspgpu.c:435`. It
  LDREX/STREX-guards the module header against the GSP
  module and concurrent submitters, copies the 0x20-byte
  command into the next free module slot, bumps
  `totalCommands`, and calls
  `GSPGPU_TriggerCmdReqQueue()` **only** when the count
  transitions 0→1. Returns `-2` if the module buffer
  already holds 15 commands. This is exactly the path
  `GX_FlushCacheRegions` uses to bypass the bound queue
  (`gx.c:109–125`) — and the path that must NOT be taken
  is `GX_DisplayTransfer` itself: `submitGxCommand`
  (`gx.c:23–32`) routes it into citro3d's bound queue,
  where §E2.2's zero dispatch window disarms it. So the
  command word is built by hand (layout copied from
  `GX_DisplayTransfer`, `gx.c:84–95`) and submitted
  directly.
- **Waiting for PPF — `gspWaitForEvent` /
  `gspWaitForPPF` are NOT usable by the sampler.** They
  block on `LightEvent_Wait` with **no timeout**
  (`gspgpu.c:274–283`), and the `gspEvents[]` array they
  wait on is `static` in gspgpu.c (line 31) — the sampler
  cannot `LightEvent_WaitTimeout` on it either. Using
  them would park the sampler inside exactly the wedge
  being measured.
- **The usable path: `gspSetEventCallback`** (exported,
  `gspgpu.c:262`). The GSP event thread pops every
  interrupt from the relay ring and, per event, calls
  `gxCmdQueueInterrupt` **first**, then the registered
  callback, then signals `gspEvents[id]`
  (`gspgpu.c:365–382`). Registering a PPF callback gives
  the sampler an event-thread-driven signal that is
  **independent of the queue counter** — which is the
  whole point: it separates "event popped" from "event
  counted". The PPF slot is **free**: citro3d registers
  only VBlank0/VBlank1 callbacks (`renderqueue.c:104–
  105`), and nothing in the Sam tree calls
  `gspSetEventCallback` (grep-verified). The callback
  runs on libctru's event thread (priority 0x1A) and must
  do exactly one thing: `LightEvent_Signal` on a
  sampler-owned `LightEvent` (RESET_STICKY, initialised
  once at arm time). The sampler then waits with
  **`LightEvent_WaitTimeout(&ev, 2 s)`**
  (`synchronization.h:320`; returns non-zero on timeout,
  0 when signalled — `synchronization.c:330`).
- **Buffers:** two static linear buffers (`linearAlloc` —
  linear memory is physically contiguous and GPU-visible,
  the same staging the B36 DMA kick and the SAMPLERCHK
  readback already use). 16×16 RGBA8 = 1024 B payload;
  allocate 0x1000 each for alignment headroom. Source is
  filled with a known pattern and flushed
  (`GSPGPU_FlushDataCache`); destination is filled with a
  sentinel, flushed, and invalidated before the read-back
  check (`GSPGPU_InvalidateDataCache`) — the exact
  flush/invalidate pairing the tree already uses at
  Gfx_CTR.cpp:1931–1954. Transfer flags reuse the file's
  existing macro at Gfx_CTR.cpp:67–71 (RGBA8 in/out, no
  flip, no tiling, no scaling — matching the
  `gfxInitDefault` framebuffer format).
- **Thread-safety:** `gspSubmitGxCommand` is safe from
  the sampler thread — its header update is an
  LDREX/STREX retry loop designed for concurrent access
  with the module, and the only other immediate-mode
  submitter in the process is `GX_FlushCacheRegions`
  from engine threads (stalled during a park; and even a
  race is handled by the strex loop). Its one IPC,
  `GSPGPU_TriggerCmdReqQueue`, uses the *calling
  thread's* TLS command buffer — the sampler is a
  `threadCreate` thread with normal libctru TLS, and the
  B36 probe already issues IPC-class calls
  (`GSPGPU_FlushDataCache`) from this same function.
  One honest caveat: if the module buffer already holds
  commands (`modtot ≥ 1`), our command queues **behind**
  them in-order and no `TriggerCmdReqQueue` fires from
  our submit — that is not a flaw, it is the test: a
  module that is merely slow will still reach it; a
  module stopped at the list never will.

### 3.2 Sequencing inside the park

Run after the existing `W31PARK probe=kick` printf
returns (end of `Sam3DSWitnessParkProbe`). Read the
`lastEntry` baseline **immediately before** submitting
(the kick may have paid and moved it; the engine may
even have healed — in that case the probe measures a
live module and the outcome line's `kick=` context,
already printed, governs interpretation; the
destination-pattern check below keeps a healed-engine
false positive from masquerading as our transfer: other
completions can move `lastEntry`, but only our transfer
writes the pattern into our private destination).

### 3.3 Draft code — statics + callback (paste beside the B36 probe statics, after line 2423)

```c
/* SAM3DS B37 (E2 instrument 3): the immediate-mode PPF
 * probe. gspWaitForPPF/gspWaitForEvent are unusable here --
 * they wait unbounded on a LightEvent array that is static
 * inside gspgpu.c. Instead: gspSetEventCallback(PPF) (the
 * slot is free -- citro3d takes only VBlank0/1,
 * renderqueue.c:104-105). The GSP event thread runs the
 * callback for every popped PPF, AFTER gxCmdQueueInterrupt
 * has counted it; the callback only signals our own
 * LightEvent, and the sampler waits on that with a bounded
 * LightEvent_WaitTimeout. Popped-but-not-counted is
 * therefore distinguishable from counted. */
static u32       *Sam3DS_pProbePpfSrc = NULL;
static u32       *Sam3DS_pProbePpfDst = NULL;
static LightEvent Sam3DS_evProbePpf;
static BOOL       Sam3DS_bPpfCbArmed = FALSE;

static void Sam3DSPpfProbeCallback( void *pvData)
{
  (void)pvData;
  // GSP event-thread context: signal only. No printf, no
  // locks, no allocation -- ever.
  LightEvent_Signal( &Sam3DS_evProbePpf);
}
```

### 3.4 Draft code — the probe itself (paste at the end of `Sam3DSWitnessParkProbe`, after the existing W31PARK printf block, line ~2486)

```c
  /* SAM3DS B37 (E2 instrument 3): one tiny DisplayTransfer
   * submitted DIRECTLY via gspSubmitGxCommand -- the
   * GX_FlushCacheRegions bypass path (gx.c) -- never via
   * GX_DisplayTransfer, which submitGxCommand would route
   * into the bound (wedged) queue. Vocabulary:
   *   ppf+count-moves : PPF arrived AND lastEntry advanced
   *   ppf+count-frozen: PPF arrived, lastEntry frozen --
   *                     the event was popped but not
   *                     counted (interrupt/filter leg)
   *   no-ppf          : no PPF within 2 s (or submit
   *                     refused: subres says which)
   * ppfdata= is the destination-pattern check: only OUR
   * transfer can write the pattern into our private dst,
   * so it acquits lastEntry movement caused by a healing
   * engine rather than by this probe. */
  if( !Sam3DS_bPpfCbArmed) {
    LightEvent_Init( &Sam3DS_evProbePpf, RESET_STICKY);
    gspSetEventCallback( GSPGPU_EVENT_PPF,
                         Sam3DSPpfProbeCallback, NULL, false);
    Sam3DS_bPpfCbArmed = TRUE;
  }
  if( Sam3DS_pProbePpfSrc==NULL) {
    Sam3DS_pProbePpfSrc = (u32*)linearAlloc( 0x1000);
    Sam3DS_pProbePpfDst = (u32*)linearAlloc( 0x1000);
  }
  if( Sam3DS_pProbePpfSrc==NULL || Sam3DS_pProbePpfDst==NULL) {
    Sam3DSWitnessPrintf( "W31PPF outcome=no-ppf subres=nostage");
  } else {
    for( INDEX i=0; i<256; i++) {
      Sam3DS_pProbePpfSrc[i] = 0xB3700000u + (u32)i;
      Sam3DS_pProbePpfDst[i] = 0xDEAD3700u;
    }
    GSPGPU_FlushDataCache( Sam3DS_pProbePpfSrc, 1024);
    GSPGPU_FlushDataCache( Sam3DS_pProbePpfDst, 1024);
    const u16 usLastBefore = __C3D_Context.lastEntry;
    u32 aCmd[8];
    memset( aCmd, 0, sizeof(aCmd));
    aCmd[0] = 0x01000100u | 0x03u;      // DisplayTransfer (gx.c)
    aCmd[1] = (u32)Sam3DS_pProbePpfSrc; // inadr
    aCmd[2] = (u32)Sam3DS_pProbePpfDst; // outadr
    aCmd[3] = GX_BUFFER_DIM( 16, 16);   // indim
    aCmd[4] = GX_BUFFER_DIM( 16, 16);   // outdim
    aCmd[5] = GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0)
            | GX_TRANSFER_RAW_COPY(0)
            | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8)
            | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8)
            | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);
    LightEvent_Clear( &Sam3DS_evProbePpf);
    const Result rcSubmit = gspSubmitGxCommand( aCmd);
    if( R_FAILED( rcSubmit)) {
      // -2 == module buffer already holds 15 commands
      // (gspgpu.c:442): the module is not consuming at all.
      Sam3DSWitnessPrintf(
        "W31PPF outcome=no-ppf subres=submit rc=%08x "
        "last=%d->%d",
        (unsigned)rcSubmit,
        (int)usLastBefore, (int)__C3D_Context.lastEntry);
    } else {
      const int iTimedOut = LightEvent_WaitTimeout(
        &Sam3DS_evProbePpf, 2000000000LL);   // 2 s, bounded
      const u16 usLastAfter = __C3D_Context.lastEntry;
      GSPGPU_InvalidateDataCache( Sam3DS_pProbePpfDst, 1024);
      const INDEX iDataOk =
        (Sam3DS_pProbePpfDst[0]==0xB3700000u
         && Sam3DS_pProbePpfDst[255]==0xB37000FFu) ? 1 : 0;
      const char *strPpf =
        iTimedOut ? "no-ppf"
        : (usLastAfter!=usLastBefore) ? "ppf+count-moves"
        : "ppf+count-frozen";
      Sam3DSWitnessPrintf(
        "W31PPF outcome=%s subres=ok last=%d->%d ppfdata=%d",
        strPpf, (int)usLastBefore, (int)usLastAfter,
        (int)iDataOk);
    }
  }
```

Notes for the implementer:

- `GX_BUFFER_DIM(16,16)` = `(16<<16)|16`. A raw-copy
  RGBA8 transfer of 256 pixels is the smallest transfer
  shape that exercises the same PPF completion path as a
  framebuffer transfer without touching any real target.
- The `LightEvent_Clear` sits immediately before submit;
  a stale PPF signal from healthy traffic before the park
  cannot survive it. A *late* PPF from pre-park traffic
  landing inside the 2 s window is the one false-positive
  channel left — `ppfdata=` is its detector (stale PPF +
  frozen count + `ppfdata=0` reads as noise, not as
  `ppf+count-frozen` evidence; the verdict writer should
  require `ppfdata=1` **or** a count move before convicting
  the filter leg).
- If the kick already healed the park, the engine resumes
  submitting and `lastEntry` may move for unrelated
  reasons — again, `ppfdata=` is the guard, and the
  W31PARK line's `outcome=paid` printed just above is the
  context.
- Total added sampler dwell per park episode: ≤ 2 s
  (the timeout) + the pre-existing 250 ms kick sleep.
  One episode, one probe — `Sam3DS_bParkProbed` already
  guarantees no repetition until the engine proves live
  again.

---

## 4. Insertion-point summary

| # | Instrument | File | Insertion point |
|---|-----------|------|-----------------|
| — | Arm call | `Sources/Engine/Graphics/Gfx_CTR.cpp` | Top of the `while(!Sam3DS_bWitnessStop)` loop in `Sam3DSWitnessSamplerProc` (~line 2555) |
| 1 | Module header read | same | Statics+helpers after line 2423 (beside B36 probe statics); read inside `Sam3DSWitnessParkProbe` after line 2452; fields added to the printf at line 2472 |
| 2 | Full slot dump | same | Inside `Sam3DSWitnessParkProbe`, after the `eSlot` copy (~line 2456), before `gxCmdQueueAdd` (line 2460) |
| 3 | PPF probe | same | Statics+callback after line 2423; body at the end of `Sam3DSWitnessParkProbe`, after the W31PARK printf block (~line 2486) |

New log lines: `W31GSPARM` (once, at arm),
`W31SLOT idx=…` (0–32 per park), `W31PPF outcome=…`
(once per park); `W31PARK` gains `modidx=`/`modtot=`.

## 5. Answers in one place

- **threadId:** the process's single relay-queue
  registration, made by `gspInit()` on the main thread
  (via `gfxInit`); citro3d adds no registration of its
  own — its queue submits through that registration's
  statics. ID is 0 in practice (first registration);
  the design derives it by elimination and prints its
  working in `W31GSPARM` rather than trusting the
  constant.
- **Not callable from the app:** `gspSharedMem` /
  `gspThreadId` (statics; local symbols in the linked
  libctru.a — an `extern` will not link), and the
  `gspEvents[]` LightEvent array behind
  `gspWaitForEvent` (also static, and that API is
  unbounded besides). Alternatives used: own relay-queue
  registration + own mapping of the same shared block
  (instrument 1), and `gspSetEventCallback(PPF)` →
  own LightEvent → `LightEvent_WaitTimeout` (instrument
  3). Fallback for instrument 1 if the second
  registration misbehaves: accessor patch + libctru
  rebuild/install (Route B, §1.4).
- **Existing Sam code touching GSP/GX internals**
  (precedent the design follows): the
  `extern gxCmdQueue_s __C3D_Context;` direct struct
  reads (Gfx_CTR.cpp:134, Gfx_wrapper_CTR.cpp:605),
  `gxCmdQueueAdd/Run/Wait` calls, and
  `GSPGPU_FlushDataCache`/`InvalidateDataCache` staging
  patterns (Gfx_CTR.cpp:1931–1954, the B36 DMA kick at
  2443–2461). No Sam code currently touches GSP shared
  memory or calls `gspSetEventCallback` /
  `gspSubmitGxCommand` — instruments 1 and 3 are the
  first, which is why both carry arm/self-check lines.
