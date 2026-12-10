# Serious Sam for New Nintendo 3DS

**Playable preview: The First Encounter.** Build **1.51.9** has been played
on a physical New 3DS. It still has a little stutter and the default audio
can be quiet. This is not a finished port or a guaranteed 60 FPS build.
Old 3DS and The Second Encounter were not tested for this preview.

1.51.9 includes the forward Circle Pad movement fix, sharp bottom-screen
controls, and rendering and save/load improvements. The continuous witness
logger is off; regular logs and out-of-memory reports are still available.

## Getting started

- You'll need a **New Nintendo 3DS family system**, a compatible homebrew
  environment, and your own **PC Classic** copy of Serious Sam: The First
  Encounter. The port doesn't use the Xbox disc or the HD remaster data.
- **This repository is source-only.** It does not include a CIA, retail game
  data, or saves. Use a matching preview CIA that you already have or build
  it from source. See the [1.51.9 build and test notes](builds/test-card-dot-qa-1.51.9.md).
- For a new install, use the [current SD layout and install guide](phase2/build51/INSTALLING.md)
  to copy your own First Encounter data under `sdmc:/sam3ds/data/`.
- Updating an existing install? Back up your saves and settings, then update the
  application only. Ports Builder v0.1.1 still packages 1.49.0 and can overwrite
  existing settings when copying to SD. Don't rerun it over your current card
  just to try this preview.

## What has been tested

The 1.51.9 installer was play-tested on New 3DS. Azahar checks separately
covered Hatshepsut, Sand Canyon, Tomb of Ramses (new and old saves and backup
recovery), and gameplay in the Great Pyramid. This is not a full campaign
clear. See the [test card](builds/test-card-dot-qa-1.51.9.md) for the build
identity and the difference between emulator and hardware results.

If you report a stall, include the build version, level, what you were doing,
and `sdmc:/sam3ds/build51-dotqa9.log` if available. For a performance comparison,
reuse the same save and settings on both builds.

## Source and history

- [Build 51 source overlay and packaging](phase2/build51/)
- [Early hardware probes and milestones](docs/history/early-builds.md)
- [Port design and research](docs/full-plan.md)
- Engine base: [fgsfdsfgs/Serious-Engine](https://github.com/fgsfdsfgs/Serious-Engine)
  (`psvita`), from [Croteam's original source release](https://github.com/Croteam-official/Serious-Engine).

## Licence

The engine and port code are [GPL-2.0](LICENSE). The bundled font atlas is
covered by its [SIL Open Font License](phase2/build51/Sources/Engine/Graphics/OFL.txt).
The code licences do not cover the retail game data.
