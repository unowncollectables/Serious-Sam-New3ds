# Patch 34 — Build 27: the class-79 guard (B26 carried whole)

Scope: hardware-verdict-build26.md §9 item 1 — the convicted
class-79 fix, first in queue because it gates every other test.
Build 27 is Build 26 plus this one guard and the per-build log
rename; every B26 instrument (HB2/WDTRACE dwell trace, PAA
dispatch logging, fence-entry watchdog poll, split OPEN payload,
depth-48 readahead, queue-drain fence) is carried whole and
untouched. B26's two flood tests never executed — its only
hardware run died in the Hatshepsut load — so the B26 test card
is re-issued unchanged as builds/test-card-build27.md: a first
execution, not a retest.

Frozen identity: title 0x00040000053A1300 / CTR-P-SAM19, CIA
version 1.27.0 (-ver 1456). TMD parse-back verified on the
shipped CIA (title 0x00040000053a1300, version raw 1456 →
1.27.0; the same read on B26's CIA returns 1440 → 1.26.0).
CIA: builds/sam3ds-BUILD27-178.cia, 4,039,104 B,
md5 bd28105e349b2e209509952faa7e932a.
POST_BUILD class-77 gate: `sam3ds-check-dtors: OK -- no
weak-undefined SAMMP_ destructors`.

## 1. The defect (convicted by B26 hardware, dump 36)

`CWorld::ObtainMapData()` (Sources/GameMP/Map.cpp) force-loads
BOTH encounters' NETRICSA map icons unconditionally: 13 SE icons
+ the path dot + 4 SE map backgrounds from `TexturesMP\Computer\
Map\…`, then 15 FE icons + 4 FE map backgrounds from
`Textures\Computer\Map\…` — and calls
`((CTextureData*)obj.GetData())->Force(TEX_CONSTANT)` on every
one with no NULL check. In the combined build a session mounts
only one flavour's data root, so the other encounter's set never
resolves; `SetData_t` on a missing file returns normally and
leaves the object dataless (a missing texture is not an
exception, so the function's try/catch contract cannot catch
it), and the first Force on a dataless object dereferences NULL:
B26 TFE hardware, dump 36 — PC = `CTextureData::Force` entry
(`ldr r2, [r0, #96]`, r0 = 0, FAR exactly 0x60), LR in
ObtainMapData, reached from the loading progress hook
(`ReadState_t → DictionaryPreload_t → CallProgressHook_t →
LoadingHook_t → RenderMap`) during window 2 of the Hatshepsut
load. Mirror exposure in TSE sessions by construction (B23's
TSE log: 158 failed opens of the FE icons). On the retail PC
install both sets ship together and the check was never needed.
Registry: class 79 (combined-build asset-presence assumption).

## 2. The fix

Every Force in ObtainMapData now goes through a file-local
guard, `Sam3DSForceMapIcon(CTextureObject&, const char*)`:

- `GetData()` non-NULL → `Force(TEX_CONSTANT)`, exactly as
  retail. On a root where the file exists, behaviour is
  unchanged to the instruction.
- `GetData()` NULL → the Force is skipped and the miss is
  logged once per icon per session root (the B23 LIBRES
  log-once pattern): `SAM3DS B27 MAPICON missing <filename>
  (root=<tfe|tse>) - Force skipped`, the root taken from
  `_sam3ds_iSecondEncounter`. The line also closes the
  verdict's open cadence sub-question the first time any
  future run renders the map: it names which set was absent,
  in which session, at the moment of the render.

All 37 call sites converted: SE — atoIconsSE[0..12] (Book +
Level00–Level11), _toPathDot, _toMapBcg{LD,LU,RD,RU}SE; FE —
atoIconsFE[0..14] (Level00–Level14), _toMapBcg{LD,LU,RD,RU}FE.
The SetData_t blocks are untouched.

**Sibling audit (the whole ObtainMapData body, as briefed):**
the 37 Force sites above are the body's ONLY GetData() uses —
no other force-load or dereference of a load result exists in
the function. One more unchecked GetData() dereference exists
elsewhere in Map.cpp, in RenderMap's icon-render loop
(GetPixWidth/GetPixHeight at the draw of each icon): audited
and NOT changed — it iterates only the ACTIVE encounter's icon
set (`map_bIsFirstEncounter ? atoIconsFE : atoIconsSE`), which
is the session's own set and present in its root; the absent
sibling set is obtained but never drawn (consistent with B23's
TSE run surviving its 158 failed FE opens). It is not exposed
by class 79 and retail draw code is not changed without a
conviction.

## 3. Carried whole from B26

HB2 heartbeat + WDTRACE 7-state dwell trace, every-marker PAA
dispatch logging (first 160 + chain end), watchdog poll from
the fence entry, split five-line OPEN payload, t= stamps on
tail line classes, the submit + bounded gxCmdQueueWait ring
fence, depth-48 readahead, class-76 flavour-first resolution,
class-77 destructor hygiene + FILTER guard. The only other
source delta is the standing per-build log rename
(build26.log → build27.log: BootMark3DS.cpp death log +
SeriousSam.cpp `_strLogFile`).

## 4. Build notes (environment)

- The B27 tree is a copy of phase2/build26 with the engine-build
  paths retargeted; the path change invalidated CMake's dep
  files, so the engine rebuilt in full.
- The first make was killed mid-run by a runtime restart; two
  object files (Entities/Eruptor, EntitiesMP/Demon) were left
  truncated and both entity archives corrupt. All objects and
  archives were scanned with objdump; exactly those two objects
  were bad — deleted, rebuilt, re-archived; the final link and
  the POST_BUILD dtors check are from the clean tree.
- flex/bison are absent from this VM's PATH, and make deleted
  six generated sources when their regeneration recipes failed
  (Engine/Base/{Parser.cpp, Parser.h, Scanner.cpp},
  Engine/Ska/{smcPars.cpp, smcPars.h, smcScan.cpp}). Their
  generator inputs (.y/.l) are byte-identical to B26's, so
  B26's generated outputs were restored into the B27 tree with
  fresh timestamps; no other generated file was affected (tree
  diff vs B26 shows exactly those six).

## 5. Gate evidence

Azahar gate (display :97, seeded config), B27 script:

- **load (TFE)** — phase2/build27/gate-load/
  evidence-20261206-003051/: selector → TFE → New Game →
  Hatshepsut; **"LOAD state done / game on" seen after ~105 s
  of polling**. Depth-48 readahead carried whole: PARLOAD
  windows 77/77 + 186/186, failed=0; readahead
  peakbuffers=48, peakbytes=12,264,200 (byte-identical to the
  B25/B26 gates); preload-textures dt=15,105 ms
  (emulator-relative; B26 gate 15,348). HB2 heartbeat live.
  Zero RINGFENCE timeouts, no watchdog episode.
- **tsenew (TSE)** — phase2/build27/gate-tsenew/
  evidence-20261206-005515/: selector → TSE → New Game →
  "In the last episode"; **"S5 first-tick" seen after ~270 s
  of polling** (log's own stamp t=394,254 ms). LIBRES routing
  holds (Entities→EntitiesMP, Game→GameMP under flavour=tse);
  the session-start FILTER ran (named coop destroys) with
  **zero CLASS77 lines** — class 77 holds in the B27 binary.
  Zero RINGFENCE timeouts. (The first tsenew attempt,
  evidence-20261206-004020, mis-drove the selector — the
  D-down never landed and it booted TFE; killed and re-run,
  the re-run's selector screenshot shows TSE highlighted
  before the confirming A. Gate-drive flakiness, not a build
  defect; the mis-driven run is a second TFE load data point
  and nothing more is claimed from it.)

**The MAPICON gate clause — not satisfiable in the emulator,
stated plainly.** The brief asked for the missing-icon log
lines visible in the TFE gate run. They do not appear in
either gate log (MAPICON count 0 in both), and the reason is
structural, not a guard failure: the Azahar load never
reaches the loading hook's map render at all. Proof: B26's
gate completed this same load with the UNGUARDED code and
the same absent SE icons — had ObtainMapData run there, the
gate would have died exactly as hardware did (dump 36's
path: DictionaryPreload → progress hook → RenderMap). It
completed, so the call never happens in the emulator load
(the hook's render branch — drawport Lock, throttle timer,
or level-mask state under emulation; undecidable from the
logs and immaterial to the fix). The guard's code path is
compiled in (the MAPICON format string is present in the
shipped ELF) and its logic is the convicted-NULL check
itself; its first true exercise is the hardware card's
Test 1, whose load is the one that killed B26 — the card
names the expected MAPICON block explicitly so the verdict
reads it on sight.

The emulator has never reproduced the flood (B23–B26 hardware
verdicts stand); the gate proves the build boots, loads and
plays through both real menu paths with every carried
instrument firing, and that classes 76/77 still hold. The
flood verdict — and the guard's — is the hardware card's:
builds/test-card-build27.md.
