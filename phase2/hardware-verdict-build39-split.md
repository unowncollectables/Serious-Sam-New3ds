# SERIOUS SAM — Build 39 SPLIT-TEST HARDWARE VERDICT

**Inputs:** `build39.log` (engine, 727 lines), `build39-witness.log` (sampler, 185 lines / 88 samples), `boot-929611c6.log` (cumulative boot-marker log; the Build 39 boot is its final entry). Build: B39 / v1.39.0, run per `builds/test-card-build39-split.md`. Companion verdict: `hardware-verdict-build40.md`.
**Filed:** Dec 8, 2026, from Nate's returned logs.

---

## HEADLINE — THE SPLIT IS DECIDED: B39 PARKED IDENTICALLY. THE SEAT IS IN CARRIED CODE.

**B39 did not get past the selector/init span. It parked at the exact same point as B40 — after the TSFIX reload receipt, before the first presented frame. Menu: never reached. Game: never reached.**

Consequence, stated plainly:

- **B40's delta is ACQUITTED as a set.** Neither the KEYS-pill arbitration nor the SHDCHK gating fix caused the park — B39 contains neither change and died in the identical place, in the identical shape. The prime suspect named in the B40 verdict is cleared by this run. No one-change bisect inside B40 is needed or useful.
- **The seat is in carried code: the post-TSFIX init span** — the un-stamped span after the TSFIX reload print (end of `InitDriver_CTR`) and before the first completed frame, in code B39 and B40 share and that the Azahar gate also cannot see. **The instrumented B41 prep lane owns it now**: its job is to stamp that span so the next hardware run names the exact line, instead of a third silent park.
- **The world-appearance question remains UNANSWERED** — a second run has now died before reaching the world. It stays in the queue behind the park's conviction; nothing about the GPU fetch span can be tested on hardware until a build presents frames there.

## 1. Session shape — a fingerprint match with B40

**One boot.** The boot-marker log's final entry is the BUILD 39 boot: the combined-title stub ran its selector (`SELECT detect tfe=1 tse=1 last=tfe` → `SELECT choice=tfe ui=1`), markers M5a…M12-gfxinit, and handed off to the engine — the same as B40.

**The engine parked at the end of graphics init and never drew a frame — identically to B40:**

- The engine log is **727 lines — exactly B40's length** — and its **final line is the same TSFIX receipt**: `SAM3DS B38 TSFIX settings populated; 77 stripped textures reloaded`. Nothing after it: no FRONTEND print, no menu draw record (CLIPLOG count **0**), no level load, no "game on". The two engine logs are line-count-identical and end on the same receipt; the init path ran the same course and stopped at the same wall.
- The sampler (W31HEAD: core=2, streaming from gfx-init) watched the same frozen picture: **all 88 samples read wp=UPLOAD(8)**; the stamp sequence moved during uploads (seq 221 → 435, the same values as B40) and then **froze at 435 for the remaining 87 samples**; dwell climbed monotonically 9 ms → **434,745 ms**. In every sample: `engframes=0 frames=0 draws=0`.
- The display pipeline stayed alive underneath: vblank counters advanced steadily ~60/s (492 → 26,623) and `gxpend` sat pinned at **1/32** in 87 of 88 samples. The screen kept refreshing the bootstub selector's last frame — from the player's seat, a stall at the first select screen, exactly as with B40.
- **live=MOVE: 0 samples.** No session bracket ever opened (`bracket=-`, `loadvalid=0`, tick counters 0 throughout). No "game on" banner exists in this log — the session never left init.
- **How it ended: not recorded.** No crash dump, no exception, no W31PARK receipt, no W31END, no exit lines. The witness log simply stops mid-dwell at 434,745 ms; the end of the session is Nate stopping it, and his returned logs are the only record.

## 2. Duration — the card's two minutes vs the run's seven

The test card said two minutes of no movement would be answer enough. The recorded dwell is **434.7 s ≈ 7 min 15 s** — Nate let it run roughly as long as the B40 run (444.8 s), not the card's two minutes. The extra five minutes changed nothing: the verdict was already determined by the first frozen samples (seq pinned at 435, zero frames, dwell climbing), and every sample after that is the same sample. The split answer does not depend on the longer wait.

## 3. Receipts collected before the park

- **TSFIX — FIRED on this binary too.** The reload completed and printed its receipt as the engine log's last line: 77 stripped textures reloaded. The guilty input was recorded on the way in, identical to B40: **64 CLAMPDUMP lines, every one `normsize=0`**.
- **Zero dropped uploads, run-wide** (`upload dropped` count: **0**) — the M3-ordering line holds again.
- **Texture census ran:** 332 TEXCHK lines, matching B40's census shape (frontend capture census + TSFIX reload block).
- **Registry (CTR_MAXTEXTURES 8192) — still NO RECEIPT on hardware.** The session died in init, before the in-game population that fills the registry ever existed — on this binary exactly as on B40. Unproven, not failed; it cannot be exercised until a build survives init.
- **HUD — never drawn** (frames=0). No receipts exist.
- **Menu / load / game receipts — none.** No menu was drawn, no load bracket opened, no level was touched. There is nothing further down the session to report because the session never went further.

## 4. The Witness on this run

- **Streamed healthily through the entire park:** 88 samples, final counters **net=182 sent / 0 errors**, `live=FLOW` in every sample, fbtimo=0 / fbmaxwait=0 throughout. This verdict's timeline is its evidence, as B40's was.
- **Discovery did NOT fire.** `discrx=0` in all 88 samples; the socket stayed on broadcast. Sam's fifth consecutive broadcast-only hardware run (B34/B35/B36/B40/B39).
- **Colour probe — fired at gfx-init, both arms, identical to B40:** A (cur565) sums r=69590 g=109847 b=51864; B (ppf-rgba8) r=69204 g=109546 b=51129 — the same numbers as the B40 run, no zero channel in either arm. Same stated limit: the stills went to the app, are not in these files, and show the boot-era framebuffer — they answer nothing about the world.
- **Marker-gated instruments — not armed, no readings claimed** (the split card asked for none).

## 5. What this convicts, and what happens next

| Question | Answer |
|---|---|
| Did B39 pass init? | **No** — parked post-TSFIX, pre-first-frame, identical to B40 |
| Is B40's delta (KEYS arbitration / SHDCHK gating) the cause? | **Acquitted as a set** — B39 has neither change and parked identically |
| Where is the seat? | **Carried code, the post-TSFIX init span** (after the TSFIX print at the end of `InitDriver_CTR`, before the first completed frame) — un-stamped in both builds, which is why two runs have now died silently in it |
| World textured or flat on the real GPU? | **Still UNANSWERED** — no hardware run has reached the world since this park appeared |
| Registry 8192 / HUD heal on hardware? | **Still unproven** — unreachable until init survives |

**Consequence for the B41 prep lane:** the lane's target narrows from "B40's changes plus the span" to the span alone. B41 must stamp the post-TSFIX → first-frame path densely enough that a hardware park names its line from the Witness stream, and the KEYS arbitration can ride along unindicted — it is no longer a suspect, and removing it is no longer a fix hypothesis. Until a build presents its first frame on hardware, every downstream question (menu, load, HUD, registry, the world itself) is blocked behind this one span.

**Status: SPLIT TEST ANSWERED — identical park. B40's delta acquitted; the seat is carried code in the post-TSFIX init span; the instrumented B41 lane takes it.**
