# TSE witness parity audit — Sam combined title (B33 tree; B34 for auto-discovery)

Read-only audit, Dec 6, 2026. Question: in the combined TFE+TSE title, does
TSE's witness client get everything TFE's gets — its own data root, the
W31LOAD brackets + LOADING_HOOK + W31LIVE heartbeat over its NewGame path,
and (B34) auto-discovery adoption — or is any of it TFE-only by accident?

**Verdict: one real defect (the stream config is read from TFE's root
unconditionally), everything else symmetric by construction.** All TSE
witness evidence to date is gate-side (patch 40 §6, tsenew mode); no TSE
hardware witness capture exists yet, so parity on metal is unproven in
both directions — see the closing note.

Line numbers are B33 (`phase2/build33/`) unless marked B34.

---

## DEFECT 1 — witness.cfg is read from TFE's root for both flavours

`Sources/Engine/Graphics/Gfx_CTR.cpp:759` (`Sam3DSWitnessNetUp`):

```c
FILE *fCfg = fopen( "sdmc:/sam3ds/witness.cfg", "rt");
```

Unconditional TFE path — no reference to `_sam3ds_iSecondEncounter`.
The same file's sampler, ~300 lines later, *is* flavour-aware for the
witness log (`Gfx_CTR.cpp:1050-1053`, §S1 below), and `NetUp` is called
from that sampler (`Gfx_CTR.cpp:1055`) immediately after the per-flavour
log is opened. The client is flavour-aware for its file and flavour-blind
for its config, in adjacent code.

