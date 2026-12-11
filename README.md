# Serious Sam for New Nintendo 3DS

**Playable preview: The First Encounter.** The current source version is
**1.52.0**. It keeps the sharper bottom screen and movement fixes from 1.51.9,
adds separate stylus and C-stick sensitivity, raises quiet audio without
pushing already-loud peaks over full scale, and reduces some rendering work.
Underwater haze is lighter so terrain is easier to see. Surface water and
land fog keep their original settings.

Earlier previews were played on a physical New 3DS. This version has Azahar
checks; physical frame pacing, volume and underwater clarity still need a
console check. This is not a finished port or a guaranteed 60 FPS build.
Old 3DS and The Second Encounter are outside the scope of this preview.

## Getting started

- Use a **New Nintendo 3DS family system**, a compatible homebrew environment,
  and your own **PC Classic** copy of Serious Sam: The First Encounter. The port
  doesn't use Xbox or HD remaster data.
- **This repository is source-only.** It doesn't contain a CIA, retail game
  data, or saves. [Build from source](phase2/build52/BUILDING.md) or use the
  matching application-only preview. The [test card](builds/test-card-dot-qa-1.52.0.md)
  identifies the exact tested installer.
- On a new card, follow the [SD layout and install guide](phase2/build52/INSTALLING.md).
  On an existing card, back up your saves and settings and update the
  application only. Don't use an older Ports Builder package as an update:
  v0.1.1 packages 1.49.0.

## Feedback

For a stall or stutter, include the build version, level and what you were
doing, with `sdmc:/sam3ds/build52-dotqa0.log` if available. When comparing two
builds, use the same save, settings and route.

## Source and history

- [Build 52 source overlay and packaging](phase2/build52/)
- [Build 51.9 notes](builds/test-card-dot-qa-1.51.9.md)
- [Early hardware probes and milestones](docs/history/early-builds.md)
- [Port design and research](docs/full-plan.md)
- Engine base: [fgsfdsfgs/Serious-Engine](https://github.com/fgsfdsfgs/Serious-Engine)
  (`psvita`), from [Croteam's original source release](https://github.com/Croteam-official/Serious-Engine).

## Licence

The engine and port code are [GPL-2.0](LICENSE). The bundled font atlas is
covered by its [SIL Open Font License](phase2/build51/Sources/Engine/Graphics/OFL.txt).
The code licences do not cover the retail game data.
