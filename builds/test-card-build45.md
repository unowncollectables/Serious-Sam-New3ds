# Test card — Build 45 (v1.45.0)

One run on the console, from the CIA:
1. Boot → TFE → NEW GAME → Hatshepsut. **Let the intro play without skipping**, past where B44 blew up. Then play for ~2 minutes.
2. Watch for: the textures/geometry "exploding", the freeze, and whether the bottom-screen text is readable or blocks.
3. Exit via HOME.

Bring back `build45.log`, `build45-witness.log`, `boot.log`, and a video if you can.

Lines that matter: `B45 BADIDX`, `B45 BADPOS` (broken draws dropped: they name the texture), `B45 HEAVY` (frames over 1 MB of vertices), `W44CENSUS`/`W44SLOT` (only if it freezes).