Still present in B34: `phase2/build34/Sources/Engine/Graphics/Gfx_CTR.cpp:808`,
same hardcode; B34's `Witness_CTR.h:54` still documents only
`sdmc:/sam3ds/witness.cfg` (B34 demotes the cfg to "an optional override
only" — `Witness_CTR.h:28` — but the override it reads is still TFE's).

Consequences:

- **`sdmc:/sam3ds-tse/witness.cfg` is never opened by any shipped
  build.** It is a dead file. Both gate scripts write it
  (`phase2/build33/azahar-gate.sh:87`, `azahar-gate-deep.sh:87`) with
  contents identical to the TFE file (`ip=127.0.0.1`), so every gate run
  masked the defect: TSE's effective config was always TFE's file.
- On hardware, a TSE-only unicast `ip=`/`port=` override is silently
  ignored — TSE streams to the broadcast default (or, B34, adopts a
  beacon; §A below) regardless of what the TSE cfg says.
- Cross-flavour bleed: a stale TFE cfg (e.g. an old manual-unicast `ip=`
  from the pre-discovery era) silently becomes TSE's stream target too,
  and in B34 also TSE's bind port and its post-beacon-loss fallback
  target (`sinBase`, B34 `Gfx_CTR.cpp:666-676` + `808`).

Severity: moderate. The stream still works for TSE (broadcast default;
B34 beacon adoption), so this never cost a capture — but the per-flavour
override contract is broken, and the fallback path inherits the bleed.

Fix shape (not applied — audit only): build the cfg path from the same
`_sam3ds_iSecondEncounter ? "-tse" : ""` pattern the sampler already
uses for the log path at `Gfx_CTR.cpp:1050-1053`, and correct
`Witness_CTR.h`'s doc line to match.

---

## Symmetric by construction

### S1. Witness log file — per-flavour, correctly ordered

`Gfx_CTR.cpp:1048-1053` (`Sam3DSWitnessSamplerProc`): the log path is
`sdmc:/sam3ds%s/%s-witness.log` with `-tse` selected by
`_sam3ds_iSecondEncounter` — the same pattern as the engine log
(`Sources/SeriousSam/BootMark3DS.cpp:52`). Ordering is guaranteed:
`Sources/SeriousSam/SeriousSam.cpp:817-832` runs
`Sam3DS_RunGameSelect()` *before* `SE_InitEngine` and any driver init
(its comment: selection is applied "BEFORE anything reads the flavour
flag"); the flag itself is set at `Sources/SeriousSam/GameSelect3DS.cpp:665`.
`Sam3DSWitnessInit` is only reached from CTR driver init
(`Gfx_CTR.cpp:2439`), so the sampler always starts with the flavour
final. Gate proof the TSE path lands where expected:
`azahar-gate.sh:223` collects `$SDMC/sam3ds-tse/build33-witness.log`,
and patch 40 §6 files the TSE witness file's full contents.

### S2. W31LOAD brackets — one GameMP, both flavours

`Sources/GameMP/Game.cpp`: `newgame` begin/end at 1171/1245 (with
failure ends at 1186/1220/1233), `joingame` at 1256/1306, `loadgame`
at 1317/1374. GameMP is the only game library in the tree (there is no
`Sources/Game/`); both flavours' `CGame::NewGame/JoinGame/LoadGame`
are these functions. TSE's bracket in the gate opened for its own
world, `Levels/LevelsMP/1_0_InTheLastEpisode.wld` (patch 40 §6).

### S3. LOADSTATE stage mirrors — shared engine code

Every `Sam3DSLoadMark` call site is in flavour-agnostic engine code:
`Sources/Engine/World/WorldIO.cpp:113,160,229,292,298,307,347,763`
(load-begin → entities-created), `Sources/Engine/Base/Stream.cpp:310`,
definition + central witness mirroring at
`Sources/Engine/Base/Memory.cpp:480`. The load-progress counters ride
`CTR_gLoadCounts`, written by `Sources/Engine/Base/ParallelPreload.cpp:942-953`
— again shared engine, driven identically by TSE's load (gate:
`loaddone → 1584`-equivalent progression, 926 entities, patch 40 §6).

### S4. LOADING_HOOK — shared GameMP hook

`Sources/GameMP/LoadingHook.cpp:138` stamps waypoint 22
(`SAM3DS_WP_LOADING_HOOK`) at the hook's render entry; the hook is
GameMP's, installed by the shared `CGame` both flavours run. TSE gate:
LOADING_HOOK present in-window (patch 40 §6).

### S5. W31LIVE heartbeat — engine sampler, shared state

The sampler (`Gfx_CTR.cpp`, engine) reads `CTR_gLoadCounts`
(defined `Gfx_CTR.cpp:57`; sampled at `Gfx_CTR.cpp:1142-1145`) plus the
load-bracket state (`Gfx_CTR.cpp:708ff`) — no flavour branch anywhere
in the read path. TSE gate: `live=LOAD ×664-692` in-window, `STILL ×0`
(patch 40 §6) — the discriminator behaves identically over a TSE load.

### S6. W31STEP chain trace — both entity libraries

One emit site in each of `Sources/Entities/Player.cpp` and
`Sources/EntitiesMP/Player.cpp`; whichever library a flavour loads,
the trace is in it. TSE gate: W31STEP present (patch 40 §6).

### S7. Everything else in the client

Stamps (SubMain/DoGame in `Sources/SeriousSam/SeriousSam.cpp`), the
cell/ring, the sampler and shot threads (`Gfx_CTR.cpp:1325ff`) are
single shared engine/exe code; flavour is a runtime mount chosen once,
before any of it starts (S1). No per-flavour divergence exists to find.

---

## A. B34 auto-discovery — works per-flavour, with Defect 1's asterisk

B34 `Gfx_CTR.cpp`: there is exactly one live target,
`Sam3DS_sinWitness`, shared by both emitters (lines and screenshot
chunks) — `661-676`. `Sam3DSWitnessDiscPoll` (`896`, called once per
sampler wake at `1263`) adopts a `W2BEACON`'s recvfrom source verbatim
as that target and reverts to `Sam3DS_sinBase` after 10 s of beacon
silence; `disc=` rides every W31 line (`1363`, `1381`). Flavour enters
none of it: one sampler per process, flavour fixed before it starts
(S1). **Adoption is flavour-symmetric by construction.**

The asterisk is Defect 1, demoted but not fixed: `sinBase` — the
pre-adoption target and the revert fallback — is `NetUp`'s product,
i.e. the TFE-rooted cfg read (B34 `Gfx_CTR.cpp:808`). In the normal
path (app running, beacons live) adoption wins within ~2 s for both
flavours equally; the asymmetry only surfaces in the fallback window
(app closed, beacons silent >10 s, or bind failed), where a TSE
session falls back to a target configured from TFE's folder.

## Observation (not a defect)

The stream tag is identical for both flavours: `SAM3DS_WITNESS_TAG`
is built from `SAM3DS_BUILD_NUMBER` only (both trees' `Gfx_CTR.cpp`).
Flavour is recoverable from `W31HEAD`'s `file=` field (the per-flavour
log path, S1), so a receiver *can* attribute a stream — but the tag
alone doesn't say which game is running, where the file channel
carries flavour in the filename itself.

## Closing note — what would prove parity on metal

The first TSE hardware run should check three lines: the witness log
present at `sdmc:/sam3ds-tse/buildNN-witness.log`, its `W31NET` line's
target (broadcast vs a cfg/beacon target — the Defect-1 tell is a
target that matches TFE's cfg rather than anything TSE-side), and
(B34) a `W31DISC adopted` line. Until then TSE witness parity rests on
the gate evidence above plus this source audit.
