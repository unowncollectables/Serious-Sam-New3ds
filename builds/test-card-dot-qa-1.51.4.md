# Serious Sam: The First Encounter · New 3DS test build 1.51.4

Private test installer. The CIA contains the application only, not the retail game data. Use the same First Encounter data layout as the previous build. Back up your existing saves and settings before trying it.

- Title ID: `00040000053A1300`
- Version: `1844`
- SHA-256: `6bcfc924dd32faa9c5278ab0119c04df1df582687de2dd10e2a5e2b5f52f2475`

## What changed

- Batches renderer cache flushes without reducing quality. For matched Azahar renderer windows, median p95 frame time dropped from 34.6 to 28.0 ms with identical geometry and draw counts.
- Reuses a small, scoped pool of archive handles while precaching. This keeps the default preference for loose overrides and avoids reopening the same archive for every resource. The exact installer recovered a truncated Karnak quicksave from its backup, and both disposable input files were byte-for-byte unchanged.
- Avoids storing both complete copies of large model frames at once when the stock normal-quality path converts them. The retained model vertices are identical to stock output; high-quality assets keep their existing precision. The exact installer loaded The Great Pyramid. After dismissing the briefing, aiming and walking changed the camera and position as expected. A diagnostic build with the same model conversion also made the real Sacred Yards transition.

The exact installer also started Hatshepsut on Normal, wrote a disposable save, and reloaded Sand Canyon, where movement and the shell pickup worked. No full campaign clear was performed.

## Test next on hardware

1. Use your current data and settings. Play the Hatshepsut opening and compare the same Sand Canyon area for stutter.
2. Reload a backed-up Karnak save. Test movement, aiming, and firing after the load.
3. If you have late saves, try the Dunes-to-Suburbs and Sacred Yards-to-Great Pyramid transitions. The Suburbs transition fix and a later Luxor memory workaround are still experimental and are not included.
4. If a map stalls or the system returns to HOME, note the last action and keep the latest game log. Hardware FPS, physical audio, and a complete campaign clear have not been verified.
