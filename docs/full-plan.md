# Serious Sam Classic — Full Implementation Plan (Native New 3DS Port)

Written Dec 3, 2026, at Nate's request ("full full plans" for his top-ranked
candidates). This plan covers **Serious Sam: The First Encounter (TFE)** as the
port, with **The Second Encounter (TSE)** shipping later as a data pack on the
same build. It is a planning document — nothing here is started, queued, or
committed.

**Foundation:** `~/workspace/serious-sam-audit.md` (Dec 3, 2026). Every
load-bearing fact in this plan comes from that audit, which verified claims at
primary sources (repos, READMEs, licences, store pages). Where this plan adds
engineering judgement on top of the audit, it is marked **[judgement]**.
Where a number is a planning figure that a Phase 0 build exists to replace
with a measurement, it is marked **[planning figure]**.

**Phase 0 exists to answer three questions, cheaply, before any "port" is
attempted:**

1. **Toolchain:** does the engine + build pipeline (Ecc, 2001 C++, devkitARM)
   boot on Nate's hardware inside his GitHub Actions pattern at all?
2. **CPU:** can one ARM11 core, with no NEON, simulate Sam's horde fights
   inside a frame?
3. **Renderer:** can a hand-written citro3d backend behind the engine's own
   graphics seam hold the frame-rate gate (§0.3) in a real level — and what
   does stereo cost?

Any of the three can kill the project. That is their job.

---

## 0. Ground rules (inherited, not re-litigated)

### 0.1 The BYO model

- The port ships **code only**. The user supplies their own PC Serious Sam
  data — the `.gro` files from a Steam, GOG, or original CD copy of TFE
  (later TSE). This is the Serious Sam community ecosystem's documented norm:
  every existing port (tx00100xt, Android, Pandora, Vita, Switch, PortMaster)
  works exactly this way. **[audit §2]**
- **Xbox discs cannot be the data source.** The Xbox version's data is not
  part of the PC source release and PC-based ports cannot consume it. The
  port is therefore the **PC Classic games** — save-anywhere, unsplit levels,
  full arenas — not a recreation of the Xbox edit (merged campaign, split
  levels, lives system, phone-booth checkpoints). **[audit §1.5]** Nate's
  call on whether that trade is acceptable is Open Question Q1 (§7).
- Nothing copyrighted is committed to the repo or shipped in a release: no
  `.gro` content, no extracted textures/models/audio, no converted assets.
  The repo holds code, the converter, and config. Converted data is generated
  on the user's machine from their data (PC-side builder) or on their device
  at install/first-run — the decision between those is §6.1.
- Distribution is all-GitHub, identical for every user including Nate:
  GitHub Actions builds releases from tags; the patch-builder pattern is the
  model for the data-prep/install path; Nate's FBI fork updater is the
  update channel once the port ships.

### 0.2 Hardware and working style

- **New 3DS only.** RSF sets the New-3DS profile: 804 MHz + L2 cache,
  **176 MB application memory profile** from day one (the audit's RAM verdict
  is YES at 176 MB, marginal-feeling at 124 MB; unlike Jak there is no
  reason to start at 124 MB — Sam's recommended PC spec is 128 MB and the
  port should not voluntarily live under it). **[audit §3]**
- **Hardware is the verdict.** Numbered builds; Nate's tests are ~2 minutes
  on his real New 3DS; logs in house style (build number on line 1,
  distinct-frames FPS/AVG/MAX, frame-time breakdown, flush-per-segment so a
  crash is still a measurement); hardware confirmations batched into one
  packet, never scattered one-off asks.
- Emulator use is quick and targeted only (boot smoke tests, log-format
  checks) — never a gate in front of a hardware build.
- Attempt-the-fix over caution; everything is git-revertible; deliver to
  hardware first rather than gating delivery on long verification.
- Nate gets periodic real frames: every hardware build's packet includes a
  screenshot set (see §6.4).

### 0.3 The frame-rate gate (proposed here — Nate has set no Sam gate yet)

The audit's honest expectation: **stable 30 mono is the realistic target,
stereo is a measured stretch, 60 is an aspiration for low-count scenes.**
**[audit §5]** This plan turns that into a gate structure in the Jak style.
The reasoning, stated plainly:

- The PC original *targets* 60 on its recommended spec (Pentium III 650 MHz
  / 128 MB), but no console or handheld version Nate has ever played ran
  there: the Xbox version and the Pandora port both lived at lower, variable
  rates. **[audit §1.3, §5]** Nate's reference experience of this game is a
  ~30 fps console game.
- Sam's identity is not raw frame rate — it is **horde density at playable
  speed with even pacing**. A port that holds a locked 30 through the Great
  Pyramid finale is more faithful to the experience than one that runs 60 in
  corridors and collapses to 18 in the fights that define the game.
- Therefore the pass standard is a **locked** rate, not an average rate,
  measured at the game's worst moments, not its quietest.

**The gate:**

| Band | Definition (all conditions, measured per §2 protocols) |
|---|---|
| **PASS** | **Locked 30 fps mono** — ≥99% of presented frames ≤33.3 ms, route/encounter AVG frame time ≤25 ms (reserve per §6.3) — sustained through *both* Phase 0 stress scenes (Hatshepsut full route **and** Dunes at real peak entity count) at a fidelity configuration Nate accepts at the exit review (judged on the screenshot set, not adjectives). |
| **STRETCH (recorded, not required)** | 60 fps mono in low/medium-count scenes, and/or locked 30 **stereo**, if Phase 0/2 measurements show them reachable. If 60 mono holds *everywhere including Dunes peak* with headroom, the gate upgrades itself and the exit report says so. |
| **STOP-AND-DECIDE** | Locked 30 holds in ordinary play but Dunes-class peaks dip into the 20s at low settings, **or** 30 only holds at a fidelity Nate rejects on the screenshots. The port is viable as *a* game but not yet as *Sam*; Nate decides whether the Phase 1/2 optimisation programme is priced in, or the project parks with the wall documented. |
| **FAIL** | Cannot hold 30 mono at low settings in TFE level 1 (Hatshepsut), **or** simulation+animation alone exceeds ~20 ms/frame at real peak entity count (the audit's kill line), **or** Build 0's infrastructure kills (§2.1). Project stops; exit report preserves exactly where the wall is. |

Stereo is **not** in the Phase 0 pass gate. It is measured in Phase 0
(Build 2 carries a mono/stereo toggle), priced in Phase 2 (§4.3), and decided
on measurements. This matches the audit: stereo cost on a CPU-submitted
renderer is an unknown to be measured, not a promise to be made. **[audit §3]**

---

## 1. Source & baseline decisions

### 1.1 The codebase line to fork

**Fork `tx00100xt/SeriousSamClassic` (the OpenGL line), not the Croteam
drop, not the Vulkan line.** Per the audit **[§1.2]**:

- The Croteam-official repo is a one-shot 2016 source drop (99 commits, no
  releases, no maintenance). It is the *origin*, not a baseline.
- tx00100xt's pair of repos are canonical in practice: current releases,
  distro packaging, CI — including **armv7l and aarch64 CI targets** and
  Raspberry Pi support. The **OpenGL (non-VK) line** is the ancestor: Vulkan
  has no path to PICA200, and the OpenGL line's renderer sits behind the same
  engine graphics seam (see §1.3) that the citro3d backend will implement.
- One codebase builds both games (`-DTFE=TRUE` switch) **[audit §1.1]** —
  this is what makes TSE a data pack (§5) rather than a second port.
- The fork point is a **pinned release tag** of SeriousSamClassic, recorded
  in the repo, not a floating `master`. Upstream fixes after the fork are
  cherry-picked deliberately, never merged wholesale — the 3DS tree will
  diverge hard (renderer, platform layer) and a clean upstream relationship
  is worth less than a stable baseline. **[judgement]**
- The icculus fork (the original Linux port both community lines descend
  from) and fgsfdsfgs' devkitPro Switch/Vita line are **reference material**:
  fgsfdsfgs in particular proves the engine builds under devkitPro
  toolchains and its platform glue is worth reading before writing ours.
  It is not the baseline — it is based on the older icculus tree and is
  barebones by its own ecosystem's description. **[audit §1.2, §1.3]**

### 1.2 Licence obligations (GPL-2.0)

- Serious Engine 1.10 and all community lines are **GPL-2.0**. Carve-outs
  inside the tree: zlib (own licence), the LightWave SDK (NewTek), and
  libogg/libvorbis (Xiph) are not GPL. **[audit §1.1]**
- What GPL-2.0 means concretely for this project:
  - **The repo is public and the source ships with the binary.** Nate's
    all-GitHub pattern already does this; there is no process change, only
    the obligation to never distribute a build whose exact source isn't in
    the repo at the release tag.
  - **Derivative code stays GPL-2.0.** The citro3d backend, the NDSP audio
    backend, the platform layer — all GPL-2.0, all in the public repo.
    Third-party code pulled in must be GPL-2.0-compatible; anything that
    isn't (or whose licence is unclear) does not get merged. The bundled
    non-GPL components keep their own licences and attribution.
  - **No assets ship — and GPL doesn't change that either way.** The `.gro`
    data is Croteam's copyrighted game data, not GPL material; the BYO
    model (§0.1) is both the legal shape and the ecosystem norm.
  - **No trademark rights come with GPL-2.0.** The port is not an "official
    Serious Sam product" and must not present itself as one — naming and
    README language follow the community ports' pattern (a port *of* the
    engine, for use with your own copy of the game). **[audit §1.1]**
