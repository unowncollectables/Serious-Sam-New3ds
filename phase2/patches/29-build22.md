# Patch 29 — Build 22: fix-forward from the Build 21 hardware verdict

Frozen identity: title `0x00040000053A1300` / CTR-P-SAM19, version **1.22.0**
(verified from the shipped CIA by TMD parse-back: title `0x00040000053A1300`,
version raw 1376 → 1.22.0; collection icon bytes present verbatim).
Tree: `phase2/build22/` (copied from build21). Fixes in the verdict's order
(`phase2/hardware-verdict-build21.md`; registry classes 73/74 are its children).

## (1) The preload crash — conviction, audit, fix

**What actually crashed (dump 32, both B21 runs).** The fault was NOT in
phase 1's stock bookkeeping. It was the consumer's deferred-upload list:
`item.aDeferred`, a `CDynamicStackArray<CTextureData*>`. Stock
`CDynamicArray<Type>::Clear()` (Engine/Templates/DynamicArray.cpp:85)
iterates `da_Count` — which for this template is the ALLOCATED CAPACITY, not
the number of elements ever written — and calls `::Clear(*da_Pointers[i])`
on every slot, i.e. `CTextureData::Clear()` → `Unbind()` on each. The first
`Push()` allocated a 256-slot block (`da_ctAllocationStep=256`); the load
wrote exactly ONE slot (Brick04 in TFE, Pillar03 in TSE — both hardware logs
stop immediately after `consume i=0 upload 0/1` + its TEXCHK pair, exactly at
the `Clear()`). Slots 1–255 held recycled-heap garbage; the first value the
loop dereferenced was `0x2da38` — a small dictionary-offset-shaped integer
left in recycled heap — and `Unbind()` faulted at FAR `0x2da6c`, matching
dump 32's chain exactly. Even the one real element was wrongly "cleared":
its freshly uploaded frames were freed by a call whose only job was to
release the pointer array.

**Phase-1 vs `Obtain_t` line-by-line audit.** Phase 1's hand-replicated
bookkeeping matches `CStockObject::Obtain_t` step for step: Find-hit →
`MarkUsed` (state 3); miss → `new`, `ser_FileName` set, `Add` to
`st_ctObjects`, `Add` to `st_ntObjects`; consumer failure path → `Remove`
from both indices + `delete` + `fnm_pserPreloaded = NULL` + the stock
"Cannot preload" print; success → `MarkUsed` in the consumer (phase 1's
state-0 objects are observationally equivalent — `Obtain_t` also returns
them unmarked until the caller marks). ONE genuine secondary divergence:
**duplicate dictionary entries.** If the same file appears twice in one
dictionary, phase 1's second Find hits the object the first entry created
earlier in the same pass (still state 0, not yet loaded) and treats it as a
settled pre-existing object, writing `fnm_pserPreloaded` immediately. If
that object's load then fails, the consumer deletes it — and the duplicate
entry's `fnm_pserPreloaded` dangles into `DictionaryReadEnd_t`'s `Release()`
(use-after-free, latent — not what crashed B21, but the same class).

**Fixes (ParallelPreload.cpp/.h):**
- `aDeferred` is gone. Deferred uploads are tracked in `SParPtrList`, a
  plain growable array of borrowed pointers. Its `Reset()` frees ONLY the
  pointer array; no element is ever cleared, deleted or dereferenced through
  it. Iteration is over the count actually written.
- Heap-range sanity bracket (`ParPtrSane`): every element is checked before
  any use — non-NULL, 4-aligned, inside `[__malloc_sbrk_base,
  base + 256 MB)` (the same dlmalloc base FREEGUARD uses). A rejection logs
  `SAM3DS B22 PARLOAD SANITY … REJECTED` and truncates that item's list —
  loud in the log, never an abort.
- Duplicate entries become state 5 (alias, `iAliasOf` = primary index).
  Phase 1 writes no `fnm_pserPreloaded` and no `MarkUsed` for an alias; the
  consumer resolves it from the primary's outcome (success → mark + point;
  failure → NULL + "Cannot preload" with the primary's error) and never
  dereferences a failed primary's pointer.

## (2) Fallback integrity — verbatim serial body by construction

`Stream.cpp`: the pre-B21 serial preload body was extracted VERBATIM into
file-static `Sam3DSDictionaryPreloadSerial(afnmDictionary)`.
`DictionaryPreload_t` now does exactly: (3DS) log window-open → call the
parallel driver → **on FALSE, call the serial body** → log window-close;
(non-3DS) call the serial body directly. The driver returns FALSE *before
touching any stock state* when the dictionary is empty, when no worker core
is proven, or when every worker creation fails — so workers=0 executes
B20's proven code path, not a re-implementation of it.

**Verification:** the extracted body was diffed against B20's
`DictionaryPreload_t` body (phase2/build20 tree): character-identical except
the two `strm_afnmDictionary` → `afnmDictionary` parameter renames and a
trailing blank line. There is one serial body in the tree; both the
fallback and the non-3DS path call it.

## (3) Affinity — the Jak-B26 method

The B21 probe read the `svcGetProcessAffinityMask` output buffer as
per-core booleans (`[3,0,0,0]` → "NOT GRANTED"); under the bitmask reading
that same buffer says cores 0+1 granted, and B21's parallel lane therefore
never ran on hardware. B22 never interprets the mask (it is still read and
logged once, marked "record only — not interpreted").

