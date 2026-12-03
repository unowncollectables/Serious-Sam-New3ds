# Serious Sam (Classic TFE/TSE) — New 3DS Port Audit

**Date:** Dec 3, 2026 · **Commissioned by:** Nate · **Auditor standard:** primary sources only (repos, READMEs, licences, store pages). Every load-bearing claim below is tagged **[VERIFIED]** (seen at the primary source during this audit), **[CLAIM]** (a project's own self-description, not independently confirmed), or **[UNVERIFIED]** (could not be confirmed — flagged, not papered over). This standard exists because the Midnight Club 3 "decomp" collapsed under it earlier tonight. Serious Sam's foundation does not collapse. Details below.

---

## Overall verdict (up front)

**Serious Sam is the most realistic non-Pokémon candidate on Nate's list so far, and it is not close.** It is the only candidate whose foundation is an *official, complete, GPL-licensed source release* that already compiles and runs on ARM hardware — including a playable port on the OpenPandora (single-core Cortex-A8 @ 1 GHz, 256–512 MB RAM, PowerVR SGX530), a machine in the New 3DS's weight class. The risks are performance risks on a proven-portable codebase, not existence risks. Jak 1's risks, by contrast, start with inventing a compiler backend that does not exist.

That said: this is a real port, not a weekend job. The engine is essentially single-threaded, the ARM11 has no NEON (the Pandora port leaned on NEON optimisations), and the renderer must be retargeted from OpenGL to citro3d by hand. Phase 0 exists to measure exactly those two things.

---

## 1. Source state

### 1.1 Croteam's official release — VERIFIED at the repo

- **Repo:** https://github.com/Croteam-official/Serious-Engine — created 2016-03-11, public, not archived, default branch `master`, current commit `b408e88`, **99 commits, 3,197 stars, 394 forks, 0 releases**. The low commit count is expected: it was a one-shot source drop, not a maintained project. **[VERIFIED — repo page, this audit]**
- **Licence:** GNU GPL v2.0 — stated in the repo metadata and the README's License section. Exceptions carved out in the README: zlib (own licence), the LightWave SDK (NewTek), and libogg/libvorbis (Xiph) are *not* GPL. There is **no non-commercial clause** in the README or licence summary. **[VERIFIED]**
  - Standard legal judgement (not licence text): GPL-2.0 grants no trademark rights, so a port can be source-compatible and GPL-compliant while still not being an "official Serious Sam product." Every community port below lives under exactly this arrangement. For Nate's model this is a *fit*, not a problem: GPL-2.0 requires source availability for distributed binaries, and his all-GitHub release pattern already publishes everything.
- **What it includes** (README project list, **[VERIFIED]**): the full `Engine` (Serious Engine 1.10), **`EntitiesMP` — "All the entity logic," `GameMP` — "All the game logic,"** the `SeriousSam` main executable, `DedicatedServer`, the `Ecc` entity-class compiler (the custom tool that compiles `.es` entity files — a build-time dependency any port must reproduce), `WorldEditor`, `Modeler`, `SeriousSkaStudio`, plus the `GameAgent` master-server in Python, and bundled libogg/libvorbis.
  - In plain terms: this is not "engine only." **The complete game code for the Classic games is in the release.** One codebase builds both TFE and TSE (community builds use a `-DTFE=TRUE` switch — **[VERIFIED]** in the fgsfdsfgs and tx00100xt build instructions).
  - Version note: secondary coverage describes 1.10 as a slightly modified 1.07 made easier to compile on modern systems. **[CLAIM — GameFromScratch/SeriousZone coverage, not stated in the repo itself]**
- **What it excludes** (README "Optional features" / "Running," **[VERIFIED]**):
  - **All retail game data.** The repo ships one free resource pack, `SE1_10.gro`, that lets the engine run standalone, but TFE/TSE levels require copying the games' `.gro` files from your own copy.
  - **MP3 playback is disabled** — it needs `amp11lib.dll`, "distributed with older versions of Serious Sam: The First Encounter." (Community lines have since reimplemented/bundled an amp11lib under GPL-2.0 — the tx00100xt README lists it in its licence section. **[VERIFIED]**)
  - **IFeel force-feedback and 3D Exploration support are disabled "due to copyright issues"** — both need DLLs from the original game. Neither matters on 3DS.
  - DirectX 8 support is present but off by default (the `SE1_D3D` switch) — relevant only as evidence the renderer already sits behind an abstraction with two backends (see §3).

### 1.2 The maintained community lines — which is canonical in practice

| Line | Repo | State (this audit) | Targets |
|---|---|---|---|
| **SeriousSamClassic (tx00100xt)** — the OpenGL line | https://github.com/tx00100xt/SeriousSamClassic | Created 2022-05-10, **269 commits, 197 stars, 8 releases / 10 tags**, GPL-2.0, CMake + SDL2, active CI | Windows, Linux, FreeBSD, OpenBSD, NetBSD, macOS, **Raspberry Pi OS** |
| **SeriousSamClassic-VK (tx00100xt)** — the Vulkan line | https://github.com/tx00100xt/SeriousSamClassic-VK | ~163 stars, same maintainer, based on sultim-t's Vulkan work; this is the line Gentoo's official `games-fps/serioussam` ebuild uses | Same OS list + Vulkan renderer |
| **sultim-t/Serious-Engine-Vk** — original Vulkan port | https://github.com/sultim-t/Serious-Engine-Vk | Last updated **Oct 2, 2020** (v0.1.4) — effectively dormant upstream; the tx00100xt VK fork is its living continuation | Windows/Linux Vulkan |
| **icculus (Ryan C. Gordon) fork** | https://github.com/icculus/Serious-Engine | The original Linux port of the 2016 drop; both tx00100xt and fgsfdsfgs lines are based on it. Its own build scripts are old (a 2026 forum user reports it no longer compiles cleanly with modern compilers — **[CLAIM, single user report]**) | Linux |

**Canonical in practice:** tx00100xt's pair of repos. They are the only lines with current releases, distro packaging (Ubuntu PPA, Arch AUR, Gentoo ebuild, Flatpak, Snap, AppImage), and CI. For a 3DS port the **OpenGL (non-VK) line is the relevant ancestor** — Vulkan is a dead end on PICA200 — and its README's CI table lists **armv7l and aarch64 builds** among its automated targets. **[VERIFIED — README build-status table]**

### 1.3 Existing ARM and console ports — the precedent shelf

This is where Serious Sam separates itself from every other candidate audited tonight:

- **OpenPandora (ptitSeb)** — https://github.com/ptitSeb/Serious-Engine, packaged at repo.openpandora.org. The Pandora is a **single-core Cortex-A8 (600 MHz base / 1 GHz "Gigahertz" model), PowerVR SGX530, 256 MB (CC/Rebirth) or 512 MB (GHz)** — the closest shipping relative of this port's target hardware. The package pages state: TFE "**runs ok on Gigahertz model. It's playable on Rebirth (even on CC)**"; TSE "runs ok on Gigahertz model, but is more demanding… FrameRate are globally a bit lower, but still playable." **[VERIFIED — package descriptions]** Caveats that matter: it renders through **gl4es** (an OpenGL→GLES translation layer — overhead a native citro3d backend wouldn't have), and its changelogs credit "**NEON (and some non-NEON) optimisations from notaz**" — the ARM11 has no NEON, so that specific headroom does not transfer. A forum user also confirms **split-screen works** in this port. **[VERIFIED — release thread]**
- **Android (ARMv7 + ARM64, GLES 1.1)** — two independent lines:
  - Skyrimus/Serious-Sam-Android: https://github.com/Skyrimus/Serious-Sam-Android — 646 commits, 85 stars, 5 releases, created 2020; BYO `.gro` from your Steam copy. **[VERIFIED]**
  - The idTech4A++ Android launcher (glKarin) lists **Serious Sam Classic TFE and TSE (v1.10.7, from tx00100xt's code) with OpenGL ES version 1.1**, builds for **arm64 and armv7-a**, latest update 2026-09-25. **[VERIFIED — project README]** An engine that already runs under **GLES 1.1 on ARMv7** is speaking almost exactly the PICA200's language.
- **Nintendo Switch + PS Vita (fgsfdsfgs)** — https://github.com/fgsfdsfgs/Serious-Engine — 362 commits, based on icculus' fork, built with **devkitPro** (devkitA64 + SDL2 + Mesa on Switch). GameBrew documents the Switch port (2019, "very early stage and barebones" — **[CLAIM, GameBrew's wording]**) and a **Vita port updated to version "psvita2" on 2025/12/18**, GPL-2.0, requiring PC game data. **[VERIFIED — GameBrew revision records]** The Vita's quad Cortex-A9 is a CPU-class cousin of the ARM11 (its SGX543 GPU is much stronger than PICA200 — the precedent proves CPU/code portability, not GPU headroom).
- **PortMaster (aarch64 Linux handhelds)** — the engine is packaged for ARM64 handhelds, updated 2025-09-16, "needs game data." **[CLAIM-tier: via the unbaked.games index, which states its repos were checked against GitHub on 2026-11-30]**
- **SeriousRecomp (Xbox static recomp)** — a November 2026 project recompiling the *Xbox* binary to Windows/D3D11. **[VERIFIED — project page]** Irrelevant as a 3DS path (x64/Windows only), but it proves the Xbox version's data and code are being actively worked with, and it is strictly BYO-disc.

### 1.4 Any existing 3DS attempt?

**None found.** Searches run for this audit: GitHub project indexes (the unbaked.games TFE project list — six projects, no 3DS), GBAtemp (site search returns only *Serious Sam Advance* GBA-emulation threads — no native port), GameBrew's 3DS homebrew game lists (no entry; the same lists do carry ioQuake3DS and other FPS ports, so a Sam port would likely appear there), and PDRoms' 2017 archive (its Serious Sam items are the Pandora packages above). **A private or unindexed project cannot be ruled out** — but there is no public 3DS port, announcement, or WIP thread in any of the places one would normally surface.

### 1.5 The Xbox version — what Nate remembers vs what is portable

Nate grew up on the OG Xbox version, so this matters. **[VERIFIED — Wikipedia/MobyGames descriptions of the Xbox release]:**

- The Xbox version is a **merged TFE+TSE compilation** with real content differences: levels trimmed smaller (out-of-bounds areas removed, explicitly due to Xbox memory limits), **some large levels split in two** (Karnak → "Karnak" + "Ankh Pool"; Sierra de Chiapas and The City of the Gods likewise), TSE weapons appearing in TFE levels, an arcade **lives/combo scoring system**, **phone-booth checkpoints replacing save-anywhere**, added auto-aim, and a redesigned Sam model.
- One Steam-forum user additionally reports **fewer enemies** in the Xbox version. **[UNVERIFIED — single community report]**
- **The hard fact:** the Xbox version's data is *not* part of the PC source release, and the PC-based ports cannot consume Xbox data — every port above requires the **PC** `.gro` files. A 3DS port would therefore be the **PC Classic games** (save-anywhere, unsplit levels, full arenas), not a recreation of the Xbox edit. The Xbox version proves Croteam themselves considered this engine console-portable in 2002 on 64 MB hardware — with cuts. The PC content at 124–176 MB needs fewer of them.

---

## 2. Data / BYO model

**The community ecosystem already operates exactly Nate's BYO model.** Every port audited — tx00100xt, Android, Pandora, Vita, Switch, PortMaster — ships code only and instructs the user to copy `.gro` files from their own Steam/GOG/CD copy. No asset-format research is needed to establish this; it is the ecosystem's documented norm. **[VERIFIED — READMEs and package pages above]**

**Required data** (file lists **[VERIFIED]** from both the tx00100xt and Android READMEs):

- **TFE:** `1_00c.gro`, `1_00_music.gro`, `1_00c_Logo.gro`, `1_00c_scripts.gro`, `1_00_ExtraTools.gro`, `1_04_patch.gro`, plus the `Levels/` and `Help/` folders.
- **TSE:** `SE1_00.gro`, `SE1_00_Levels.gro`, `SE1_00_Music.gro`, `SE1_00_Extra.gro`, `SE1_00_ExtraTools.gro`, `SE1_00_Logo.gro`, `1_04_patch.gro`, `1_07_tools.gro`, plus `Help/`.

**Sizes** (Steam store pages, **[VERIFIED]** as published figures): TFE — 600 MB hard-drive space (minimum listing); TSE — 450 MB minimum / 550 MB recommended. Working figure for a 3DS SD install: **~1.0–1.1 GB for both games** — trivially within SD budgets and Nate's small-CIA + SD-data-folder pattern. Exact per-`.gro` byte totals were **[UNVERIFIED]** in this audit (no primary source lists them); the store figures are install footprints, not archive sums.

**Extraction sources:** Steam and GOG PC copies both work (Pandora/Vita/Android instructions all name Steam, GOG, or original CDs). **Xbox discs do not work** as a data source for these ports (see §1.5) — Nate's data source would be a PC copy, full stop.

**Format blockers for a build-time conversion pipeline:**
- `.gro` files are the engine's own archives, mounted by its virtual filesystem; the engine source includes the zlib that reads them. A 3DS build can either read them as-is from SD (every ARM port does exactly this) or pre-convert on PC. **No blocker for the base plan.** (The `.gro`-is-ZIP-derived detail is widely documented community knowledge; this audit did not re-derive it from source — treat as **[CLAIM, low risk]**.)
- Textures use the engine's `.tex` format. A community converter exists (SS1TexConverter, for Classics/Revolution `.tex`), which is evidence the format is understood and a PC-side `.tex` → PICA-native (ETC1/RGBA) conversion step is buildable. **[VERIFIED that the tool exists; its completeness is a CLAIM]**
- The one genuine conversion *requirement*: PICA200 has 6 MB VRAM and no support for the PC texture set at full size — a build-time downscale/repack pass (the patch-builder pattern Nate already uses) is the obvious shape, and the engine's own texture-quality scaling gives a runtime fallback. Judgement, not a blocker.

---

## 3. Engine fit vs New 3DS, per dimension

Reference points: original PC requirements **[VERIFIED — Steam/manual]**: minimum **Pentium II 300 MHz / K6-3 400 MHz, 64 MB RAM**, any full-OpenGL accelerator; recommended **Pentium III/Athlon 650 MHz, 128 MB**; "full experience" **1 GHz, 256 MB**. New 3DS: quad ARM11 @ 804 MHz (weaker per-core IPC than a Pentium III, and the engine is essentially single-threaded for game logic), 124/176 MB app RAM, PICA200 @ 268 MHz.

| Dimension | Verdict | Basis |
|---|---|---|
| **CPU — general** | **MARGINAL** | The recommended-spec CPU is a 650 MHz Pentium III; a single 804 MHz ARM11 core is in that neighbourhood on integer work but below it on floating point, with **no NEON** (VFP only). The strongest empirical anchor: the same code is *playable* on a 1 GHz single-core Cortex-A8 (Pandora) through a translation layer. A native build removes the layer but loses the NEON optimisations the Pandora build used. This is the port's #1 measured unknown (see §4). |
| **CPU — horde fights** | **MARGINAL** | Sam's enemy AI is deliberately trivial (charge/shoot patterns — cheap per entity by design, which is *how* the game fields its hordes). The cost drivers are entity count × (animation + collision + projectiles), not smarts. Worst-case named encounters: **The Great Pyramid finale** (the Ugh-Zan III fight with continuous reinforcement waves) and the **Dunes** arena in TFE; TSE's Grand Cathedral finale is the equivalent stress in the second game. Exact maximum *simultaneous* on-screen enemy counts are **[UNVERIFIED]** from primary data in this audit — community consensus is "dozens, peaking around a hundred," and TV Tropes notes ~500 kills in the *demo level alone* (a total, not a simultaneous count). Phase 0 must measure the real number from the data, not from folklore. |
| **CPU — animation/physics** | **YES** | Models are low-poly with engine LOD; TSE-era skeletal (SKA) animation is CPU-skinned at 2002 scales — small bone counts, small vertex counts. Physics is era-simple: gravity, bouncing projectiles, brush/entity collision, no rigid-body solver. Nothing here resembles a modern physics load. (Engine-structure judgement from the source layout and the game's documented design.) |
| **GPU / rendering** | **MARGINAL** | See detail below. The shape is right (fixed-function OpenGL 1.x-era, already running under GLES 1.1 on ARM), the exceptions are shadows, portals/mirrors, and stereo cost. |
| **RAM** | **YES** | Minimum spec 64 MB, recommended 128 MB. The 124 MB default app profile sits at the recommended line; the **176 MB profile clears it**. The Xbox ran a cut version in 64 MB total. Whole-level memory is the design (below), and levels were authored for 64–128 MB machines. Recommend the port target the 176 MB profile from day one. |
| **Storage / streaming** | **YES** | **Whole-level loads, no streaming** — the engine loads a world entire (save-anywhere and the editor's live world both presuppose it; the Xbox *splitting levels in two* to fit memory is the tell). ~1.1 GB total data on SD; load times from SD will beat the 2001 CD-ROM baseline the levels were designed around. |
| **Audio** | **YES (with a build-time decision)** | Music: TFE's is MP3-via-amp11lib originally (see §1.1); TSE's music ships as OGG and the source bundles libogg/libvorbis. SFX are era WAVs. On 3DS the sane route is Nate's usual one: **transcode music at build time** to a cheap format and mix SFX under a voice cap — NDSP's 24 voices are ample for Sam's mix (music + a capped pool of positional SFX; distant horde sounds are already culled by the engine's own sound logic). Exact engine simultaneous-channel defaults are **[UNVERIFIED]** from primary sources in this audit; no port reports audio as a blocker. MP3 decode on ARM11 is a real but small CPU tax — another reason to transcode at build time rather than decode at runtime. |
| **Input** | **YES** | The source is mouse/keyboard-first, but gamepad play is proven across the console ports (Xbox original; SDL gamepad in community lines; the Android port is touch+pad). On New 3DS: Circle Pad move + C-Stick aim is the natural mapping, and **gyro aim is additive polish the engine doesn't care about** — it just consumes look input. The Xbox version's auto-aim exists as a design reference for pad play (its code is not in the PC release). |
| **Split-screen co-op** | **Present in source; pointless on 3DS** | Split-screen exists and works in the source line (confirmed working even on the Pandora port). On a single 3DS it has no audience. Dead weight — leave it compiled out. |
| **Networking / co-op** | **PARK — plausible later, dead weight now** | The netcode is fully in the source: client-server co-op (PC supports up to 16 players), `DedicatedServer`, and the `GameAgent` master server are all in the repo. **[VERIFIED]** But it is BSD-sockets/UDP code, and 3DS local wireless (UDS) is not a socket — bridging it is a project of its own, in the same swamp as every 3DS wireless effort. It costs nothing to leave the code unported; do not let it anywhere near Phase 0/1 scope. |

### GPU detail — what the renderer actually does, and what PICA200 thinks of it

Serious Engine 1's renderer is fixed-function OpenGL 1.x-era (with the optional Direct3D 8 backend behind the same engine-side graphics API — the `SE1_D3D` switch in the official README is the visible seam **[VERIFIED]**). That seam is the single most important architectural fact for this port: **the engine already abstracts its graphics driver**, and every community port has implemented that layer against something new (SDL/GL, Vulkan, Mesa/GLES, vitaGL-style stacks). A citro3d backend is one more implementation of a seam that has been re-implemented at least four times.

Feature-by-feature (engine features **[VERIFIED]** via the Serious Engine feature documentation/wiki; PICA mapping is engineering judgement):

- **Multitexture (base + lightmap/detail), colored lighting, fog & haze** — the engine's bread and butter. PICA200's texture combiners and native fog handle this class of work directly. ✅
- **Very long view distances / huge open arenas** — geometry-cheap but overdraw- and bandwidth-hungry; at 400×240 the pixel count is ~⅓ of the 800×480 Pandora build that already runs. The 6.4 GB/s shared bus is the constraint, and 240p is the mitigation. ⚠️ manageable
- **Lens flares / sunglare** — the flare occlusion test **reads the depth buffer**. ptitSeb's gl4es documentation names Serious Sam explicitly: it "uses it just for cosmetics (Lens flare)" and "runs fine without." **[VERIFIED]** On PICA: drop the occlusion test or fake it. ✅ (degraded gracefully)
- **Real-time shadows** — SE1 does real-time shadow rendering for characters/objects. This is the feature with **no clean PICA200 equivalent** at this scale (no PC-style shadow-map sampling path in citro3d's fixed-function model); expect a downgrade path (cheaper blob/projected shadows or reduced shadow casting) and treat full parity as out of scope. This is a fidelity cut, not a feasibility question — the engine's own quality settings already scale shadows down to off. ⚠️ downgrade required
- **Portals / mirrors** — the engine supports true portal/mirror surfaces. PICA can render-to-texture, but VRAM (6 MB) makes live mirror surfaces expensive. They are rare in TFE/TSE levels; degrade or pre-bake. ⚠️ rare + degradable
- **Stereo 3D (the extra-good hook)** — PICA200 renders stereo natively and cheaply *in hardware terms*, but it doubles vertex submission and draw calls through a CPU-bound engine. Whether Sam can afford stereo at 30 is a Phase 0 measurement, not a promise. The fallback (mono 30/60) is exactly Nate's accepted "flat but exceptional" tier for non-Pokémon projects. ⚠️ measured in Phase 0

---

## 4. The hardest three problems, ranked

### #1 — Single-core CPU load in the horde fights (no NEON safety net)

**Why it's hard:** The engine's game logic is essentially single-threaded, the ARM11 core is the weakest per-clock performer this code has ever been asked to run on, and the Pandora precedent — the only data point in this hardware class — used NEON optimisations the ARM11 physically lacks. Sam *is* its horde fights; a port that only runs the quiet corridors is not a port.
**Cheapest spike (Nate-style):** Build 1 — a stripped hardware build that loads **Dunes** (TFE's big open bull-herd arena) with rendering set to wireframe/minimal, a scripted camera + auto-fire demo playback, and a log line per second: active entity count, sim ms, anim ms, render ms. Two minutes on the real New 3DS.
**Kill result:** Simulation + animation alone exceeding ~20 ms/frame sustained at the level's real peak entity count, with engine detail settings already at low. If the *game* can't fit in the frame without the renderer, no renderer work saves it — that's the Jak-60fps-gate equivalent, measured instead of argued.

### #2 — The citro3d renderer backend (shadows, portals, and stereo cost)

**Why it's hard:** It's the largest single work item: implementing the engine's graphics seam against citro3d, converting `.tex` textures at build time, and making the downgrade calls on shadows/portals/flares — then discovering what stereo does to a CPU-submitted renderer at 6.4 GB/s.
**Cheapest spike:** Build 2 — **Temple of Hatshepsut** (TFE level 1: small, indoor/outdoor mix, early-game enemy counts) rendered through a first-pass citro3d backend, scripted camera path, logging FPS/AVG/MAX and frame-time split in Nate's house style, mono vs stereo toggle in the same build. Two-minute hardware test.
**Kill result:** Mono at low settings can't hold 30 fps in the *first level's* courtyard, or stereo more than doubles frame time (making even a 30 fps stereo mode unreachable). Either result parks the project with the wall documented — the MC3 "San Diego benchmark" pattern.

### #3 — Toolchain & platform grind (2001 C++ under devkitARM)

**Why it's hard:** Not one big problem — a hundred small ones. Pre-modern C++ and x86 assumptions (the community builds carry a `USE_ASM` switch for a reason — the portable C paths must be forced), the **Ecc entity compiler** must run in the build pipeline (every console port builds a host Ecc first — **[VERIFIED]** in the fgsfdsfgs build instructions), SDL availability on 3DS is thinner than on Switch/Vita, and the engine's file I/O, threading, and memory assumptions all predate the platform. This is the problem that makes Phase 0 take weeks instead of days even when #1 and #2 pass.
**Cheapest spike:** Build 0 — before any game data exists: boot the engine on hardware using only the repo's free `SE1_10.gro` resources, reach the menu, log free memory under the 176 MB profile. This is deliberately the *first* build: it validates toolchain, Ecc pipeline, VFS-over-SD, and memory fit for almost no work.
**Kill result:** The engine + free resources can't boot/fit in the 176 MB profile, or the Ecc/entity build pipeline can't be reproduced inside Nate's GitHub Actions pattern. Either means the port's *infrastructure* is bespoke forever — a legitimate reason to park it before the fun work starts.

---

## 5. Scope sketch

**TFE first, TSE as the second data pack — not a second port.** Every community line builds both games from one codebase with a flag; TSE support after TFE works is a data + validation exercise, not new engineering. TFE is ~15 levels (incl. secret levels — secondary-source count) of Egypt; TSE adds South America / Babylon / medieval Europe on the same engine. Combined data ~1.1 GB on SD.

**Phase 0 for Serious Sam (the "Hatshepsut test"):**
1. **Build 0** — engine boots to menu on hardware with `SE1_10.gro` only; memory log. (Toolchain gate, §4 #3.)
2. **Build 1** — Dunes stress test: entity/sim timing log at real peak counts. (CPU gate, §4 #1.)
3. **Build 2** — Hatshepsut through the citro3d backend, mono/stereo frame-time log. (Renderer gate, §4 #2.)
Exit report in Nate's format: the three logs, the fidelity ledger (shadows/portals/flares — what was cut, what it bought), and a plain GO / PARK verdict. Note what Phase 0 does *not* need: no compiler-backend invention, no asset ripping research, no legal review — the foundation questions that killed or stalled other candidates simply do not exist here.

**Frame-rate expectations (honest):** Nate has set no Sam-specific gate. The original targeted 60 on a recommended PC; the Xbox and Pandora versions lived at lower, variable rates. A realistic New 3DS target is a **stable 30 mono with stereo as a measured stretch**, and 60 as an aspiration for indoor/low-count scenes — Phase 0's logs replace this sentence with numbers.

---

## 6. Sam vs Jak 1 — the risk comparison

| | **Serious Sam Classic** | **Jak 1** |
|---|---|---|
| Foundation | Official complete source (engine + all game logic), GPL-2.0, **VERIFIED at the repo** | Complete decomp (OpenGOAL) |
| Language/backend risk | **None** — portable C++ that already builds for ARMv7/ARM64, GLES 1.1 | **Existential** — no ARMv6 GOAL backend exists; one must be invented (Phase 0 Spike 1) |
| Low-end precedent | **Playable on a 1 GHz Cortex-A8 handheld** (Pandora), plus Vita/Switch/Android ports | ARM precedents (Ottsel/Precursor) target hardware far above New 3DS |
| BYO model | **The ecosystem's documented norm** — every port is code-only + user `.gro` files | BYO-ISO, also clean |
| Main risk | Performance: single-core CPU in hordes; renderer retarget effort | Performance *after* an unproven compiler research project |
| Nate's gate | None set; flat-but-exceptional acceptable | **60 fps or it's not "as good as the OG"** — a gate the hardware may simply refuse |

**Final verdict:** Serious Sam is the most realistic non-Pokémon candidate Nate has put on the list — the only one whose Phase 0 is a *porting* job with kill criteria, rather than a research project with hope criteria. Its foundation survived the same primary-source audit that killed MC3's, and it came out stronger: the claim "the source is out there and it runs on weak ARM hardware" is not a claim. It's a repo, a licence file, and a playable Pandora package, all checked tonight.

---

## Sources (primary first)

- Croteam-official/Serious-Engine (repo + README + licence): https://github.com/Croteam-official/Serious-Engine
- tx00100xt/SeriousSamClassic (repo + README, incl. data file lists, RPi/CI/ARM targets): https://github.com/tx00100xt/SeriousSamClassic
- tx00100xt/SeriousSamClassic-VK: https://github.com/tx00100xt/SeriousSamClassic-VK · sultim-t/Serious-Engine-Vk: https://github.com/sultim-t/Serious-Engine-Vk
- fgsfdsfgs/Serious-Engine (Switch/Vita, devkitPro build instructions): https://github.com/fgsfdsfgs/Serious-Engine · GameBrew, "Serious Engine Vita" / "Serious Engine Switch": https://www.gamebrew.org
- ptitSeb Pandora packages (performance statements, gl4es, BYO data): https://repo.openpandora.org/?page=detail&app=serioussam1_ptitseb · https://repo.openpandora.org/?page=detail&app=serioussam2_ptitseb · gl4es notes (lens-flare depth read): https://ptitseb.github.io/gl4es/
- Skyrimus/Serious-Sam-Android (data lists, BYO): https://github.com/Skyrimus/Serious-Sam-Android · idTech4A++ README (Sam TFE/TSE, GLES 1.1, ARMv7/ARM64): https://github.com/glKarin/com.n0n3m4.diii4a
- Steam store pages (system requirements / install sizes): TFE https://store.steampowered.com/app/41050/ · TSE https://store.steampowered.com/app/41060/
- Xbox version differences: https://www.mobygames.com/game/30978/serious-sam/ and Wikipedia, "Serious Sam (video game)" (Xbox version section)
- Aggregators used only as indexes, never as authority: unbaked.games (TFE project list, checked-against-GitHub 2026-11-30), PlayPorted, DeepWiki.

## Explicitly unverified (flagged, not hidden)

1. Exact per-`.gro` byte totals (store install footprints used instead).
2. Exact maximum simultaneous on-screen enemy count in TFE/TSE's worst encounters (Phase 0 must extract this from data/playback).
3. Engine default simultaneous audio channel count.
4. The "Xbox version has fewer enemies" report (single Steam-forum user).
5. Whether any *private* 3DS port exists (public sources searched: GitHub indexes, GBAtemp, GameBrew, PDRoms — none found).
6. SS1TexConverter's completeness against the full retail `.tex` set.
