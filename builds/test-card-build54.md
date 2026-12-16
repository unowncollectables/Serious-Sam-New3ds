# Serious Sam: The First Encounter · New 3DS preview 1.54.0 (Build 54)

**Not built yet.** This build was written in a cloud session that can't
compile the full port or run Azahar, so it has not been compiled, packaged
or run. Build it with [the 1.54.0 build steps](../phase2/build54/BUILDING.md);
if it fails to compile, the log of the failure is the most useful thing to
send back.

| Identity | Value |
|---|---|
| In-game log banner | Serious Sam 3DS Build 54 Dot QA0 |
| Main log | `sdmc:/sam3ds/build54-dotqa0.log` (TSE: `sdmc:/sam3ds-tse/build54-dotqa0.log`) |
| Title ID | `00040000053A1300` (same app, installs over 1.53.0) |
| Raw title version | `1888` |

## What changed since 1.53.0

- **Options menus:** press **R** to apply in the advanced/game options lists
  (and the video and audio options). Before, the pad could change those
  settings but had no way to reach APPLY.
- **NETRICSA:** **D-pad left/right** goes to the previous/next message,
  **L/R** to the previous/next category. A, B/START and D-pad up/down work as
  before.
- **Multiplayer:** the 3DS network service now starts when you open
  NETWORK in the main menu. Before, network menus had no working sockets.
- Everything from 1.53.0 (async log writer, SPIKE lines, `fxlow.txt`) is
  still in.

## What to try on the console

1. Back up `sdmc:/sam3ds/data/SaveGame/` and install over 1.53.0 as usual.
2. **Boot and menu:** Options → Advanced (or Game) options, change one
   setting with the D-pad, press **R**. It should apply.
3. **In a level** (Hatshepsut is ideal): play a few minutes, then open
   NETRICSA (double-tap X) and use D-pad left/right and L/R. B leaves.
4. **Slow spots:** go to your known low-fps spots, then try once more with
   an empty file `sdmc:/sam3ds/fxlow.txt` (restart the game first). Delete
   it afterwards.
5. **Network (optional):** main menu → NETWORK → Join. The log should show
   `SAM3DS B54 NET socInit rc=00000000 ... up=1`.
6. **TSE (if installed):** pick The Second Encounter at the chooser, start a
   level and open NETRICSA once.
7. Send back `build54-dotqa0.log` (and the TSE one if you played it) and
   which spots felt slow.

## Reading the log

- `SAM3DS B54 NET socInit ... up=1`: network ready. `up=0` with a nonzero rc,
  or `socInit skipped`, means it couldn't start (usually memory).
- `SAM3DS B53 SPIKE ... fx=a/b ms`: time spent on water/fire textures in a
  slow frame. A big `fx` number is the sign that the texture scaling is the
  cost worth fixing next.

See [the patch record](../phase2/patches/60-build54.md) for the details.
