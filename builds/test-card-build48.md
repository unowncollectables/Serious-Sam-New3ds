# Test card — Build 48 (v1.48.0)

One run on the console, from the CIA:
1. Boot → TFE → load your quick save near the end of Hatshepsut (or play through).
2. **Finish level 1.** On the stats screen press B (or START). The game should go on to load level 2 (Sand Canyon), not close. Level 2's load was slow in B45 (it stalled at 78%), so give it a couple of minutes and note how far the bar gets.
3. **Stylus aim:**
   - In game, drag the stylus on the bottom screen to turn and look. The bottom screen says `STYLUS AIM: ON`.
   - Press SELECT to switch it off and on.
   - Say if it is too fast, too slow or backwards.
4. **FPS:** play a few minutes with a fight. Is it any smoother than B47?
5. Exit via HOME.

Bring back `build48.log`, `build48-witness.log`, `boot.log`.

Log lines that matter:
- `B48 FPSCR`
- `B48 RSPLIT` (where render CPU goes)
- `B48 TOUCHAIM`
- `LOAD begin world=Levels/02_SandCanyon.wld`
- `B28 PHASE ... meaneng=`
