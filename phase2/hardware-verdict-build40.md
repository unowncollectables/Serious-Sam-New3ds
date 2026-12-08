# SERIOUS SAM — Build 40 HARDWARE VERDICT

**Inputs:** `build40.log` (engine, 727 lines), `build40-witness.log` (sampler, 189 lines / 90 samples), `boot-78af6d7d.log` (cumulative boot-marker log; the Build 40 boot is its final entry). Build: B40 / v1.40.0, the diagnostic build of patch 47, run per `builds/test-card-build40.md`.
**Filed:** Dec 8, 2026, from Nate's returned logs.

---

## HEADLINE — NATE'S VERDICT (his eyes outrank every log reading, always)

**B40 DID NOT LOAD AT ALL on hardware. It stalled at the FIRST SELECT SCREEN; Nate waited 7 minutes before giving up. No menu, no load, no game.**

That is the verdict of record. Everything below is the logs being made to agree with it — and they do, in detail: the sampler's frozen dwell is **444.8 s ≈ 7 min 25 s**, matching his 7 minutes, and the engine never presented a single frame after the selector, so the frozen select screen is literally what was on his display for the entire wait.

**The world-texture question this diagnostic was built to answer is MOOT — UNANSWERED, not failed.** The run never reached the world. Nothing in this document claims textured-or-flat from counters, and no counter in these logs could.

---

## 1. Session shape — what the logs prove

**One boot.** The boot-marker log contains exactly one BUILD 40 boot (its last entry). The combined-title bootstub ran its selector: `SELECT detect tfe=1 tse=1 last=tfe` → `SELECT choice=tfe ui=1` → markers M5a…M12-gfxinit, and handed off to the engine. The stub's own choice was recorded and the engine demonstrably launched (the engine log exists and ran ~25 s of init) — so the stub accepted a launch choice at least once. What Nate then saw never changed again, for the reason below.

**The engine parked at the end of graphics init and never drew a frame.**

- The engine log runs: startup → archives (t=4296 ms) → sound/input init → `GAT_NONE requested; upgrading to GAT_CTR` (line 286) → `CTR context created` (line 303) → frontend texture capture/upload census → the TSFIX reload — and its **final line, 727 of 727, is the TSFIX receipt**: `SAM3DS B38 TSFIX settings populated; 77 stripped textures reloaded`. There is no line after it. No FRONTEND print, no menu draw record (CLIPLOG count for the whole log: **0**), no level load, no "game on".
- The sampler (W31HEAD: core=2, streaming from gfx-init, engine t=24828 ms) tells the same story from outside: **all 90 samples, spanning ~446 s, read wp=UPLOAD(8)** with the dwell climbing monotonically **5 ms → 444,822 ms**. The engine's stamp sequence moved during the upload phase (seq 221 → 435) and then **froze at 435 for the remaining 89 samples**. In every sample: `engframes=0 frames=0 draws=0`.
- The display pipeline stayed alive underneath the park: the vblank counters (vbt/vbb) advanced steadily ~60/s for the whole window (448 → 27,183) and `gxpend` sat pinned at **1/32** in 89 of 90 samples. The screen kept refreshing the last presented framebuffer — the bootstub selector's frame — which is why Nate's description is "stalled at the first select screen": no new frame was ever presented to replace it.
- **live=MOVE: 0 samples.** No session bracket ever opened (`bracket=-`, `loadvalid=0` throughout; tick counters tkwp/tkms/tkmax = 0 in all 90 samples). This is not B36's trap — there is no "game on" banner lying here; there is no banner at all. The session never left init.
- **How it ended: not recorded.** No crash dump, no exception, no W31PARK receipt (zero in the witness log — the park detector never printed; the park is proven by the frozen stamp + climbing dwell + zero frames, not by a PARK line), no W31END, no exit lines in any file. The witness log simply stops mid-dwell at 444,822 ms. The end of the session is Nate giving up at ~7 minutes — his account is the only record of it, and the dwell clock corroborates it.

## 2. Receipts collected before the park

