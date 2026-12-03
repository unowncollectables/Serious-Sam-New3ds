# Task 5 — Serious Engine audio mixer: code-derived model + corrected 3DS design note

Round 2, hands-on. All engine claims below were read directly from the cloned
sources this round (paths given per claim), not carried over from Round 1.
Round 1's audio claims were re-verified against code; where Round 1 was
imprecise, the correction is flagged.

**Trees read**

- Official: `downloads/Croteam-official_Serious-Engine/Sources/Engine/Sound/`
  (`SoundMixer.cpp`, `SoundLibrary.cpp/.h`, `SoundObject.cpp/.h`,
  `SoundDecoder.cpp/.h`)
- tx00100xt portable tree: `downloads/tx00100xt_SeriousSamClassic/SamTFE/Sources/Engine/Sound/`
  (same files; this is the tree with the portable-C mixer path and the
  SDL output backend)
- 3DS side: `downloads/libctru/libctru/include/3ds/ndsp/ndsp.h` and
  `.../ndsp/channel.h`; Round 1 platform facts in `../stream4-3ds-ground-truth.md` §5.

---

## 1. Channel / voice model — Round 1 claim VERIFIED, with one sharpening

**Round 1 said:** voices are unbounded `CSoundObject`s culled by falloff/volume;
no hard-coded channel cap. **Verified from code:**

- `MixSounds()` (tx `SoundLibrary.cpp`, `CSoundLibrary::MixSounds`) iterates
  *every* `CSoundData` in `sl_ClhAwareList` and every `CSoundObject` linked
  under it, and calls `MixSound(&so)` for each one with
  `SOF_PLAY && SOF_PREPARE && !SOF_PAUSED`. There is no counter, no
  "first N voices" cut, no pool allocation anywhere in the loop.
- `SoundLibrary.h` / `SoundObject.h` contain no maximum-voice constant.
  The only "32" in the vicinity is `snd_iMaxExtraChannels = 32`
  (tx `SoundLibrary.cpp`) — that is a **Win32 waveOut device-open retry
  artifact** (extra `HWAVEOUT` handles grabbed preventively), not a mixer
  voice cap. Do not cite it as one.
