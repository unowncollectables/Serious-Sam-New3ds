# Serious Sam: The First Encounter · New 3DS preview 1.51.9

The application-only CIA used for testing contains no retail game data. Keep
your existing data directories, and back up saves and settings before trying
the preview.

| Identity | Value |
|---|---|
| In-game log banner | Serious Sam 3DS Build 51 Dot QA9 |
| Title ID | `00040000053A1300` |
| Raw title version | `1849` |
| Tested CIA SHA-256 | `ca203dfcbe8aee0e7709207333b6b75a8bfff5d732137377ec0c543570bbca0c` |
| Tested executable content SHA-256 | `8f74098656595990b3f4fea717c17181c6a5a09b6297c607393205be2de4d398` |

Repackaging can produce a different CIA hash because the ticket and title
metadata signatures can change. A clean source rebuild can also embed different
source paths. The hashes above identify the exact hardware test package, not
every rebuild.

## What changed

- Forward and backward Circle Pad movement are no longer scaled by the
  interval between input polls. The sharp bottom-screen labels and the
  right-hand stylus, left-hand stylus and stick aiming modes remain.
- The renderer skips mapping work for some planes that won't be drawn and
  processes pairs of draw indices on ARM11 without changing the resulting
  bounds or rebased index words.
- The continuous witness logger and its network/screenshot output are off.
  Normal build logs and the out-of-memory log remain. This is separate from
  the other rendering savings; the logger switch alone did not improve the
  matched Azahar timing test.

## Verification

- **Physical New 3DS:** the preview was play-tested and reported playable,
  with slight remaining stutter and quiet audio. This was not a controlled
  on-device FPS comparison or a complete campaign clear.
- **Azahar:** the executable from the tested package ran Hatshepsut, Sand
  Canyon, Tomb of Ramses and the Great Pyramid. A new Tomb save was written
  and reloaded, older saves still loaded, and a truncated scratch save
  recovered from its backup. All three aim modes and the sharper controls
  text were checked.
- **Measured emulator sample:** the combined changes to diagnostics and
  index preparation reduced matched Hatshepsut courtyard frame time by
  about 0.4 ms per pair at the median. This is not an FPS claim for hardware.

See [building the preview](../phase2/build51/BUILDING.md) for the source build.
