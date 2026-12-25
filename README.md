# Serious Sam for New Nintendo 3DS

Serious Sam Classic, both Encounters, running natively on the New 3DS — one install, your own game data, and a mental amount of enemies.

![New 3DS / New 2DS XL](https://img.shields.io/badge/New_3DS_%2F_New_2DS_XL-1e345b?style=flat-square) ![License: GPL v2](https://img.shields.io/badge/license_GPL_v2-4e679c?style=flat-square) ![Status: in active development](https://img.shields.io/badge/status%3A_in_active_development-8a6232?style=flat-square) ![TFE + TSE: one install](https://img.shields.io/badge/TFE_%2B_TSE-one_install-3d5a80?style=flat-square) ![BYO data](https://img.shields.io/badge/BYO_data-.gro_files-3d5a80?style=flat-square)

[Build from source](phase2/build52/BUILDING.md) · [SD layout and install guide](phase2/build52/INSTALLING.md) · [Test card](builds/test-card-dot-qa-1.52.0.md)

## Contents

[Features](#features) · [About](#about) · [See it in play](#see-it-in-play) · [Getting started](#getting-started) · [Status](#status) · [Feedback](#feedback) · [Source and history](#source-and-history) · [Licence](#licence)

---

## Features

**Both Encounters, one install.** The First Encounter and The Second Encounter live in a single title behind an in-game selector — pick a game, and it loads as itself. One HOME Menu icon, and one data folder per game on the SD card (`sdmc:/sam3ds/data/` for The First Encounter, `sdmc:/sam3ds-tse/data/` for The Second Encounter).

**Played on real hardware.** This isn't an emulator-only demo: the current line is played and tested on a physical New 3DS, deep into the campaign, with fast level loading.

- **C-stick and stylus aiming**, with separate sensitivity for each (50–200%).
- **A sharper bottom screen**, with a clean status and loading display instead of a console firehose.
- **Audio that respects the quiet parts** — quiet sounds are lifted without pushing loud peaks over full scale.
- **Lighter underwater haze**, so terrain stays readable; surface water and land fog keep their original settings.
- **Movement fixes** from the 1.51 line, including the input-poll scaling fix.

## About

**Serious Sam for New Nintendo 3DS** is a fan-made, native port of Serious Sam Classic (The First Encounter and The Second Encounter) for the New Nintendo 3DS family. It is not emulation: the game is compiled from Croteam's Serious Engine source release and runs directly on the console.

The port code is based on [fgsfdsfgs/Serious-Engine](https://github.com/fgsfdsfgs/Serious-Engine) (`psvita`), itself built on [Croteam's original source release](https://github.com/Croteam-official/Serious-Engine).

This repository holds source code and documentation only. It contains no CIA, no retail game data, and no saves. You bring your own PC Classic data (`.gro` files); the port doesn't use Xbox or HD remaster data.

## See it in play

| ![The game selector: The First Encounter highlighted, The Second Encounter below it](assets/screens/sam-selector.png) | ![The First Encounter main menu, with the port's bottom-screen status display](assets/screens/sam-menu.png) |
| --- | --- |
| One install, both games: the selector. | The main menu, and the clean bottom-screen UI. |

| ![The approach to Hatshepsut's temple at Deir el-Bahri in The First Encounter](assets/screens/sam-tfe-temple.png) | ![A Kleer skeleton mid-leap in a temple courtyard in The First Encounter](assets/screens/sam-tfe-fight.png) |
| --- | --- |
| The road to Hatshepsut's temple, Build 57. | A Kleer comes at you in the courtyard, Build 57. |

Captures from the Build 56 and Build 57 verification runs (December 2026), recorded in Azahar at the console's native screen size — a 400×240 top screen over the 320×240 touch screen. The port is played on real hardware; screenshots are mono and can't show frame rate, so see Status for where it stands.

## Getting started

- Use a **New Nintendo 3DS family system**, a compatible homebrew environment, and your own **PC Classic** copies of The First Encounter and The Second Encounter.
- **This repository is source-only.** [Build from source](phase2/build52/BUILDING.md) or use the matching application-only preview. The [test card](builds/test-card-dot-qa-1.52.0.md) identifies the exact tested installer.
- On a new card, follow the [SD layout and install guide](phase2/build52/INSTALLING.md). On an existing card, back up your saves and settings and update the application only. Don't use an older Ports Builder package as an update: v0.1.1 packages 1.49.0.

## Status

**Works great — and still in progress.** The First Encounter plays great on a real New 3DS today; that's played, not promised. The port isn't finished, and it isn't a guaranteed 60 FPS build.

Still in progress:

- Frame-pacing polish: the odd stutter, and more FPS headroom.
- Menus.
- Multiplayer.
- The Second Encounter hardening — it rides in the same install and is being brought up to the same standard.

Old 3DS is out of scope; the port is built for the New 3DS hardware.

## Feedback

For a stall or stutter, include the build version, level and what you were doing, with the log from `sdmc:/sam3ds/` if available. When comparing two builds, use the same save, settings and route.

## Source and history

- [Build 52 source overlay and packaging](phase2/build52/)
- [Build 51.9 notes](builds/test-card-dot-qa-1.51.9.md)
- [Early hardware probes and milestones](docs/history/early-builds.md)
- [Port design and research](docs/full-plan.md)
- Engine base: [fgsfdsfgs/Serious-Engine](https://github.com/fgsfdsfgs/Serious-Engine) (`psvita`), from [Croteam's original source release](https://github.com/Croteam-official/Serious-Engine).

## Licence

The engine and port code are [GPL-2.0](LICENSE). The bundled font atlas is covered by its [SIL Open Font License](phase2/build51/Sources/Engine/Graphics/OFL.txt).

The code licences do not cover the retail game data.