- **TSFIX — FIRED on hardware.** The reload completed and printed its receipt (the engine log's last line): 77 stripped textures reloaded. The B38 census instrument recorded the guilty input on hardware on the way in: **64 CLAMPDUMP lines, every one `normsize=0`** — the zero-TS state, present on the real console exactly as in Azahar, and the reload is the fix answering it.
- **Zero dropped uploads, run-wide.** `upload dropped` count in the engine log: **0** (B36's hardware run had 20; its menu was destroyed by them). The M3-ordering + hardening line holds on hardware for everything that uploaded before the park.
- **Texture census ran.** 332 TEXCHK lines: 128 post-frms / 128 at-capture (the frontend capture census; head pairing verified — at-capture name=1 chk=1ac2e85c == the post-frms checksum for the same texture) and 76 at-upload lines in the TSFIX reload block interleaved with 175 F1-upload lines.
- **Registry (CTR_MAXTEXTURES 8192) — NO RECEIPT, unproven on hardware.** No census or generation line in either log exercises the raised cap, and the session died in init, long before the in-game population (~1,150 handles) that filled the 1024 registry in Azahar ever existed. Not failed — never reached. Azahar's frame-proven HUD heal remains an emulator-side result until a hardware run gets there.
- **HUD — never drawn.** frames=0 for the session. No HUD receipts exist. Moot for this run, like the world.

## 3. The Witness on this run

- **Streamed healthily through the entire park:** 90 samples, final counters **net=186 sent / 0 errors**, `live=FLOW` in every sample, fbtimo=0 and fbmaxwait=0 throughout. The sampler watched the park and reported it faithfully — this verdict's timeline is its evidence.
- **Discovery did NOT fire.** `discrx=0` in all 90 samples; the socket stayed on broadcast (255.255.255.255:39731, rc=0, disc=listen). Sam's fourth consecutive broadcast-only hardware run (B34/B35/B36/B40). The app-side unicast adoption beacon remains the leading fix direction.
- **Colour probe — fired at gfx-init, both arms.** W31COLOUR A (cur565): rnz=gnz=bnz=24000/24000, sums r=69590 g=109847 b=51864. B (ppf-rgba8): rnz=gnz=bnz=24000, bytenz=96000×4, sums r=69204 g=109546 b=51129. The two arms' censuses agree within ~1% and no channel is zero in either — a clean capture-path receipt. **Limits, stated plainly:** each arm transmitted a 200×120 RGB565 still (W2SHOT frames 1 and 2, 35 chunks / 48,000 B each) over the stream to the app; the image bytes are **not in the returned files**, so the stills cannot be inspected here. Their content was the boot-era framebuffer at gfx-init — not the menu, not the world — and they answer nothing about the question this run was built for.
- **Marker-gated instruments — NOT ARMED, no readings.** Zero lines matching VISCHK, SHDCENS, SHDCHK, SAMPLERCHK, F4AB, or NOREAD in either log. No marker files were on the card (the test card did not ask for any). Nothing is claimed from them.
- **Nate's app verdict tap:** not present in the returned files (three raw logs, no packet metadata). His verbal verdict above is the headline of record.

## 4. Convicting the stall — suspect ranking

**The park's seat, as far as these logs can see:** inside the un-stamped span **after the TSFIX reload print (end of InitDriver_CTR) and before the first completed frame**. The span carries no stamps and no prints in either log, so the exact line is *not* proven by this evidence — what follows is a ranking for the next lane, not a conviction.

1. **Prime suspect — B40's KEYS-pill arbitration.** It is B40's only *functional* (non-instrument) change, and it lives in the frontend/input span where the park sits: the pill became a pure indicator and SELECT now toggles the overlay in non-game states via `hidScanInput`/`hidKeysDown` (the GameSelect pattern), per patch 47. Two facts sharpen the suspicion. First, **the Azahar gate never exercised it**: patch 47 records the arbitration as "not gate-exercised (harness drives A only) — code-reviewed + pattern-proven" — the SELECT path had zero gate coverage, so a hardware-only input-path defect there is fully consistent with the gate passing. Second, the arbitration path left **zero trace in the logs** (KEYS/TouchKB/arbitration grep count in the engine log: 0) — it either never ran or ran and wedged without printing; the logs cannot distinguish, which is itself the instrumentation gap the next lane has to close.
2. **Below it — the SHDCHK gating fix.** B40's other landed change, but it only re-gates two print blocks on the hudab marker; no marker was on Nate's card, so those blocks should never have executed. It also sits in the HUD path, not the init/frontend span. Named for completeness; nothing in the logs points at it.
3. **Acquitted by absence — the marker-gated instruments** (SHDCENS/BUICENS/VISCHK class): not armed, zero lines, cannot have wedged what they never ran in.
4. **Acquitted by prior proof — the carried fixes.** TSFIX (its receipt is the last successful print — the reload *completed*), the M3 ordering (zero dropped uploads this run), the registry raise (never exercised). The park is after all of them.

**The obvious splitting experiment for the next lane** (named, not performed here): B39's binary on hardware. B39 carries the registry fix and TSFIX but *not* the arbitration or the SHDCHK gating change; if B39 boots past init on the console, B40's delta is convicted as a set, and a one-change bisect inside B40 then names the line. If B39 parks identically, the seat is in carried code the Azahar gate also cannot see, and the hunt instruments the post-TSFIX span directly.

## 5. The hardware-vs-emulator divergence, named honestly

Azahar passed **this same binary** end-to-end at the B40 ship gate: selector → legible menu → load → game-on, with the HUD healed on frames. Hardware parked it **before the first frame**. Both results are real; they do not contradict each other, because they exercised different spans:

- The gate harness drives input synthetically and, per patch 47's own record, **only ever pressed A** — the SELECT/arbitration path had no coverage in either direction.
- The park class itself is a timing/input-span phenomenon on real HID and real thread scheduling — the same class as B35's menu park, which Azahar also never reproduced. Per `emulator-divergence.md`, GPU correctness, race-freedom, and real-input behaviour are spans a gate pass may never claim; this run is that doctrine's sharpest example yet: the gate's frames were genuine, and they still said nothing about the first seven minutes on the console.
- What the gate *did* prove stands: menu text, the load, the healed HUD, and the textured-court bisect are real properties of this code **in Azahar**. What it could not prove — that the frontend survives its first frames against real HID state — is exactly where the build died.

## 6. Scoreboard for the test card

| Card item | Result |
|---|---|
| Boot → selector → TFE | Stub selector recorded choice=tfe and launched the engine; the engine never presented a frame — **the run stalled at the select screen (Nate's verdict)** |
| Menu legible / SEL:KB pill | **Never reached** — no menu was ever drawn |
| NEW GAME → load → first person | **Never reached** |
| THE question — world textured or flat on the real GPU | **MOOT — UNANSWERED** (not failed; the run never reached the world) |
| HUD healed on hardware | **Unproven** — HUD never drawn; no receipt either way |
| Bottom screen crisp in-game | **Never reached** |
| Witness packet | Streamed the whole session, 186/0, zero loss — the park's timeline is its record. Discovery: did not fire (discrx=0 ×90) |

**Status: B40 FAILS on hardware at the select screen — a pre-first-frame park in the post-TSFIX span. Prime suspect: B40's own KEYS-pill arbitration, the one functional change the gate structurally never exercised. The diagnostic's world question remains open and returns to the queue behind the park's conviction.**