- Culling is exactly as Round 1 described, and it happens in two places:
  1. **3D stage** — `CSoundObject::Update3DEffects()` (tx `SoundObject.cpp`):
     per-voice `CSoundParameters3D { sp3_fFalloff, sp3_fHotSpot,
     sp3_fMaxVolume, sp3_fPitch }` (`SoundObject.h`). Beyond `sp3_fFalloff`
     the distance factor is 0; inside `sp3_fHotSpot` it is full volume;
     between them it lerps linearly:
     `(falloff − dist) / (falloff − hotspot)`.
  2. **Mixer stage** — `MixSound()` (both trees' `SoundMixer.cpp`): if old
     *and* new L/R volumes are all `< 0.001f`, the voice is **skipped for
     this mix block** (profile counter `PCI_SOUNDSSKIPPED` incremented);
     its play offset is advanced arithmetically so it stays in sync, and a
     non-looping skipped voice that runs out is stopped. Encoded (streamed)
     voices are exempt from the skip — they must keep decoding.
- `UpdateSounds()` (tx `SoundLibrary.cpp`) runs `Update3DEffects()` for
  every active sound object each tick and copies `so_spNew → so_sp`; it
  also drops non-playing objects from the list. This per-tick 3D pass is
  O(active objects) with a handful of float ops + one sqrt-class distance
  computation per voice — cheap relative to mixing, but it is *not* free
  at horde counts (see §5).

**Consequence (unchanged from Round 1, now code-grounded):** the engine
inherits **no** voice budget. Any cap on the 3DS is a port decision, and
the natural place to enforce it is in `UpdateSounds()` (sort/cull by
computed volume before `MixSounds()`), because that is where the volume
that decides audibility is already computed.

## 2. The mixer, per-sample — what one output sample actually costs

Entry point: `MixSound(CSoundObject*)` → `MixMono()` / `MixStereo()`
in `SoundMixer.cpp`.

### 2.1 Variants — an important tree difference Round 1 glossed over

- **Official Croteam tree:** `SoundMixer.cpp` is x86-only in practice.
  `ResetMixer`/`CopyMixerBuffer_*`/`ConvertMixerBuffer` are MSVC inline
  `__asm` blocks with **no C fallback**, and `MixStereo()`'s body is
  entirely inside `#if ASMOPT == 1` — with asm off, `MixStereo` mixes
  *nothing*. `MixMono()` does have a plain-C `#else` branch.
- **tx00100xt tree:** the portable version. `MixMono`/`MixStereo` dispatch:
  MSVC inline asm → NASM external asm (`MixMono_asm`/`MixStereo_asm` in
  `SoundMixer386.asm`, only when `__GNU_INLINE_X86_32__ &&
  USE_I386_NASM_ASM`, CMake option default FALSE per Round 1) →
  **`#else` plain C implementation, which is complete for both mono and
  stereo**. This C path is the only one that can run on ARM11, and it is
  the reference for the cost model below. (Round 1 stream 1 §5 said the
  same; re-verified this round at tx `SoundMixer.cpp` lines ~437–515
  (MixMono C path) and ~665–749 (MixStereo C path).)

### 2.2 Resampling method

- Per-voice fixed-point resampling. Source position is a **32:16
  fixed-point** offset (`fixLeftOfs`/`fixRightOfs`, `__int64`); the step is
  `fStep = (srcRate × pitchShift) / mixerRate`, converted to 32:16 fixed
  point once per mix block per voice.
- **Mono sources get independent L and R source offsets/steps.** The two
  channels of a mono voice are deliberately de-synchronised by the
  per-voice **phase shift** (`sp_fPhaseShift`, interaural delay):
  `MixSound` computes `fStepDeltaL/R` from the phase delta and skews the
  two steps for this block. This is the engine's entire "3D" trick for
  mono SFX — same sample, two playback positions, different volumes,
  filters and a small time offset. A stereo source is mixed as true
  stereo (L sample stream → L out, R → R).
- Interpolation: **linear only**. Per output sample, per channel:
  `s = (s0 × (65535 − frac) + s1 × frac) >> 16` — 2 multiplies, 1 add,
  1 shift on 32-bit ints (C path).

### 2.3 Per-channel, per-sample operation list (C path, mono voice — the common SFX case)

For each output sample, each of L and R:

| # | Operation | Cost shape (ARM11, integer) |
|---|-----------|------------------------------|
| 1 | Fetch `s[i]`, `s[i+1]` (16-bit) | 2 loads (usually L1/L2-resident for short SFX) |
| 2 | Linear interpolation | 2 mul + 1 add + 1 shift |
| 3 | One-pole low-pass ("filter"): `last += ((s − last) × filter) >> 15` | 1 sub + 1 mul + 1 shift + 1 add |
| 4 | Volume multiply with **per-sample volume ramp**: `out = (last × vol) >> 15`, then `vol += gain` (gain precomputed per block so volume lerps from last block's value to this block's — click suppression) | 1 mul + 1 shift + 1 add |
| 5 | Surround trick (only if `SOF_SURROUND`): XOR sign-flip of R sample | 1 xor, usually 0 (flag off) |
| 6 | Accumulate into 32-bit stereo mixer buffer + clamp | load, add, 2 compares/clamps, store — **note: the C `MixMono` clamps to ±32767 per voice** (see §2.5) |

Plus per-sample loop overhead shared by L+R: two end-of-buffer/loop
checks, two fixed-point offset adds, counter decrement/branch.

**Estimate (labelled):** ≈ **25–40 simple integer ops per output sample
per mono voice** in the C path as written, i.e. roughly **12–20 cycles**
on an ARM11 if the compiler keeps the hot vars in registers and the
source sample is cache-resident. The stereo path is modestly cheaper per
channel (no dual-offset phase machinery) — call it ≈ 0.8× the mono cost
per voice. These are estimates from op counting, not measurements; the
Phase 0 spike should measure the real C-path cost on hardware (see §5.3).

**What is NOT in the per-sample path:** no reverb, no echo, no EQ beyond
the one-pole low-pass, no compression. EAX environment presets exist only
on the Win32/DirectSound path (`SetEnvironment` in `UpdateSounds`,
Win32-only) and are simply absent from the portable path. Effects budget
for the port = the per-voice low-pass, full stop.

### 2.4 Per-block (not per-sample) work in `MixSound`

- Delay gate: voices with `sp_fDelay` not yet elapsed are skipped.
- Master-volume select: `SOF_MUSIC` voices scale by `snd_fMusicVolume`,
  everything else by `snd_fSoundVolume`.
- Volume→fixed-point conversion (`× 65536 × 32767`), per-block gain
  increments for the ramp, phase-delta step skew (§2.2).
- Format gate: **only 1–2 channel, 16-bit sources are mixed; anything
  else is silently ignored** (`MixSound` early-return). The port's asset
  pipeline must honour this: PCM16 only into the mixer.

### 2.5 Final stage

After all voices: `NormalizeMixerBuffer(snd_fNormalizer, …)` —
finds the peak over the block, computes a gain `32767/peak`, lerps the
gain across the block from the previous block's value, multiplies and
clamps to 16-bit in place. If normalizer strength < 0.01 it degrades to
`ConvertMixerBuffer` (straight saturating 32→16 conversion). Cost: 2
passes over the output block (peak scan + scale) — at 32,728 Hz stereo
that's ~65k samples/s of trivial work; negligible next to voice mixing.

**Quirk worth knowing:** the C `MixMono` clamps each voice's contribution
to 16-bit range *before* accumulation (the asm path accumulates true
32-bit). With many loud voices the C path therefore saturates earlier /
sounds slightly different from the original asm build. Harmless for the
port (the C path *is* our reference), but don't A/B against a desktop
asm build and call the difference a bug.

## 3. Output format, rate, cadence, buffer sizing — from code

- Format enum (`SoundLibrary.h`, both trees): `SF_11025_16`,
  `SF_22050_16`, `SF_44100_16` — **16-bit only, no 24/32-bit output
  mode**. Default `snd_iFormat = 3` = **44,100 Hz 16-bit stereo**
  (tx `SoundLibrary.cpp`).
- Mix-ahead: `snd_tmMixAhead = 0.2f` s, clamped to **[0.1, 0.9] s**.
  Mixer buffer size = `ceil(mixAhead × rate) × bytesPerSampleFrame`,
  rounded up to the backend block size; the internal mixer buffer is
  allocated at **2× that size because it is 32-bit** while the nominal
  size is counted in 16-bit bytes (`sl_pslMixerBuffer =
  AllocMemory(sl_slMixerBufferSize * 2)`). At defaults: 0.2 s × 44,100 Hz
  × 4 B = 35,280 B output ring; 70,560 B of 32-bit mix buffer.
- Decode buffer: `sl_slDecodeBufferSize = mixerSize ×
  ceil(44100 / outputRate)` — sized so a 44.1 kHz encoded stream can fill
  one output block at any output rate (+4 B for the interpolation
  look-ahead sample, §4).
- Cadence: mixing is driven by `CSoundTimerHandler::HandleTimer()`
  ("called every TickQuantum") → `MixSounds()`, which asks the backend
  how much room it has (`PrepareSoundBuffer_SDLaudio` in the tx tree) and
  mixes only that much. **The mixer is pull-driven by output consumption,
  in variable-size chunks — it is not a fixed block-rate DSP.** On 3DS the
  NDSP wave-buffer callback/interrupt becomes that pull signal (§5).

## 4. Music: OGG via Tremor — how it actually feeds the mixer

- Music is **not a separate path**. An encoded sound is a `CSoundObject`
  with `SOF_MUSIC` whose `CSoundData` carries `SDF_ENCODED`; during
  `MixSound`, before the normal mix, the engine decodes **exactly one
  output block's worth** of PCM into the shared decode buffer:
  `slWantedBytes = mixerSamples × fStep × channels × 2`, then points the
  mixer's source pointer at the decode buffer with offsets zeroed and
  phase disabled. The decoded block is then mixed like any other voice
  (volume ramp, filter, music-bus volume). Looping encoded sounds
  re-`Reset()` the decoder and keep decoding until the block is full.
- Decoder: `CSoundDecoder::Decode()` (tx `SoundDecoder.cpp`) dispatches
  OGG → `pov_read(...)` (vorbisfile API, function-pointer table from
  `ov_functions.h`, dynamically loaded), MP3 → amp11lib `palRead(...)`,
  neither → silence.
- **Tremor:** under `USE_TREMOR`, the include switches to
  `<tremor/ivorbisfile.h>` and the `pov_read` call drops the
  float-format arguments — i.e. the integer-only Tremor decoder slots
  into the *same* call site. The library name loaded is `vorbisidec`
  under Tremor vs `vorbisfile` otherwise (tx `SoundDecoder.cpp`
  ~lines 99–102, 213–218, 582–590). TSE music is OGG, TFE music is MP3
  (Round 1, from the audit; the decoder supports both behind this one
  interface).
- **Cost implication:** Vorbis/Tremor decode happens **on the mixing
  thread, synchronously, inside the mix block**, one block at a time.
  There is no decode-ahead thread and no decoded-music ring buffer in the
  engine. Whatever core runs the mixer also pays Tremor. (Tremor is the
  right choice on ARM11 regardless: integer-only, no FPU dependency.)

## 5. Corrected 3DS audio design

### 5.1 NDSP is a sink for the software mix — do NOT re-voice the engine onto NDSP channels

Two architectures were on the table. The code settles it:

**Option A (adopted): keep the engine's software mixer; NDSP = one
stereo output channel.**
- Feed the mixer's 16-bit stereo output into **one NDSP channel** as a
  queued wave-buffer ring in linear memory (`ndspChnWaveBufAdd`), the
  standard libctru streaming pattern. NDSP does no per-voice work at all.
- Why: the engine's positional model (dual-offset phase shift, per-voice
  one-pole filter, per-block volume ramps, music/SFX bus split, the
  peak normalizer) has **no NDSP equivalent**. NDSP per-channel features
  (rate, mix matrix, interp mode, biquad) cannot express the phase-shift
  trick or the normalizer, so Option B would be a re-implementation of
  the sound engine, not a port of it — and would change how the game
  sounds.