The probe is now a raw `svcCreateThread` per core (1, then 2), Jak-B26
style: a minimal probe entry that sets a flag and exits; the Result code is
logged per core — `SAM3DS B22 PARLOAD probe core=%d rc=0x%08x GRANTED/
REFUSED ran=%d` — with a bounded 1 s wait for the ran flag and the handle
closed either way. Workers are created ONLY on cores the probe proved, the
probe runs once per process, and if no core is proven (or all worker
creations fail) the driver declines and the verbatim serial body runs.
Workers are created before phase 1 but gated on `_bParGo`, so a declined
driver has spent nothing but two probe threads.

Azahar evidence (gate, TFE path): `probe core=1 rc=0x00000000 GRANTED
ran=1`, `probe core=2 rc=0x00000000 GRANTED ran=1`, `affinity proven
workers=2`. (Azahar grants both; the hardware run is the real verdict —
watch for the same three lines in build22.log.)

## (4) Dump 33 — audio lifecycle bracket only

No audio redesign. `SoundLibrary.cpp` logs, on the preload clock
(`Sam3DSParNowMs`): `SAM3DS B22 AUDIOLIFE open t=%d device=%u freq=%d
samples=%d` after a successful `SDL_OpenAudioDevice`, and `AUDIOLIFE close
t=%d device=%u` before `SDL_CloseAudioDevice`. Interleaved with the PARLOAD
window open/close lines (same clock), the next hardware log separates
"audio context died inside the preload window" (phase-1 fallout, now fixed
at the source) from an independent lifecycle race (open/close ordering
visible directly). Gate evidence: open/close pairs logged around the
selector→game transitions (t=26243…48393) with no anomaly.

## (5) TouchKB integration + NETRICSA cursor sync

Integrated per `phase2/build20-touchkb/gate-report.md`'s five touch-points
(all marked `SAM3DS TOUCHKB`): `SeriousSam/TouchKB3DS.{h,cpp}` added;
`SeriousSam.cpp` per-frame update + draw hooks; `Gfx_CTR.{h,cpp}` bottom-UI
surface (vertex budget 1024→3072, font atlas 45→52 glyphs for the KB
charset); `CMakeLists.txt` source added. The KEYS pill on the bottom-UI
status strip toggles the touch keyboard/mouse surface; taps inject real SDL
events (gate-proven Dec 4, including the touch-ESC NETRICSA rescue).

Named follow-up closed: on NETRICSA entry (`ComputerOn()` in
GameMP/Computer.cpp), `_vpixMouse` AND `_vpixExternMouse` are synced to the
SDL absolute mouse position (`SAM3DS B22 TOUCHKB netricsa cursor sync %d
%d`). NETRICSA accumulates its cursor from deltas (`ComputerMouseMove`)
while TouchKB warps the SDL absolute position — without the sync, box tests
tested a stale position and clicks landed offset from the visible cursor.

## Azahar gate

<!-- GATE RESULTS FILLED IN BELOW -->
- Pick TFE: selector choice recorded try 1; TFE menu reached
  (LOADTIMER stage=menu). Two full PARLOAD windows completed end-to-end in
  emulation: `end wall=6579ms loaded=77 failed=0 byworkers=52 bymain=25`
  and `end wall=8981ms loaded=186 failed=0 byworkers=118 bymain=68`;
  zero SANITY rejections; affinity probes GRANTED on both cores (above).
- Pick TSE: selector choice recorded try 1; TSE menu reached
  (LOADTIMER stage=menu t=75867).
- TSE-only auto-detect: TSE menu reached with no selector interaction
  (stage=menu t=26344).
- Full Hatshepsut load: **reached the level preload and died of heap
  exhaustion in Azahar's .3dsx memory model — stated precisely:** the run
  passed the selector and menu, completed PARLOAD window 1 (items=78 →
  `end wall=6666ms loaded=77 failed=0 byworkers=50 bymain=27`), loaded
  brushes (117 uploads), opened the level's PARLOAD window 2 (items=270),
  and the consumer reached `consume i=127 marked` (workers ahead at item
  ~142) before `ALLOCFAIL … heapspan=14450688 inuse=14272136` →
  `FatalError: Not enough memory (212 bytes needed)!`. The 14.45 MB
  heapspan is the .3dsx homebrew heap Azahar models — NOT the CIA's
  178 MB grant the hardware run gets. The parallel path's peak is
  genuinely higher than serial (several 349,524 B decoded-texture
  buffers in flight at once in the ALLOCFAIL ring, caller 0x17ffe0 ×5+),
  which is what tips the small emulated heap over; B20's serial load
  completed in this same model (TouchKB gate, Dec 4). The minimum
  evidence the brief asks for exists: the parallel path completes loads
  end-to-end in emulation (two full PARLOAD `end` lines in the TFE-pick
  gate, 77/77 and 186/186, failed=0, zero SANITY rejections) — the
  Hatshepsut window is the same 270-item dictionary, run there without
  the world resident. FREEGUARD counts lines never printed in any Azahar
  run (they print at checkpoints Azahar runs don't reach; also zero in
  the B20/B21 gates) — FREEGUARD-clean is therefore NOT claimed from the
  gate; it is a hardware-log check on the card. Hardware decides: if the
  178 MB grant behaves as expected, window 2 completes with ~12× the
  headroom; the card's log lines (PARLOAD end, ALLOCFAIL absence,
  FREEGUARD counts) settle it.

Cosmetic note: some older log prefixes (LOADTIMER/IOTIMER/TEXCHK/FREEGUARD,
the boot banner) still print "B21" — strings only; the log file itself is
`build22.log` and all B22 lines (PARLOAD/AUDIOLIFE/TOUCHKB) are new.
