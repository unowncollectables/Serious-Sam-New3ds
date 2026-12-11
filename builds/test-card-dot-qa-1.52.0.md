# Serious Sam: The First Encounter · New 3DS preview 1.52.0

The tested CIA contains one application content file and no RomFS or retail
game data. Back up your existing saves and settings before updating.

| Identity | Value |
|---|---|
| In-game log banner | Serious Sam 3DS Build 52 Dot QA0 |
| Title ID | `00040000053A1300` |
| Raw title version | `1856` |
| Tested CIA SHA-256 | `262d86a7f5750ea92b0f0e86b39a9a7881bdd8050852410150861ed9c25f1380` |
| Tested executable content SHA-256 | `5e2ebc0c653a724ab0af2175f16701a0a402bfcd428120e90a35f3b57b8b7969` |

The hashes identify the sealed test build, not every clean source rebuild.
Source paths, SDK versions, and packaging metadata can affect rebuild hashes.

## What changed since 1.51.9

- **Graphics:** reduce redundant visibility work, share vertex-buffer
  descriptors when draws fit the same page, and emit the single-parameter
  GPU command directly when safe; other commands still use the SDK path.
- **Water:** use 65% of the authored fog or haze opacity only with the player
  camera underwater and a contributing swimmable sector. Water tint is kept;
  dry scenes, surface water and land fog aren't intentionally changed.
- **Controls:** adjust stylus and C-stick aiming independently in
  **Options → Aim Sensitivity**, from 50% to 200%. Defaults are unchanged.
- **Audio and logging:** make quiet sounds louder with headroom for peaks;
  remove routine controller SD log writes from gameplay while keeping
  crash and normal diagnostic logs.

## Verification

- Azahar ran the executable extracted from the exact CIA through the normal
  Quick Load menu into Oasis and Dunes. Tests used disposable save copies;
  the original saves and the copies were byte-identical after loading.
- A separate instrumented Oasis A/B/A held the underwater camera still.
  With the lower haze, stonework became more distinct while staying blue.
  Restoring the original opacity reproduced the original image.
- Earlier previews were played on hardware. No physical FPS, speaker
  loudness or complete campaign-clear claim is made for 1.52.0.

See [building the preview](../phase2/build52/BUILDING.md) and the
[install guide](../phase2/build52/INSTALLING.md).

## Source rebuild check

The Build 52 overlay was compiled and packaged from the pinned 1.51.9
upstream/overlay baseline. The resulting package had the matching title ID,
raw version and no RomFS. The rebuilt and sealed ELFs agree on the addresses
and sizes of executable code, writable data and BSS. All differing code and
writable-data bytes were at relocation sites. An absolute-path difference
in a clean checkout is a reason to expect a different package hash.