- Bonus: voice count stops being a hardware question entirely. NDSP's
  24 channels (Round 1 stream 4, libctru NDSP) become irrelevant except
  as headroom for the optional offloads in §5.4.

**Option B (rejected): one NDSP channel per voice.** 24-channel hardware
cap vs an engine designed around a 100-simultaneous-enemy target (Round 1
stream 3: Croteam's own stated design target) — the cap would bite
exactly in the horde fights that define the game, and §5.1's model
mismatch applies. Rejected.

### 5.2 Output rate: adopt NDSP's native 32,728 Hz

- libctru: `NDSP_SAMPLE_RATE = SYSCLOCK_SOC / 512` with
  `SYSCLOCK_SOC = 16,756,991` (`ndsp.h`, `os.h`) → **32,728.1 Hz**. NDSP
  always outputs at this rate.
- The engine's enum has no 32,728 Hz entry — the port adds one
  (`SF_32728_16`) and sets the mixer rate to it, so the final mix needs
  **no resampling at all**: mixer output rate = NDSP output rate, 1:1
  queue. Per-voice resampling (any source rate → 32,728 Hz) still happens
  inside the mixer exactly as designed.
- Do **not** run the mixer at 44,100 Hz and let NDSP resample the stereo
  bus: that burns DSP polyphase cost on the whole mix for zero benefit
  and adds a conversion the engine never had.
- Mix-ahead on 3DS: the desktop default 0.2 s is latency the game doesn't
  need and buffer the design doesn't want. **[Estimate/recommendation]**
  Run `snd_tmMixAhead` at its floor region — 0.1 s clamp minimum, mixed
  in ~10–20 ms chunks per NDSP buffer completion — for ~30–50 ms total
  output latency. This is a tuning value, not a code constraint; the
  mixer's pull model (§3) supports any chunking.

### 5.3 Where the mixer runs: core 1's app slice is too small; use core 0 time-sliced OR core 2 shared — decision below

Available compute (Round 1 stream 4 §6.3, re-cited in task 6): core 0
(100%, app), core 2 (100%, app, if exheader `CanAccessCore2`), ~30% of
core 1 (syscore lend), core 3 never.

Candidates:

| Placement | Verdict |
|---|---|
| Core 1 (~30% lend) as dedicated mixer core | **Rejected.** The budget model in §5.5 shows horde mixing + Tremor can exceed a 30% slice; a lent syscore slice is also the least predictable scheduling environment. A mixer underrun is an audible glitch, the worst failure mode to hand to the least reliable core. |
| Core 2 dedicated to audio | **Rejected as the default.** Core 2 is the render-thread candidate (ioQuake3DS precedent: render thread on core 2, task 6 §3) and rendering is the port's scarcest resource. Spending the only full second core on a workload that models at ~10–25% of one core (§5.5) starves the GPU submission path. |
| **Core 0, as a high-priority thread time-sliced with the game** | **Adopted for Phase 0/1.** The mixer is pull-driven and bursty: it works for a few ms per output chunk, then sleeps until the next NDSP callback. On core 0 at a priority above the game thread, it pre-empts briefly and predictably; total load (§5.5) leaves the game its majority share. This also matches the engine's own model (timer-handler mixing on the main process, synchronised by `sl_csSound`). |
| Core 2, shared: render thread + mixer as separate threads | **Fallback if core-0 mixing measurably hurts frame time.** Both workloads are bursty and complementary (render submits, then waits; mixer wakes on audio callbacks). Keep the mixer's thread/core assignment a single `#define`-level decision so this move is cheap. |

Whichever core: `UpdateSounds()` (the 3D pass) stays on the game thread
with game state; only `MixSounds()` moves. The engine already separates
the two and already guards sound state with `sl_csSound` — the port
inherits that split for free.

### 5.4 DSP-ADPCM's role: asset-side only, and only if Option-B offloads are ever used

- libctru `channel.h`: NDSP's compressed encoding is
  `NDSP_ENCODING_ADPCM` = **DSP-ADPCM, GameCube format**, mono only,
  4 bits/sample, per-channel 16 coefficients via `ndspChnSetAdpcmCoefs`.
  It is **not** IMA-ADPCM (Round 1 correction stands).
- In the adopted architecture (Option A) the DSP never sees individual
  voices, so **DSP-ADPCM has no role in the main mix path**: the mixer
  consumes PCM16 (its only accepted input, §2.4) and NDSP consumes the
  PCM16 mix. Encoding SFX to DSP-ADPCM would force a decode step *before*
  the mixer — pure loss.
- Where it *could* earn its keep, later and optionally: **music bypass.**
  If Tremor-on-ARM ever becomes the bottleneck, a build-time transcode of
  music to DSP-ADPCM streamed on 1–2 dedicated NDSP channels (DSP decodes
  it for free) removes Tremor from the CPU budget at ~4× the SD data rate
  of the OGG but ~16 KB/s-class absolute numbers (32,728 Hz mono ADPCM ≈
  16 KB/s). Stereo music would need two mono ADPCM channels with paired
  coefficients. This is an optimisation with a sound-quality cost, not
  the baseline: **baseline = Tremor decode on the mixer core, music
  through the mixer as designed (§4).**
- SFX storage on SD stays as the original WAV/OGG data; SFX decode to
  PCM16 happens at load (WAV) — same as desktop.

### 5.5 Mixer CPU budget model at horde counts

**Stated assumptions (all labelled):**

- Output 32,728 Hz stereo (§5.2); mixer produces 32,728 output
  samples/s total, in ~15 ms chunks (~490 samples/chunk).
- Per-voice per-output-sample cost: **15 cycles** central estimate
  (range 10–25) for a mono voice from the op count in §2.3 at 804 MHz —
  **[ESTIMATE]**, to be replaced by a Phase 0 hardware measurement of the
  tx C path.
- Voice counts: typical combat 16–32 audible (post-cull) voices; horde
  peak **64**; stress ceiling **100** (Croteam's design target, Round 1
  stream 3). "Audible" = passed the §1 culls; spawned-but-culled voices
  cost ~0 in the mixer.
- Tremor decode of one stereo OGG stream: **[ESTIMATE]** 5–10% of one
  804 MHz core, continuous-equivalent (integer decoder, typical
  game-bitrate Vorbis). To be measured in Phase 0.
- `UpdateSounds` 3D pass: **[ESTIMATE]** ~0.5–1 µs per active object →
  ≤0.1 ms per tick at 100 objects; ignored below.

**Model:** mixer core fraction ≈ (voices × 32,728 × cycles/sample) / 804 MHz.

| Audible voices | Mixer only (15 cyc/sample) | + Tremor music (7.5%) | Per 15 ms chunk |
|---|---|---|---|
| 16 | 9.8% | ~17% | ~1.5 ms mixing |
| 32 | 19.5% | ~27% | ~2.9 ms |
| 64 (horde peak) | 39% | ~47% | ~5.9 ms |
| 100 (stress ceiling) | 61% | ~69% | ~9.2 ms |

Sensitivity: at the pessimistic 25 cycles/sample, multiply the mixer
column by 1.67 — 64 voices ≈ 65% + Tremor. At the optimistic 10,
64 voices ≈ 26% + Tremor.

**Reading of the model:**

1. At realistic horde peaks (≤64 audible) the software mixer + Tremor
   fits in **roughly half of one 804 MHz core** — comfortable on core 0
   alongside a game thread that is GPU-bound much of the time, and the
   reason core 2 does not need to be spent on audio (§5.3).
2. The model is linear in *audible* voices, and audibility is controlled
   by data (falloff/hotspot) plus any port-side cap. **Recommendation:**
   ship a port-side priority cap in `UpdateSounds()` at **64 mixed
   voices** (drop the quietest beyond it — they are by construction the
   least audible), which bounds worst-case mixer load at the horde-peak
   row forever, regardless of level data. This cap is the one audio
   behaviour change the port introduces, and it is inaudible by
   construction in all but pathological same-volume pile-ups.
3. The two numbers Phase 0 must replace with measurements: (a) C-path
   cycles/sample/voice on ARM11 @ 804 MHz, (b) Tremor % for the actual
   TSE music files. If (a) lands at the pessimistic end, the mitigations
   in order are: cap 64 → 48, then move the mixer thread to shared
   core 2 (§5.3 fallback), then the §5.4 music bypass.

### 5.6 Summary of the corrected design

| Question | Answer |
|---|---|
| NDSP role | Single stereo sink (1 channel, PCM16 wave-buffer ring in linear memory). No per-voice NDSP use in the baseline. |
| Mixer | Engine's own software mixer, tx-tree portable C path, unmodified per-sample math. |
| Output rate | New `SF_32728_16` = NDSP native rate; zero bus resampling. |
| Mixer placement | Core 0 high-priority thread (pull-driven by NDSP callbacks); core-2-shared is the documented fallback. Not core 1. |
| Voice cap | Engine has none (verified); port adds a 64-voice priority cull in `UpdateSounds()`. |
| Music | OGG via Tremor (integer), decoded per-block inside `MixSound` on the mixer core, `SOF_MUSIC` bus as designed. TFE MP3 via in-tree amp11lib remains available. |
| DSP-ADPCM | No role in the baseline. Optional later music-bypass transcode only. Never IMA-ADPCM — NDSP doesn't speak it. |
| Budget | ~47% of one core at 64-voice horde peak + music (central estimates); bounded by the cap. |

## Sources

- `downloads/Croteam-official_Serious-Engine/Sources/Engine/Sound/SoundMixer.cpp` — asm-only stereo path, C mono path, per-sample ops, skip logic, normalize/convert.
- `downloads/tx00100xt_SeriousSamClassic/SamTFE/Sources/Engine/Sound/SoundMixer.cpp` — portable C `MixMono`/`MixStereo`, NASM gating.
- `.../SamTFE/Sources/Engine/Sound/SoundLibrary.cpp` — `snd_iFormat=3`, `snd_tmMixAhead=0.2 [0.1,0.9]`, buffer sizing, `UpdateSounds()`, `MixSounds()`, `CSoundTimerHandler::HandleTimer()`.
- `.../SamTFE/Sources/Engine/Sound/SoundObject.{cpp,h}` — `CSoundParameters3D`, `Update3DEffects()` falloff/hotspot math.
- `.../SamTFE/Sources/Engine/Sound/SoundDecoder.cpp` — `USE_TREMOR` / `tremor/ivorbisfile.h`, `pov_read` dispatch, amp11lib MP3 dispatch.
- `downloads/Croteam-official_Serious-Engine/Sources/Engine/Sound/SoundLibrary.h` — `SF_*` format enum, 32-bit mixer buffer ownership.
- `downloads/libctru/libctru/include/3ds/ndsp/ndsp.h`, `.../ndsp/channel.h`, `.../os.h` — `NDSP_SAMPLE_RATE`, DSP-ADPCM (GameCube) encoding, interp modes.
- Round 1: `../stream1-source-deep-dive.md` §7, `../stream3-performance-evidence.md` §1 (100-enemy design target), `../stream4-3ds-ground-truth.md` §5–§6.