- Repo carries a `THIRD_PARTY.md` in Nate's house style listing every
  bundled component and licence (engine carve-outs, SDL if used, libogg/
  vorbis, the amp11lib reimplementation per §1.3).

### 1.3 What gets stripped, replaced, or forced off

At fork time, in one auditable "baseline" commit series (each removal its
own commit, all reversible):

| Item | Disposition | Why |
|---|---|---|
| Vulkan renderer paths (any VK-line code present in the tree) | **Strip** | No Vulkan on PICA200; dead code in every build. The VK line is a separate repo and is never forked. |
| Direct3D 8 backend (`SE1_D3D`) | **Strip** | Same reason. Its existence is kept as *documentation* of the graphics seam (§2.2), the code goes. |
| MP3 playback via `amp11lib.dll` | **Replace** | The DLL is a closed binary from retail TFE and cannot ship or run. The community lines already carry a GPL reimplementation **[audit §1.1]** — but the 3DS plan doesn't use it at runtime at all: music is transcoded at build/install time (§3.4, §6.1), so the runtime MP3 path is stripped and only the transcoder needs to *read* MP3 (PC-side, user's machine, user's data). |
| IFeel force feedback | **Strip** | Disabled in the official release itself ("copyright issues", needs retail DLLs) **[audit §1.1]**; no 3DS equivalent. |
| 3D Exploration support | **Strip** | Same — disabled upstream, retail-DLL-dependent, irrelevant. |
| x86 asm paths (`USE_ASM` and friends) | **Force OFF, permanently** | The portable C paths become the only paths. Any place where the C path is missing or wrong is a Phase 0 finding, not a place to re-enable asm. **[audit §4 #3]** |
| `WorldEditor`, `Modeler`, `SeriousSkaStudio` | **Out of the 3DS build; kept buildable on PC where free** | Tools, not runtime. The editor is not ported. (Model/SKA tooling may be useful PC-side for debugging converted models — kept in the tree, excluded from device builds.) |
| `DedicatedServer`, `GameAgent` master server | **Out of scope, compiled out** | Server/network play is parked (§4.4). The code stays in the tree (GPL completeness, future reference) but is not built for 3DS. |
| Split-screen | **Compiled out** | Present and working in the source; pointless on a single 3DS. **[audit §3]** Local co-op, if it ever happens, is the network question (§4.4), not split-screen. |
| SDL2 dependency | **Decision inside Phase 0 (Build 0)** | Community lines build on SDL2; SDL on 3DS exists but is thinner than on Switch/Vita. Build 0 (§2.1) determines whether the port keeps an SDL shim for input/timing/file glue or writes directly to libctru. Default assumption: **write the platform layer directly against libctru** and keep SDL only if Build 0 shows the engine's SDL assumptions are too deep to excise cheaply. **[judgement]** |

### 1.4 Toolchain strategy — Ecc and 2001 C++ under devkitARM

- **Compiler:** devkitARM's `arm-none-eabi-gcc` (the toolchain all of Nate's
  ports use), flags in the family of `-march=armv6k -mtune=mpcore
  -mfloat-abi=hard -mtp=soft` (VFP hard-float ABI). The engine is 2001-era
  C++ (pre-modern: no C++11 assumptions, its own string/container classes,
  heavy macro use). Strategy:
  - Pin the language standard explicitly (`-std=gnu++98`-family, relaxed
    only per-file where the community line already modernised) rather than
    letting a modern default dialect reinterpret old code.
  - Expect — and budget for — a long tail of small fixes: implicit
    conversions modern GCC rejects, `register`-era idioms, endianness and
    alignment assumptions (ARM11 is far less forgiving of unaligned access
    than x86 — misaligned loads that "worked" for 20 years on x86 are
    crashes here, and they will be found by hardware, one at a time).
  - No exceptions/RTTI assumptions beyond what the code already uses; the
    build measures code size early (Build 0 logs it) because executable
    size interacts with the 176 MB budget (§6.2).
- **Ecc (the entity-class compiler)** is a **host tool** and is treated like
  one: it compiles `.es` entity definitions into C++ at build time, so it
  must build and run on the *build machine* (PC / GitHub Actions runner),
  never on the 3DS. Every console port does exactly this — builds a host
  Ecc first. **[audit §4 #3]** In Nate's pipeline that means:
  - The Actions workflow has a host stage (build Ecc + the asset converter,
    §6.1) before the devkitARM target stage.
  - Ecc's output for the pinned baseline is **generated, never hand-edited**,
    and the generated files are build artefacts, not repo content.
  - A reproducibility check (Ecc output identical across two runs / across
    host platforms) is a Build 0 exit item — if the entity pipeline isn't
    deterministic inside Actions, every later build is suspect.
- **Build system:** CMake, following the community line's structure, with a
  `3DS` platform block rather than a forked build system. The Actions
  workflow mirrors Nate's other ports: tag → host tools → target build →
  CIA + release. Local builds use the same CMake presets the workflow uses
  (no "works on my machine" divergence).

### 1.5 Repo layout (Nate's house style)

```
serious-sam-3ds/            (name is Nate's call — Q2, §7)
  CMakeLists.txt            (upstream structure + 3DS platform block)
  Sources/
    Engine/                 (upstream, minimally patched — every patch a commit)
    EntitiesMP/  GameMP/    (upstream game logic)
    SeriousSam/             (main executable → the 3DS app)
    Platform3DS/            (NEW: libctru platform layer — file I/O, timing,
                             input, threading shims, memory)
    GfxCitro3D/             (NEW: the citro3d implementation of the GFX seam)
    SndNDSP/                (NEW: NDSP audio backend)
  Tools/
    Ecc/                    (upstream host tool)
    sam3ds-convert/         (NEW: PC-side data converter, §6.1)
  .github/workflows/        (tag → host tools → target → CIA release)
  THIRD_PARTY.md            (licences, §1.2)
  README.md                 (BYO instructions: which .gro files, from where)
  docs/
    phase0/                 (spike logs, fidelity ledger, exit report)
    budgets.md              (living memory/performance budget tables, §6)
```

Rules that apply everywhere in the tree: upstream code is patched by
small, individually-revertible commits (never a bulk rewrite); all new
platform code lives in the `*3DS`/backend directories so the upstream diff
stays reviewable; nothing extracted or converted from game data is ever
committed (`.gitignore` enforces the data extensions, not just convention).

---

## 2. Phase 0 — the three spikes, expanded

Phase 0 is three builds, in a fixed order (Build 0 unblocks everything;
Builds 1 and 2 can then proceed in either order or in parallel). Each build
is numbered in the shared project numbering, delivered to Nate's hardware
the way his other ports are, and each has a written exit condition. Phase 0
as a whole is **XL** (§6.6); the individual builds are sized per item below.

**Shared foundation (before Build 0):** the repo skeleton from §1.5, the
fork + strip series from §1.3, the house log infrastructure (build number
on line 1, SD logging with flush-per-segment, crash-marker file, bottom-
screen status readout), and the RSF with the 176 MB profile + 804 MHz + L2.
This is the same skeleton shape as the Jak plan's P0 item, adapted: there
is no EE-memory block here — Sam's engine manages its own memory, and the
skeleton's job is to *measure* what it uses (§6.2). Size: **M**.

### 2.1 Build 0 — toolchain & menu boot (the infrastructure gate)

**Question:** does the engine, built by the real pipeline, boot on real
hardware inside the memory profile — before any game data exists?

**Content:** the engine + platform layer + a null/stub GFX backend (enough
to reach and render the menu simply — flat shading or even untextured is
acceptable at this build; the renderer is Build 2's question), reading only
the repo's free **`SE1_10.gro`** resource pack — the pack Croteam ships
precisely so the engine runs standalone. **[audit §1.1, §4 #3]**

**Work items:**

| # | Work item | Size |
|---|---|---|
| 0.1 | Host stage in Actions: build Ecc (+ converter skeleton) on the runner; reproducibility check on Ecc output (two runs, byte-identical). | M |
| 0.2 | Target stage: engine + EntitiesMP + GameMP cross-compiled under devkitARM with `USE_ASM` off; the 2001-C++ fix tail, logged per-fix in commits (this item is where the tail's *length* is discovered — the count is a Phase 0 finding). | L |
| 0.3 | Platform layer v0: VFS over SD (mount `.gro` from the SD data folder), file I/O, timing/clock, memory reporting hooks, input stub (enough to navigate a menu), threading shims for the engine's assumptions. | M |
| 0.4 | Null GFX backend: implements the graphics seam (§2.2) with minimal rendering — clears, basic textured triangles, no shadows/portals/flares. Exists to be replaced by Build 2, and to remain afterwards as a diagnostic mode (`gfx_backend=null` renders the game logic-visible but graphically trivial — the Dunes spike in Build 1 uses this family of trick). | M |
| 0.5 | Boot-to-menu on hardware; log: build number, executable size, free memory after engine init under the 176 MB profile, `SE1_10.gro` mount result, menu reached (Y/N), and a screenshot of the menu. | S |

**Nate's test protocol (~2 minutes):** install the CIA (or run the 3dsx for
the first crashy iterations), launch, reach the menu, sit in it for 30
seconds, exit with HOME. Return the log file. That's the whole test.

**Bands:**
- **PASS:** menu reached on hardware, engine init complete, free memory
  after init ≥ 60 MB **[planning figure]** under the 176 MB profile (the
  headroom the levels will need — the exact number is set from the init
  measurement itself and recorded; the *method* is the criterion: init must
  leave the clear majority of the profile free), Ecc reproducible in
  Actions, Actions builds the whole thing from a tag.
- **STOP-AND-DECIDE:** menu reached but only after heroics that won't
  generalise (e.g. a hand-patched build that Actions can't reproduce, or
  init memory leaving <40 MB free). Infrastructure that is bespoke forever
  is a legitimate park reason — Nate decides with the numbers in hand.
- **FAIL / KILL:** engine + free resources cannot boot or fit in the 176 MB
  profile, or the Ecc/entity pipeline cannot be reproduced inside the
  Actions pattern. **[audit §4 #3 kill result, carried verbatim]**

### 2.2 The GFX seam, mapped (pre-work for Build 2)

Serious Engine 1 already abstracts its graphics driver — the official
README's `SE1_D3D` switch (a Direct3D 8 backend beside the OpenGL one) is
the visible seam, and every community port has implemented that layer
against something new (SDL/GL, Vulkan, Mesa/GLES, vitaGL-style stacks).
**A citro3d backend is one more implementation of a seam that has been
re-implemented at least four times.** **[audit §3]** Before Build 2 code,
one audit-style work item maps the seam precisely:

| # | Work item | Size |
|---|---|---|
| 2.0 | **Seam inventory.** Read the OpenGL backend end-to-end and list every engine→driver call the citro3d backend must implement, classified: *core* (needed for any frame), *feature* (shadows, portals, flares — see table below), *dead* (GL state the engine sets but PICA doesn't model — combiners replace it). Deliverable: the inventory in `docs/phase0/`, with each call's PICA mapping named (citro3d call, TEV configuration, or "no equivalent — downgrade path X"). This inventory is what turns Build 2 from "port a renderer" into a checklist. | M |

**Feature disposition (decided here, revisited only on measurements):**

| Renderer feature | Phase 0 disposition | Rationale |
|---|---|---|
| Multitexture (base + lightmap/detail), coloured lighting | **Implement (first)** | The engine's bread and butter; PICA texture combiners + native fog handle this class directly. **[audit §3]** |
| Fog & haze | **Implement (first)** | Native on PICA; also the draw-distance honesty tool (fog wall at the visibility limit, same pattern as the Jak plan). |
| Long view distances / open arenas | **Implement, measure** | Geometry-cheap, overdraw/bandwidth-hungry; 400×240 is ~⅓ the pixels of the 800×480 Pandora build that already runs; the 6.4 GB/s bus is the constraint and the frame-time breakdown (§2.3) attributes it. **[audit §3]** |
| Lens flares / sunglare | **Stub, then fake or drop** | The flare occlusion test reads the depth buffer; gl4es' own documentation names Serious Sam: it "uses it just for cosmetics" and "runs fine without." **[audit §3]** Phase 0: no occlusion test (flare always drawn when facing the sun) or flare off; final call is a fidelity-ledger item, not a blocker. |
| Real-time shadows | **Downgrade path, decided in Build 2** | SE1 does real-time shadow rendering for characters/objects; there is no clean PICA200 equivalent at this scale. **[audit §3]** Build 2 implements, in order: (a) shadows OFF (engine's own lowest setting — the baseline measurement), (b) cheap projected/blob shadows for actors, (c) only if (b) is nearly free, evaluate the engine's shadow path reduced. Full shadow parity is **out of scope for the whole port** unless a later phase's measurements argue otherwise. The engine's own quality settings scale shadows to off, so every step of this path is a setting the original game itself offers. |
| Portals / mirrors | **Degrade** | True portal/mirror surfaces exist in the engine; PICA render-to-texture exists but 6 MB VRAM makes live mirrors expensive; they are rare in TFE/TSE. **[audit §3]** Phase 0: render as opaque/texture-frozen surface or skip; count occurrences per level during conversion (§6.1) so the cost of the cheat is known per level, not discovered by eye. |
| Stereo 3D | **Measure only (Build 2 toggle)** | Doubles vertex submission + draw calls through a CPU-bound engine. **[audit §3]** Not implemented as a *feature* in Phase 0 — implemented as a *measurement*: same route, same build, toggle in config. The number it produces prices §4.3. |

### 2.3 Build 2 — the citro3d renderer spike (Temple of Hatshepsut)

**Question:** can the citro3d backend hold the §0.3 gate in a real level?

**Scene:** **Temple of Hatshepsut** — TFE level 1: small, indoor/outdoor
mix, early-game enemy counts. **[audit §4 #2]** If the renderer can't do
level 1, it can't do anything, and the project learns that at minimum cost.

**Work items:**

| # | Work item | Size |
|---|---|---|
| 2.1 | citro3d backend v1 implementing the seam inventory's *core* + multitexture + fog (§2.2), fed by textures converted at build time (§6.1 — `.tex` → ETC1/RGBA at the policy's default settings). | L |
| 2.2 | Scripted camera route through Hatshepsut (recorded position/orientation spline: spawn → courtyard → interior → the outdoor overlook → return), baked into the harness; identical every run, every config. Plus a free-play mode in the same build so Nate can poke at it after the timed run. | M |
| 2.3 | Measurement harness: per-segment and whole-route **distinct-frames FPS / AVG ms / MAX ms**, frame-time histogram buckets (≤16.7 / 16.7–25 / 25–33.3 / >33.3 ms), frame-time breakdown (CPU submit / GPU / vsync wait), and **bandwidth proxies** (triangles submitted, draw calls, vertex bytes, texture bytes resident, texture bytes uploaded per frame — steady-state uploads must be ~0; any per-frame upload is an automatic finding). Config (quality preset, shadows mode, mono/stereo) written into the log header; all quality knobs are config-file settings in **one build** — Nate never installs five builds to test five settings. | M |
| 2.4 | Shadow modes (a) off and (b) blob, per §2.2, as config knobs in the same build. | M |
| 2.5 | Stereo toggle: the route run in stereo with the same logging; stereo frame-time delta reported as its own line. | S |

**Nate's test protocol (~2 minutes):** install, launch, press A — the
scripted route runs (~60–75 s) — the build writes the log and shows DONE.
Optionally flip two config lines (shadows, stereo) on SD and re-run. Exit
with HOME; return the log(s). If it crashes mid-route, the per-segment
flush means the partial log is already on SD.

**Bands (applying §0.3):**
- **PASS:** mono, shadows-off or blob, route ≥99% frames ≤33.3 ms and AVG
  ≤25 ms at a fidelity Nate accepts on the screenshot set.
- **STOP-AND-DECIDE:** 30 holds only with fidelity Nate rejects, or holds
  in Hatshepsut but the breakdown attributes the cost to something that
  scales with level size (vertex bytes, draw calls) in a way that predicts
  failure in later, bigger levels.
- **FAIL / KILL:** mono at low settings can't hold 30 fps in the first
  level's courtyard, **or** stereo more than doubles frame time (making
  even a 30 fps stereo mode unreachable — the audit's kill result).
  **[audit §4 #2]**

### 2.4 Build 1 — the Dunes horde CPU stress spike

**Question:** can the simulation — entities, animation, collision,
projectiles — fit in a frame at Sam's real peak entity counts, on one
ARM11 core with no NEON, *without* the renderer in the way?

**Scene & method:** **Dunes** (TFE's big open bull-herd arena) **[audit
§4 #1]**, run with rendering set to wireframe/minimal via the null-backend
family from Build 0 (item 0.4), so the measurement is sim, not pixels.

**Entity-count methodology (the audit is explicit: the real peak number
must be measured from the data, not folklore — community consensus is
"dozens, peaking around a hundred," and that is [UNVERIFIED] until this
spike replaces it):**

| # | Work item | Size |
|---|---|---|
| 1.1 | **Count from data first (PC-side).** Parse the Dunes level/spawn data (and, for the full picture, the Great Pyramid finale and TSE's Grand Cathedral — the audit's other named stress encounters) and enumerate spawn triggers: total spawns, and the maximum *simultaneously active* count the level design can produce. Deliverable: the real peak number, per encounter, in `docs/phase0/`. If the data can't answer it directly, the fallback is a PC build with an entity counter overlay played through the encounters — still a measurement, not folklore. | M |
| 1.2 | **Deterministic stress harness.** A scripted demo/autoplay run (recorded inputs or a scripted camera + auto-fire playback, following the audit's spike design) that drives Dunes to its measured peak and holds it there ≥30 s, so the log captures sustained peak cost, not a transient. | M |
| 1.3 | **Per-second logging:** active entity count, sim ms, animation ms, collision/projectile ms (broken out where the engine's own profiling hooks allow), render ms (minimal backend — expected near-zero; if it isn't, that's a finding), and frame ms. Engine detail settings at LOW for the kill-line test, and at the §0.3 target preset for the pass test — both in the same build, config-switched. | M |
| 1.4 | **NEON-gap accounting.** The Pandora precedent used NEON optimisations the ARM11 lacks. **[audit §1.3]** Where the community line has NEON/ARM-optimised paths (from the Pandora work), the spike records which functions they cover and what the scalar VFP path costs in comparison — this produces the Phase 1 optimisation target list (§4.2) instead of a vague "CPU is slow." | S |

**Nate's test protocol (~2 minutes):** install, launch, select the Dunes
stress test from the menu, watch the herd for ~90 seconds (the harness
drives; Nate just confirms it looks like Dunes and doesn't crash), exit,
return the log.

**Bands:**
- **PASS:** at the measured real peak count, sim+anim+collision sustained
  ≤10 ms/frame at the target preset (the §6.3 sim allocation), leaving the
  renderer its budget inside a 33.3 ms frame.
- **STOP-AND-DECIDE:** peak cost 10–20 ms — the game fits only if the
  renderer is cheap or the optimisation programme (item 1.4's list) pays
  off; Nate decides whether Phase 1 carries that programme.
- **FAIL / KILL:** sim+animation alone **>~20 ms/frame sustained at real
  peak count with settings already at low** — the audit's kill line,
  carried verbatim. If the *game* can't fit in the frame without the
  renderer, no renderer work saves it. **[audit §4 #1]**

### 2.5 Phase 0 exit report

In Nate's house format, one document + the evidence:

1. **Page 1: verdicts** — Build 0 / 1 / 2 each PASS, STOP-AND-DECIDE, or
   FAIL against the bands above, and the overall **GO / REDEFINE / PARK**.
2. **The three hardware logs** + the screenshot sets (Hatshepsut at each
   shadow mode, mono vs stereo; Dunes at peak).
3. **The fidelity ledger** — every downgrade in force (shadows mode,
   flares, portals, texture policy): what it cost visually (screenshot),
   what it bought in ms (log), whether a later phase can reverse it.
4. **The measured budgets** — §6.2/§6.3 tables re-issued with measured
   numbers replacing planning figures; the NEON-gap target list (1.4);
   the real peak entity counts (1.1).
5. **Phase 1 re-priced** from the measurements, and open debts listed
   (audio is stubbed in Phase 0; saves, menus, and controls are Phase 1).

---

## 3. Phase 1 — vertical slice: TFE's first levels, fully playable

**Definition of done for Phase 1:** TFE's first levels (Hatshepsut through
the first full arena levels — the exact cut is set at Phase 1 kickoff from
Phase 0's per-level data, defaulting to the first three levels) are playable
**start-to-finish on hardware**: spawn, fight, pick up, progress, save,
load, die, respawn — with full-fidelity game logic, real controls, real
audio, and the shipping menu/config front-end. Not a demo route: Nate can
just *play it*.

Phase 1 is **XL** (§6.6). Workstreams:

### 3.1 Game loop & logic at full fidelity

- The engine's main loop runs unmodified in structure: fixed game tick,
  entity simulation, rendering decoupled the way the community line already
  does it. No logic is stubbed, slowed, or simplified to hit frame rate —
  performance work in Phase 1 is limited to the §4.2-style optimisations
  applied early where Phase 0's data already justifies them (item 1.4's
  NEON-gap list is the starting backlog).
- Entities/logic compile from the same Ecc pipeline as Build 0; any entity
  that fails to build or behave is a named defect in the build log, never a
  silent skip.
- Difficulty behaviour, enemy stats, spawn counts, weapon damage — **stock
  PC Classic values**. The port changes presentation and platform, never
  game balance. (This is the standing rule from Nate's other ports: the
  game's design stays; the hardware's limits go.)

### 3.2 Saving — the PC save-anywhere model

- TFE's PC model is **save anywhere**, and that is what ships (the Xbox
  phone-booth checkpoint system is Xbox-version content that is not in the
  source or the data — §0.1). Save = full world-state serialisation, the
  engine's own format, written to the SD data folder.
- Save slots: the engine's own slot/quick-save model, surfaced through the
  in-game menu (§3.5). Quick-save/quick-load bound to buttons (see §3.3).
- Save robustness in Nate's house style: write-to-temp-then-rename (a
  power loss mid-save never destroys the previous save), a rolling backup
  of the most recent save, and save-format versioning from the first
  Phase 1 build (later builds must load Phase 1 saves or say exactly why
  not, in the release notes).
- Autosave: **not** added. The PC game doesn't have it; adding it changes
  the game's texture. **[judgement]** — if Nate wants a level-start
  autosave as a comfort feature, it's a config toggle, default OFF, and
  it's his call (Q5, §7).

### 3.3 Controls — dual-stick + gyro

Target scheme (New 3DS, designed for an FPS whose original inputs are
mouse/keyboard and gamepad — both precedents exist: the Xbox pad scheme as
a design reference, Android touch+pad in the community lines **[audit §3]**):

| Input | Action |
|---|---|
| Circle Pad | Move / strafe |
| C-Stick | Aim / look (the primary look input) |
| Gyro | **Aim assist layer** — fine aim added on top of C-Stick while aiming (see below) |
| R | Fire |
| L | Jump (Sam jumps constantly; it belongs on a bumper, not a face button) |
| ZR | Alt-fire / sniper zoom (weapon-dependent, as PC) |
| ZL | Previous weapon (with ZR tap-vs-hold disambiguated in testing — fallback: weapon wheel, below) |
| A / B / X / Y | Interact/use, crouch, reload-equivalents and weapon shortcuts per the Xbox scheme's mapping, finalised in the first playable build and then frozen |
| Touch screen | Weapon wheel (radial, bottom screen, §3.5) + menu navigation |
| START | Pause / game menu (save/load/options) |
| SELECT | Quick-save (long-press: quick-load) — *or* the reverse; Nate's call at first playable (Q6) |

- **Gyro aim design:** gyro is an *additive fine-aim layer*, not a
  replacement stick: C-Stick does gross turning, gyro adds small-angle
  precision while the player is actively aiming, with a deadzone,
  sensitivity config, per-axis toggles, and a master ON/OFF (default ON at
  low sensitivity is proposed; Nate rules at first playable — Q6). The
  engine just consumes look input, so gyro costs the engine nothing.
  **[audit §3]**
- **Auto-aim:** the Xbox version added auto-aim for pad play (design
  reference only — its code is not in the PC release). **[audit §1.5]** If
  Phase 1 hardware play shows pad aiming needs help, a mild aim-assist is
  implemented as a *config option* (OFF / mild / Xbox-like), default mild
  **[judgement]** — never a silent always-on change to how the game aims.
- **Remapping:** all buttons remappable through the config system (§3.6),
  stored per-user on SD. The table above is the default preset, labelled
  as such.
- Feel checks are hardware checks: Nate plays a combat room, not a menu —
  the first playable build's packet asks specifically about look
  acceleration, deadzones, and gyro feel, in his words, and those answers
  tune the defaults.

### 3.4 Audio pipeline

- **Backend:** a native NDSP backend (`SndNDSP/`, §1.5) implementing the
  engine's sound interface — the engine's own mixing model (positional
  SFX, distance culling — distant horde sounds are already culled by the
  engine's own sound logic **[audit §3]**) mapped onto NDSP channels.
- **Voice budget:** NDSP gives 24 voices. Allocation **[planning figure]**:
  1 stereo pair for music, up to 18 positional SFX voices (engine-culled),
  2 reserved (player weapon + critical feedback), rest spare. Sam's mix
  (music + capped positional SFX pool) fits this comfortably per the audit;
  the exact engine channel defaults were [UNVERIFIED] in the audit and are
  measured in Phase 1 by logging peak simultaneous voices in the Dunes
  harness — if the peak wants more than the budget, the engine's own
  distance/priority culling is tuned, never the game's sound design.
- **Music:** **transcoded at build/install time** (§6.1), never decoded
  from MP3 at runtime. TFE's music is MP3-via-amp11lib originally; TSE's
  is OGG. **[audit §3]** The converter transcodes both to the port's
  runtime format (a low-cost decode target for ARM11 — the converter's
  output format is chosen in Phase 1 from decode-cost measurements;
  candidates: IMA-ADPCM WAV or low-bitrate Vorbis decoded on the DSP-side
  path — the measurement decides, the plan doesn't guess). Runtime MP3
  decode on ARM11 is a real but avoidable CPU tax and is designed out.
  **[audit §3]**
- **SFX:** era WAVs, converted (sample-rate/format normalised) by the same
  converter pass; no runtime resampling surprises.
- Audio advances on its own clock, never tied to frame rate (Nate's
  standing audio rule from the Pokémon ports): a frame-rate dip must never
  pitch, gate, or drop the music.

### 3.5 Menus & front-end — the bottom screen's role

- The engine's own menu system is the front-end (main menu, load/save,
  options) — rendered by the citro3d backend like everything else, not
  replaced with a 3DS-native UI. It is the PC game's menu, navigable by
  pad and touch.
- **Bottom screen (touch screen) role — informational and input, never
  gameplay-critical** (Nate's standing rule):
  - In menus: touch navigation + the on-screen keyboard for save names
    (the one place a keyboard is genuinely needed).
  - In game: the **weapon wheel** (touch radial — the one in-game touch
    feature, because weapon switching on a pad is Sam's weakest console
    moment), plus a live status strip: health/armour/ammo in large type,
    current level name, and — in test builds — the frame-time readout.
  - What the bottom screen never does: no second rendered viewpoint, no
    gameplay information that exists *only* there, nothing that punishes
    playing with touch ignored.
- The 3DS HOME menu, suspend, and low-battery behaviour follow libctru
  norms; the port handles HOME-exit cleanly mid-level (state saved to the
  crash/session log, not the game save).

### 3.6 Config & settings (house style)

- Settings live in a config file in the SD data folder, editable in-game
  through the options menu and by hand on PC — same dual access as Nate's
  other ports. New features ship with a stated default; nothing silently
  changes behaviour between builds (changes are release-noted).
- Settings surface: quality preset (which drives the §2.2/§2.4 knob family —
  shadows mode, texture scale, flare mode, draw/fog distance), stereo
  (OFF/ON where enabled, §4.3), gyro (sensitivity, axes, master toggle),
  aim assist level, control remapping, music/SFX volumes, FPS counter
  display (OFF / FPS / full frame-time breakdown — house style), and the
  FPS counter's distinct-frames accounting is always on regardless of
  display setting.

### 3.7 Phase 1 exit

Nate can play the first levels end-to-end on hardware and the build packet
says so in those words, with: a full-playthrough log (frame-time stats per
level, peak voice count, save/load exercised), the screenshot set, and the
feel-check answers (§3.3) folded back into the control defaults. Phase 1
does **not** exit on "it boots and the route runs" — it exits on "it
plays."

---

## 4. Phase 2 — full TFE

Phase 2 is **XL** (§6.6). It is mostly breadth (every level) plus the
performance and stereo decisions that Phase 0/1 measurements have priced.

### 4.1 All levels, validated the same way

- Every TFE level gets the Hatshepsut treatment as a *validation* (not a
  spike): conversion (§6.1), a scripted-route or full-play log on
  hardware, per-level frame-time stats filed in `docs/`. Levels are
  validated in game order; a level that fails its frame budget is a named
  defect with its breakdown attached, not a surprise at the end.
- The setpiece levels get the Dunes treatment: **The Great Pyramid finale**
  (Ugh-Zan III with continuous reinforcement waves — the audit's named
  worst case alongside Dunes) is validated at real peak counts with the
  Build 1 harness before it is validated by play. **[audit §3]**

### 4.2 The performance pass (measurement-driven)

The optimisation programme spends effort only where Phase 0/1 logs point:

- **Entity/anim hot spots** — item 1.4's NEON-gap list is the backlog:
  scalar-VFP rewrites of the few hottest math/animation paths, structure
  layout fixes, and — only where a log proves it — moving a bounded,
  well-separated workload to a second core (the engine is essentially
  single-threaded **[audit §3]**; threading is a scalpel for a named cost,
  e.g. audio mixing or texture upload, never a rewrite of the sim).
- **LOD & entity culling** — the engine's own model LOD and detail
  settings are the first levers (they are the game's own scalability,
  authored by Croteam); distance-based entity *activation* culling is
  allowed only where it cannot change gameplay outcomes (visual-only
  entities first); anything that would thin a horde is a game-balance
  change and is **not** done silently — if a setpiece cannot hold the gate
  at stock counts, that is a STOP-AND-DECIDE for Nate with the numbers,
  in the open, not a quiet nerf.
- **Model/texture budgets** — per-level budgets enforced by the converter
  (§6.1): texture memory per level against the 6 MB VRAM reality (with
  FCRAM streaming as the engine's design allows), model LOD distances per
  level class (arena vs corridor). Budget violations fail the conversion
  loudly, with the offending assets named.
- **Frame pacing** — the gate is *locked* 30 (§0.3): pacing work (present
  scheduling, avoiding periodic hitches from SD I/O, save/serialisation
  kept off the frame path) is first-class Phase 2 work, because even
  pacing is the difference between the PASS band and a port that merely
  averages 30.

### 4.3 Stereo 3D — the measured decision point

- Phase 0 Build 2 produces the stereo cost number for a level-1-class
  scene; Phase 1 produces it for real gameplay; **Phase 2 is where stereo
  is decided**, per level class:
  - If stereo holds locked 30 in arena-class scenes at accepted fidelity:
    stereo ships ON by default (slider-controlled as usual), and it is
    the port's headline "extra good" feature — an FPS in true stereo with
    gyro fine-aim.
  - If stereo holds only in corridor/low-count scenes: stereo ships as a
    per-user config (ON/OFF, default from Nate's call on the evidence),
    with dynamic resolution/quality scaling in stereo as the priced
    middle option if the logs support it.
  - If stereo costs more than the frame everywhere: mono ships, stereo is
    documented as measured-and-rejected in the exit report — the wall is
    preserved, not re-litigated.
- Stereo implementation notes (for whichever branch): the PICA renders
  stereo natively; the cost driver is doubled vertex submission + draw
  calls through a CPU-bound engine **[audit §3]**, so stereo work is
  mostly *submission* work (batched/merged draws in open arenas, shared
  culling — the visibility set is nearly identical for both eyes at 3DS
  interaxial distances, and computing it once is the single biggest saving
  available **[judgement]**).

### 4.4 Co-op — the honest assessment

- **Split-screen:** in the source, working even on Pandora — and pointless
  on a single 3DS. **Out.** **[audit §3]**
- **Network co-op (local wireless):** the netcode is fully in the source
  (client-server, up to 16 players on PC), but it is BSD-sockets/UDP code
  and 3DS local wireless (UDS) is not a socket; bridging it is a project
  of its own, in the same swamp as every 3DS wireless effort. **[audit §3]**
  **Plan position: OUT of Phases 0–3.** It is listed as a named *stretch*
  for a hypothetical Phase 4, gated on (a) the single-player port being
  finished and shipped, and (b) a dedicated spike proving a UDS transport
  can carry the engine's client-server traffic at Sam's entity counts.
  It costs nothing to leave the code unported; it is not allowed to tax
  any earlier phase's design. Nate's call if he wants the stretch spike
  priced (Q7, §7).
- Deathmatch/versus: out, same reasoning, lower value than co-op.

### 4.5 Difficulty & feel parity checks

- A parity checklist, run on hardware per release candidate: stock
  difficulty curves (enemy counts/health/damage per difficulty level,
  from the data, not memory), weapon feel (fire rates, projectile speeds
  — engine values, verified unchanged), movement constants (run speed,
  jump, strafe — Sam's movement *is* the game), and the save-anywhere
  model (§3.2).
- The parity standard is the PC Classic game (the actual source/data),
  measured against a PC build of the same community line — not against
  Nate's memory of the Xbox edit, whose differences (lives, checkpoints,
  split levels, auto-aim) are documented in the audit and are *expected*
  divergences, listed in the README so no user is surprised by them.

---

## 5. Phase 3 — TSE data pack + polish + release

Phase 3 is **L** (§6.6). Its premise is the audit's scope verdict: **TSE is
a second data pack on the same build, not a second port** — every community
line builds both games from one codebase with a flag. **[audit §5]**

### 5.1 How TSE ships

- The shipped application is built with both games' support compiled in
  from the start (the `-DTFE=TRUE` switch is a *build* variant upstream;
  the 3DS build instead compiles the shared engine once and selects the
  game by **which data is present** **[judgement]** — one binary, one CIA,
  no forked builds to keep in sync).
- A user who owns only TFE installs TFE data and plays TFE. A user who
  also owns TSE adds the TSE `.gro` set (per the audit's file list:
  `SE1_00.gro`, `SE1_00_Levels.gro`, `SE1_00_Music.gro`, `SE1_00_Extra.gro`,
  `SE1_00_ExtraTools.gro`, `SE1_00_Logo.gro`, `1_04_patch.gro`,
  `1_07_tools.gro`, plus `Help/`) **[audit §2]** and the game's front-end
  offers both campaigns. Data detection is by file presence + converter
  manifest (§6.1), never by asking the user which game they "have."
- TSE validation reuses Phase 2's machinery: every TSE level converted
  and hardware-validated in order; TSE's named stress case — the **Grand
  Cathedral finale** — gets the Build 1 harness treatment at real peak
  counts before sign-off. **[audit §3]**
- TSE-specific content risks are the known ones from the data: TSE is the
  more demanding game on the same hardware class (the Pandora package
  says so explicitly: "more demanding… FrameRate are globally a bit
  lower, but still playable" **[audit §1.3]**) — Phase 3's budget assumes
  TSE needs the full Phase 2 performance pass already done, and its exit
  gate is the same §0.3 gate, applied to TSE's worst scenes, not TFE's.

### 5.2 The "extra good" pass

Only after both games pass the gate — polish is spent on a port that
already works:

- **Stereo tuning** (if §4.3 landed stereo): depth/convergence defaults
  tuned per scene class, slider response verified, the stereo/mono
  quality-scaling behaviour (if any) made invisible in ordinary play.
- **Gyro refinement:** sensitivity curves and smoothing tuned from Nate's
  accumulated hardware feel-checks; per-weapon gyro behaviour (e.g.
  scoped weapons) if play shows it matters.
- **Bottom-screen options:** the status strip (§3.5) gains user-selectable
  layouts (minimal / full / off), and a **static level map** option is
  evaluated — Sam's levels are brush-based worlds, so a useful map means
  a converter-generated top-down render per level **[judgement]**; it
  ships only if it is genuinely readable at 320×240, else it is cut and
  the ledger says why.
- **Load-time wins:** whole-level loads from SD already beat the 2001
  CD-ROM baseline the levels were designed around **[audit §3]**; Phase 3
  measures the real load times and spends remaining effort on the worst
  (pre-converted data layout, archive mount order, texture residency) —
  target: no level load that makes Nate reach for his phone, quantified
  in the exit log as seconds per level.
- **The fidelity ledger, revisited:** every Phase 0 downgrade (shadows
  mode, flares, portals) is re-examined against Phase 3's measured
  headroom; anything that can be bought back at no gate risk is bought
  back, and the ledger records the final state as the shipped truth.

### 5.3 Release packaging (identical for everyone)

- **Patch-builder integration:** the converter (§6.1) ships inside Nate's
  patch-builder pattern — the user points it at their own TFE/TSE install
  (Steam/GOG/CD files), it verifies the required `.gro` set, converts, and
  produces the SD data folder + the CIA (or the folder alone if they
  already have the current CIA). The builder is the only supported data
  path; the README documents the manual equivalent for users who prefer
  it.
- **FBI fork updater registration:** the port registers with Nate's FBI
  fork updater the way his other ports do, so updates arrive through the
  channel his users already use.
- **GitHub Actions release:** tag → host tools (Ecc + converter) → target
  build → CIA + builder + checksums as release artefacts. What ships is
  what's on GitHub, built by Actions from the tag, identical for every
  user including Nate. No local-only builds, no hand-built artefacts.
- **Release notes** in house style: build number first, what changed,
  fidelity-ledger changes, save-compatibility statement (§3.2), and the
  known-divergences-from-Xbox list (§4.5) linked, not buried.

---

## 6. Cross-cutting

### 6.1 Asset conversion pipeline

**What the data is:** the user's `.gro` files are the engine's own
archives, mounted by its virtual filesystem (the engine source includes
the zlib that reads them). Every ARM port reads them as-is from local
storage. **[audit §2]** So conversion is an *optimisation and fitting*
pass, not a format rescue — which is why the plan can choose where it runs
on evidence rather than necessity.

**Decision: conversion runs PC-side, in the builder (patch-builder
pattern), not on-device.** **[judgement, with the reasoning stated]**

- The heavy work — texture decode/re-encode, archive repacking, music
  transcode — is minutes-scale on a PC and would be a long, hot,
  battery-eating first-run on the 3DS, repeated per user per data update.
- PC-side conversion produces a *manifest* (below) that the device build
  verifies at boot — the device never guesses what it's loading.
- On-device conversion remains the documented fallback path only if a
  Phase 0/1 measurement shows the converted layout is unnecessary (i.e.
  if raw `.gro` + runtime texture scaling already fits VRAM and load
  budgets, the converter shrinks to a verifier/transcoder for music only).
  The decision is revisited on that evidence, in the open — it is not
  silently flipped.

**What the converter (`sam3ds-convert`) does, per game data set:**

1. **Verify:** the required `.gro` list for TFE (and TSE when present)
   per the audit's file lists; checksums against known-good values where
   the ecosystem publishes them; a clear error naming the missing file —
   never a partial conversion.
2. **Textures:** `.tex` → PICA-native. Policy: ETC1 for opaque, ETC1A4
   where alpha gradation is real, RGBA5551/RGB565 escape hatch for
   textures ETC1 measurably destroys (converter flags by error metric;
   the count is reported — the Jak plan's R3 lesson applies verbatim).
   Base-scale per quality class (default 1.0 for level textures at 240p —
   Sam's textures are era-sized already; downscale is a knob the Phase 0
   logs can turn, not a default assumption), mip chains always, Morton
   tiling done PC-side. A community `.tex` converter exists (SS1Tex
   Converter), evidence the format is understood; its completeness against
   the full retail set was [UNVERIFIED] in the audit, so the converter is
   written against the engine's own texture code, using the community tool
   as a cross-check. **[audit §2]**
3. **Models/worlds:** the engine's model/world formats load as-is (they
   are the engine's own); the converter's job here is *accounting*, not
   transformation — per level: triangle counts, texture bytes by format,
   portal/mirror surface count (feeds §2.2's degrade list), spawn-table
   extraction (feeds Build 1's entity methodology, §2.4 item 1.1).
4. **Audio:** music transcoded (MP3 for TFE, OGG for TSE → the §3.4
   runtime format); SFX WAVs normalised. No runtime MP3 decode (§3.4).
5. **Manifest:** a signed-off inventory — files, sizes, per-level budgets,
   converter version — written into the SD data folder. Every hardware
   build logs the manifest version it booted against, so a log can always
   be tied to the exact data conversion that produced it.

**Where the unconverted data lives:** the user's original `.gro` files
are copied (not moved) into the SD data folder alongside the converted
cache, unless the manifest proves the runtime never reads a given archive
raw — the engine's VFS mounts the `.gro`s, and the converted cache
*overrides* specific resources. **[judgement — the override seam is a
Phase 0 Build 0 finding: if the VFS can't layer converted-over-raw, the
converter repacks replacement `.gro`s instead, and the plan's shape is
unchanged.]** Total SD footprint: ~1.0–1.1 GB original data for both
games **[audit §2]** plus the converted cache (textures at equal-or-smaller
size, music transcoded down) — comfortably SD-sized either way.

### 6.2 Memory budget (176 MB profile)

Planning figures, to be replaced by Build 0/1/2 measurements at Phase 0
exit (§2.5). The audit's anchor: PC minimum 64 MB, recommended 128 MB;
Xbox ran a cut version in 64 MB total; the 176 MB profile clears the
recommended line. **[audit §3]**

| Allocation | Budget | Notes |
|---|---|---|
| Engine code + static data (executable image) | 12 MB | Measured at Build 0 (item 0.5 logs it); grows with the citro3d/NDSP backends, shrinks with stripped tools code (§1.3). |
| Engine core (heaps, VFS, archive mount, string/entity registries) | 24 MB | The engine's standing footprint before a level loads. |
| Level residency (world + models + entities, largest TFE level) | 56 MB | Whole-level loads, no streaming **[audit §3]** — the largest level must fit entire; per-level actuals come from the converter's accounting (§6.1). Great Pyramid and Dunes are the expected maxima. |
| Texture residency (FCRAM side) | 24 MB | Textures live in FCRAM and upload to the 6 MB VRAM as the working set; per-level texture bytes are a converter-enforced budget (§4.2). |
| Audio (music stream buffers + resident SFX) | 8 MB | Music streams from SD; SFX resident per level. |
| Save/serialisation workspace | 4 MB | Save-anywhere serialises the world; sized to the largest level's state. |
| Platform/OS reserve within the profile + fragmentation slack | 16 MB | Never budgeted away; ARM-era allocators fragment, and the port does not get to be surprised by it. |
| **Unallocated headroom** | **32 MB** | The deliberate remainder — this is what TSE's larger levels (§5.1) and Phase 2 surprises spend. If a phase ends needing this, the exit report says what spent it. |
| **Total** | **176 MB** | |

VRAM (separate, 6 MB): framebuffers (stereo pair at 400×240) + the
resident texture working set + render targets for portal/mirror cheats
(§2.2). The converter's per-level texture budget is set so the working set
fits with the framebuffers resident; the exact split is a Build 2
measurement.

### 6.3 Performance budget (frame-time allocations)

At the §0.3 gate (locked 30 fps → 33.3 ms frame), with the stretch column
showing what 60 fps (16.7 ms) would demand of the same code:

| Consumer | 30 fps budget | 60 fps (stretch) | Measured by |
|---|---|---|---|
| Simulation (entities, AI, projectiles, collision) | ≤10 ms | ≤5 ms | Build 1 log (§2.4) |
| Animation (SKA skinning, model updates) | ≤3 ms | ≤1.5 ms | Build 1 log (anim ms line) |
| Render — CPU submission (culling, draw calls, state) | ≤4 ms | ≤2 ms | Build 2 breakdown (§2.3) |
| Render — GPU (parallel with CPU; must fit the frame) | ≤12 ms | ≤6 ms | Build 2 breakdown |
| Audio (mixing feed, streaming) | ≤1 ms | ≤1 ms | Phase 1 voice/stream log (§3.4) |
| Platform (input, SD I/O amortised, OS) | ≤1 ms | ≤0.5 ms | Phase 1 profiling |
| **Reserve (unallocated, pacing slack)** | **≥2.3 ms** | **≥0.7 ms** | — |
| **Frame total** | **33.3 ms** | **16.7 ms** | |

The kill lines sit outside this table on purpose: sim+anim >20 ms at peak
is FAIL regardless of how the rest sums (§2.4), because at that point the
*game* doesn't fit and no presentation budget can rescue it. The 60 fps
column exists so that if Phase 0 numbers come in hot, the stretch is
already priced — and so that nobody mistakes "60 in a corridor" for "60":
the column must hold at Dunes peak, same as the 30 column.

### 6.4 Testing & logging infrastructure

- **One log format for the whole project** (house style): line 1 = build
  number; then data-manifest version (§6.1), config hash, and the run's
  measurements. Distinct-frames FPS/AVG/MAX everywhere FPS appears (a
  re-shown frame is not a frame). Frame-time breakdown (CPU submit / GPU /
  vsync wait) in every graphics log; sim/anim breakdown in every logic
  log. Flush per segment; a crash writes its marker and the partial log
  survives — a crashed run is still a measurement.
- **Scripted harnesses are project infrastructure, not throwaways:** the
  Hatshepsut route (Build 2), the Dunes stress run (Build 1), and their
  Phase 2/3 descendants (Great Pyramid, Grand Cathedral) are kept in the
  tree and re-run per release candidate. A regression is a diff between
  two logs, not a vibe.
- **Hardware packets:** builds go to Nate in batched packets (build +
  what to do in ~2 minutes + what log comes back + screenshot set), per
  his standing rule — never scattered one-off asks, never a build dropped
  without saying plainly that it's his turn to test.
- **Screenshot log:** every hardware packet includes real frames (the
  route's key viewpoints + any fidelity-ledger item in force). Nate
  reviews the port's look from these; several gates in this plan (§0.3,
  §2.3) are explicitly "judged on the screenshot set."
- **Emulator:** Azahar for boot smoke tests and log-format checks only;
  no verdict ever rests on it (Nate's standing rule: his logs beat
  emulator testing).

### 6.5 Risk register

| # | Risk | Early-warning signal | Mitigation (in-plan) |
|---|---|---|---|
| R1 | **Horde CPU exceeds the frame** — single-threaded sim, weakest per-clock CPU this code has run on, no NEON (Pandora used NEON optimisations that don't transfer). **[audit §4 #1]** | Build 1 per-second log: sim ms climbing with entity count toward the 20 ms kill line before peak count is even reached. | Build 1 exists to measure this *first*, at real counts from data (§2.4 item 1.1); the NEON-gap target list (item 1.4) pre-builds the optimisation backlog; entity work is scalable via the engine's own detail settings — and the FAIL band is honest if none of it suffices. |
| R2 | **Renderer downgrade eats the game's look** — shadows/portals/flares have no clean PICA equivalent; the cumulative cut could cross from "port" to "wrong." | Build 2 screenshot set: Nate's reaction at the exit review; converter reports showing portal/mirror counts higher than "rare" in key levels. | Fidelity ledger discipline (§2.5): every cut is itemised with its ms bought, and §5.2 revisits every cut against shipped headroom. Shadows degrade along the engine's *own* quality ladder, so every step is a setting the original offers. |
| R3 | **Toolchain grind exceeds Phase 0** — 2001 C++ fix tail, unaligned-access crashes, Ecc reproducibility. **[audit §4 #3]** | Build 0 item 0.2's fix count growing without converging; Ecc output differing between runs/hosts. | Build 0 is deliberately first and cheap; the fix count is a logged finding with a STOP-AND-DECIDE band, so the grind is priced before the fun work starts, not discovered during it. |
| R4 | **Stereo doubles submission and kills the gate** — CPU-bound engine, doubled draw calls. **[audit §3]** | Build 2 stereo delta line: stereo frame time >1.6× mono in level 1 predicts arena failure. | Stereo is measured in Phase 0, decided in Phase 2 (§4.3), and never in the pass gate; shared-culling and batching are the priced mitigations; mono-at-locked-30 remains a shippable, gate-passing outcome. |
| R5 | **The two spikes pass separately but not together** — renderer measured without hordes, sim measured without renderer; the summed frame is the real product. | Phase 1's first full-play log: frame time ≈ sum of the two spikes' worst cases with no slack. | Both Phase 0 budgets carry explicit reserves (§6.3: sim ≤10 of 33.3; renderer AVG ≤25 in its own gate), and Phase 1's exit is a *play* test, not a route test (§3.7) — the sum is measured at the first moment it can be. |
| R6 | **TSE is heavier than TFE in a way that breaks the shared build** — TSE was "more demanding" even on Pandora. **[audit §1.3]** | Converter accounting (§6.1) for TSE levels exceeding the §6.2 level/texture budgets before any TSE build exists. | TSE accounting runs during Phase 2 (data is available; conversion is cheap), so a TSE problem surfaces a full phase before TSE is the work. The 32 MB unallocated headroom (§6.2) is partly this risk's budget. |
| R7 | **Data-source friction for users** — requires a PC copy (Steam/GOG/CD); Xbox discs don't work (§0.1); users whose only copy is the Xbox version are excluded. | Builder feedback / GitHub issues pattern after release. | README and builder errors name exactly which files from which editions work; nothing to engineer away — it is the BYO model's honest edge, documented up front rather than discovered by users. |
| R8 | **Upstream divergence** — the forked community line keeps moving; security/bug fixes land upstream after the fork. | Upstream release cadence vs the fork's pinned tag (§1.1). | Pinned-tag policy with deliberate cherry-picks (§1.1); the platform code is isolated in its own directories (§1.5) precisely so upstream game/engine fixes stay cherry-pickable. |

### 6.6 Effort sizing (t-shirt, relative — no timelines)

| Phase | Size | What dominates it |
|---|---|---|
| Phase 0 (Build 0 + seam inventory + Builds 1 & 2 + exit report) | **XL** | The 2001-C++ fix tail (unknown length until Build 0), the citro3d backend v1, two measurement harnesses. |
| Phase 1 (vertical slice) | **XL** | Controls/gyro feel iteration on hardware, NDSP backend, save system hardening, menus — breadth of small systems, each with a hardware loop. |
| Phase 2 (full TFE) | **XL** | Per-level validation breadth + the measurement-driven performance pass + the stereo decision's implementation work. |
| Phase 3 (TSE + polish + release) | **L** | TSE is a data pack on a finished engine port; the size lives in validation breadth and the builder/updater release plumbing, not new engineering. |
| **Whole project** | **XL (multi-phase)** | For calibration against Nate's other candidates: unlike Jak, no phase contains a research problem — every phase's work is known-shaped porting, with Phase 0 existing to price the three measured unknowns (CPU, renderer, toolchain) before the XLs are committed to. |

---

## 7. Open questions — decisions only Nate can make

These are phrased as decisions, in the order they'll be needed. Everything
not listed here, this plan decides or measures.

- **Q1 (before Phase 0): The PC-Classic trade.** The port is the PC Classic
  games — save-anywhere, unsplit levels, no lives system, no phone-booth
  checkpoints — because the Xbox edition's data and code were never
  released, and an Xbox disc can't feed the port (§0.1). **Is PC Classic
  the game you want, knowing it's not a 1:1 recreation of your Xbox disc?**
- **Q2 (before Phase 0): Repo name and presentation.** The repo/binary name
  (GPL gives no trademark rights — it can't present as an official Serious
  Sam product, §1.2). Your call, in your house style.
- **Q3 (at Phase 0 exit): The gate.** This plan proposes locked-30-mono as
  PASS, with 60/stereo as measured stretches (§0.3) — a *lower* bar than
  your Jak 60-or-bust rule, set because your reference version of Sam is a
  ~30 fps console game. **Do you accept that gate, or does Sam get the Jak
  treatment (60 or it's not as good as the OG)?** If the Phase 0 numbers
  make 60 look reachable, this question may answer itself — the exit
  report will put it to you with the logs attached either way.
- **Q4 (at Phase 0 exit): Shadows.** If the blob/projected shadow path is
  what the hardware affords, is that Sam enough — or is the real-time
  shadow look load-bearing for you in a way that re-prices Phase 1?
  (Judged on the Build 2 screenshot set.)
- **Q5 (Phase 1): Autosave.** PC Sam has none; the plan ships none. Do you
  want a level-start autosave as a config toggle (default OFF), or does
  save-anywhere stay the only model, untouched?
- **Q6 (Phase 1, first playable): Controls defaults.** Gyro default ON
  (low sensitivity) or OFF? Quick-save/quick-load on SELECT as proposed
  (§3.3), or the reverse? Aim assist default (OFF / mild / Xbox-like)?
  These are set from your hands on the first playable build — the plan
  needs your verdicts, not your guesses in advance.
- **Q7 (after shipping, if ever): Co-op.** Local-wireless co-op is out of
  Phases 0–3 (§4.4). If the single-player port ships and you want it, a
  dedicated UDS-transport spike gets priced then. **Not a decision needed
  now** — listed so its absence from the plan is a recorded choice, not an
  oversight.
- **Q8 (Phase 3): The bottom-screen map.** A converter-generated static
  map ships only if it's genuinely readable (§5.2). If it's marginal —
  readable but ugly — do you want it shipped as an option or cut on
  principle (your "extra good or don't bother" standard)?

---

*End of plan. Sources: `~/workspace/serious-sam-audit.md` (primary-source
audit, Dec 3, 2026) for all foundation and fit claims; format and gate
structure follow `~/workspace/jak-phase0-scope.md`. Nothing in this plan is
started, queued, or committed — it is the document Nate asked for, and
Phase 0 begins only on his word.*
