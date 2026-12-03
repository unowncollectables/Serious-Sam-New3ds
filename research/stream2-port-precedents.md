# Stream 2 — Port Precedent Teardowns: Serious Sam Classic (Serious Engine 1) on low-end / ARM / console hardware

**Date:** Dec 3, 2026 · **Companion to:** `~/workspace/serious-sam-audit.md` §1.3 (the precedent shelf — this file is the deep teardown of every item on it) and `~/workspace/serious-sam-full-plan.md`.
**Target being predicted:** New 3DS — quad ARM11 (ARMv6K) @ 804 MHz, **no NEON** (VFP only), 256 MB RAM / 176 MB app profile, PICA200 fixed-function GPU @ 268 MHz, 400×240 top screen, citro3d, 6 MB VRAM.

## Method, sources, and what was pulled locally

Repos cloned / present in `~/workspace/research_notes/serious-sam-deep/downloads/` (Dec 3, 2026):

| Local folder | Upstream | Used for |
|---|---|---|
| `ptitSeb_Serious-Engine` (210 MB, full history) | https://github.com/ptitSeb/Serious-Engine | NEON teardown — working-tree source read directly (`Templates/BSP.cpp`, `Models/RenderModel_View.cpp`, `World/WorldRayCasting.cpp`, `Base/Base.h`, `Templates/BSP_internal.h`); the Build 07 commit patch (`4108f921`, "Pandora version build 07, with notaz improvements", 2017-05-28) was additionally read via the GitHub API to enumerate exactly which files notaz's work touched |
| `fgsfdsfgs_Serious-Engine` (218 MB) | https://github.com/fgsfdsfgs/Serious-Engine | Switch glue read directly (`Sources/build-switch.sh`, `Sources/CMakeLists.txt` `SWITCH_LIBNX` blocks, SDL_GL usage in `GfxLibrary.cpp`); Vita branch (`psvita`) file tree enumerated via GitHub API (branch exists alongside `master`; releases `psvita1` 2025-11-16, `psvita2` 2025-12-17, `nx1` 2019-12-28) |
| `aarcangeli_Serious-Sam-Android` (219 MB) | https://github.com/aarcangeli/Serious-Sam-Android | Android ancestor line — build files read directly (Engine links `GLESv2 EGL log android OpenSLES`) |
| `Skyrimus_Serious-Sam-Android` | https://github.com/Skyrimus/Serious-Sam-Android | Clone present but its working tree was **not populated when inspected** (only `.git` visible); Android findings therefore rest on the aarcangeli clone (Skyrimus is its continuation — Skyrimus's own README directs downloads to aarcangeli's releases) plus web sources. Flagged, not papered over. |
| `tx00100xt_SeriousSamClassic` (164 MB) | https://github.com/tx00100xt/SeriousSamClassic | RPi/Pandora/Pyra compiler-flag blocks and CI matrix read directly from `SamTFE/Sources/CMakeLists.txt` and `.github/workflows/cibuild.yml` |
| `Croteam-official_Serious-Engine` (206 MB) | https://github.com/Croteam-official/Serious-Engine | Present in downloads; not re-analysed here (audit §1.1 already covers it) |

**Evidence tiers used throughout:** **[VERIFIED]** = primary source read in this stream (repo file, package page, porter’s own words, commit patch). **[ANECDOTE]** = forum/user report, single source, no measurement protocol. **[UNVERIFIED]** = could not be confirmed; listed again in §8.

**The single most important finding of this stream, up front:** *almost no port in this ecosystem has ever published a measured frame rate.* The entire precedent record is qualitative ("playable", "runs ok", "not very good", "a bit slowish") plus exactly three hard numbers: notaz's **"up to 40% speedup"** on Pandora, the Vita/Switch ports' **30+ second saves / 10–15 s autosave hangs**, and a Mesa GPU-trace replay of **44 fps at 1280×720 on a Raspberry Pi 4**. Anyone quoting a specific Pandora/Vita/Android fps figure for Serious Sam Classic is inventing it. The prediction for New 3DS in §7 is built only from what actually exists.

---

## 1. OpenPandora — ptitSeb (+ notaz) — the closest hardware relative

### 1.1 Hardware, per model [VERIFIED — Pandora wiki / package ecosystem]

| Model | SoC | CPU (stock) | RAM | GPU |
|---|---|---|---|---|
| CC (CircuitCo) | TI OMAP3530 | 1× Cortex-A8 @ 600 MHz | 256 MB DDR-333 | PowerVR SGX530 @ 110 MHz |
| Rebirth | TI OMAP3530 | 1× Cortex-A8 @ 600 MHz | 512 MB | SGX530 @ 110 MHz |
| Gigahertz (1GHz) | TI DM3730 | 1× Cortex-A8 @ 1 GHz | 512 MB | SGX530 (higher clock) |

All models: 800×480 (384,000 px) 4.3″ screen, 4200 mAh battery. Sources: https://pandorawiki.org/index.php?title=User_manual · https://www.pandorawiki.org/index.php?title=DraStic_Compatibility_List (model table in its notes). Pandora CPUs were routinely user-overclocked (800 MHz–1 GHz+ on CC/Rebirth units appears throughout the wiki's compatibility lists), which is one reason per-model fps claims from forums are unusable even where they exist.

### 1.2 What the package pages actually claim [VERIFIED — porter's own package text]

- TFE (v1.10.0.08, final build 08, Jul 25 2017): *"The game runs ok on Gigahertz model. It's playable on Rebirth (even on CC). It's advised to use the latest SGX Driver for better performance and stability."* — https://repo.openpandora.org/?page=detail&app=serioussam1_ptitseb
- TSE (v1.10.0.08): *"The game runs ok on Gigahertz model, but is more demanding than the First Encounter. FrameRate are globally a bit lower, but still playable."* — https://repo.openpandora.org/?page=detail&app=serioussam2_ptitseb
- TSE demo PND: *"The game speed is correct on Gigahertz, but a bit slowish on Rebirth model."* — repo.openpandora.org listing via https://www.pyra-handheld.com/boards/tags/gl4es/page-3
- Full build history (both games): 01 initial → 02 SDL2 → 03 glshim autodetect → 04 MP3 support (TFE) / **NEON optimisations (TSE)** → **05 NEON optimisations (TFE)** → 06 "some more optim", gcc 7.1 → 07 "fixes in Math functions" + dithering-related work → 08 dithering fix. Full text on both package pages above and the release threads: https://pyra-handheld.com/boards/threads/serious-sam-first-encounter.77225/ · https://www.pyra-handheld.com/boards/threads/serious-sam-the-second-encounter.77226/page-2

**No numeric frame rate, resolution setting, battery figure, or load-time figure is published on either package page or in either release thread.** Resolution is the panel's native 800×480 (the PND ships "some preconfigured config" on first run — ptitSeb's words in the release thread — but the config's contents are not documented anywhere public; see §8). Split-screen is confirmed working by a forum user in the TFE thread **[VERIFIED as a feature, ANECDOTE as to performance]**.

Playability corroboration (qualitative): a user reports **finishing all of TFE on Pandora** ("I HAVE FINISHED SERIOUS SAM: THE FIRST ENCOUNTER ON PANDORA!!!", thread p.3) and ptitSeb reports playing TSE "to the big arena with the big boss without any issues (it's not super fast in the…)" — the sentence trails off in the archived thread; the honest reading is *completable, not fast*. A Pyra-board retrospective (2021) summarises: *"on my 1GHZ Pandora the game ran really well, completed it without issues… Second Encounter on the other hand did have a little sluggishness compared to the first."* — https://pyra-handheld.com/boards/posts/1696501/ **[ANECDOTE, but from a completer]**

### 1.3 The NEON optimisations — exactly what notaz touched [VERIFIED — commit patch + current source]

This is the question the audit left open. It is now answered at file level.

**Provenance:** Build 05 (TFE, Sep 2016 era; gcc 6.1) / Build 04 (TSE) credit *"NEON (and some non-NEON) optimisations from @notaz"*. ptitSeb's announcement, verbatim: *"Thanks to the hard work of @notaz, Serious Sam: The First Encounter is much faster now, and you can expect **up to 40% speedup**!!!"* — https://pyra-handheld.com/boards/threads/serious-sam-first-encounter.77225/page-3. For TSE he immediately qualifies it: *"TSE is more GPU intensive, and the optimisation are less spectacular. Still, some nice speedup can be seen anyway."* That asymmetry is itself data: the optimisations are **CPU-side**, and TSE's bottleneck sits more on the GPU.

The work landed in the tree as commit `4108f921` ("Pandora version build 07, with notaz improvements", 2017-05-28, merging the Pandora branch state) and survives in current `master` (merged back 2019-03-31, commit `79d8ee7b` "Merged Pandora branch (with ARM specific optimization from notaz)"). The commit touches **58 files**; grouped: Graphics 13, Terrain 9, Base 7, Brushes 4, Entities 3, Math 3, Rendering 3, Ska 3, Templates 3, World 3, Models 2, Light 1, plus entity/game files. Most of those 58 are *not* NEON — they are the supporting refactor (below). The actual NEON/ARM-asm surface in the shipped code is small and precisely located:

**(a) BSP sphere/box classification — the big one.** `Sources/Engine/Templates/BSP.cpp` + `BSP_internal.h`:
- `SPHERE_HACK` is enabled for `#if defined __arm__ && defined __ARM_PCS_VFP` (BSP_internal.h:24–26) — i.e. ARM hard-float builds generally, not Pandora-only.
- `BSPNode<double,3>::TestSphere` / `TestSphere_hack` and the `float` specialisation are rewritten in hand NEON/VFP inline asm: the plane test (dot product of sphere centre against the BSP split-plane normal, compared against ±radius) is done with `vld1.64` loads, `vmul.f32`, `vpadd.f32`, `vcgt.f32`, and — for the double-precision tree — a `doubles_to_floats` NEON sequence that truncates the double-precision plane data to float *in registers* so the traversal can run in single precision. The walk is unrolled to prefetch the front/back child nodes while classifying.
- **What this is in game terms:** BSP `TestSphere`/`TestBox` is the engine's core *visibility + collision classification* primitive — it is what entity-vs-world, camera, and render-culling queries traverse constantly, for every entity, every frame. It is not a rendering cosmetic and not entity AI. This is the sim/culling hot path.

**(b) Model texcoord generation.** `Sources/Engine/Models/RenderModel_View.cpp` (~line 2107): under `#elif defined(__ARM_NEON__)`, the per-vertex texture-coordinate scaling loop (u×fTexCorrU, v×fTexCorrV for every vertex of every rendered model surface) is a NEON loop processing 2 vertices/iteration with `vld1.32`/`vmul.f32`/`vst1.32` and a `pld` prefetch. This replaces an x86 inline-asm block (the same function carries the original MSVC x87 asm under `__MSVC_INLINE__`). In game terms: **CPU-side vertex preparation for models** — the per-frame cost of feeding animated/entity models to the GPU.

**(c) World ray casting.** `Sources/Engine/World/WorldRayCasting.cpp` (~line 515): under `#if defined __ARM_NEON__`, the ray-vs-brush-polygon plane-distance test is partially vectorised (`vcge.f32` compares, register-pinned `s0`/`s2` distances, plus `pld` prefetch of the next polygon's plane — the code comment even admits "take the cache miss"). Ray casting is the engine's hitscan/collision/pickup query path.

**(d) The non-NEON half of notaz's patch — which matters MORE for the 3DS, because it transfers:**
- **`FASTMATH` / PCS calling convention:** on Pandora, hot math functions (`BSPNode::TestSphere`, `TestBox`, terrain `TestRayCastHit`) are declared `__attribute__((pcs("aapcs-vfp")))` (Base.h:80–83) so float arguments/returns pass in VFP registers instead of the soft-float ABI's core-register shuffle. This is a pure calling-convention win, fully available on ARM11/VFP.
- **16-bit indices on all ARM builds:** `INDEX_T` = `unsigned short` / `GL_UNSIGNED_SHORT` for `PLATFORM_PANDORA` *and* generic `__arm__` (Base.h:84–87), vs 32-bit on desktop. Halves index-buffer memory traffic through `Gfx_wrapper`'s `gfxDrawElements` path and every element array in `DrawPort`/`Shader`. Transfers to 3DS unchanged (citro3d indices are 16-bit-friendly anyway).
- **Double→float BSP work:** the commit adds `CreateBSPPolygon`/`CreateBSPPolygonNonPrecise` overloads for `BSPPolygon<FLOAT,3>` alongside the `DOUBLE` originals (Brush.h:408–411) — i.e. parts of the brush/BSP pipeline that upstream ran in double precision were given single-precision paths. On Cortex-A8 (and ARM11), double-precision VFP is dramatically slower than float; this is plausibly a large share of the 40%.
- **Collateral fixes in the same series:** Build 07 "fixes in Math functions" and the replacement of the engine's custom sin/cos with the standard version (commit `dce39158`, "Use standard Sin/Cos version (fixing 'The Pit' tilting floor issue…)") — a correctness bug found *because* of the Pandora work, in math code every platform shares.
- Build 06/07 also carry a portable-C dithering fix (commit `360d19b0`, shadow red-artefact fix) — rendering correctness, not speed.

**What NEON was NOT used for** (negative findings, checked in the current tree): no NEON in entity logic (`EntitiesMP` untouched by the asm), no NEON skeletal-animation skinning path in `Ska/RMRender.cpp` (touched by the commit for the refactor, but contains no `__arm__`/NEON blocks in current master), no NEON audio/mixing work, no NEON texture work. The complete `__ARM_NEON__`-guarded surface of the current tree is exactly **two files** (RenderModel_View.cpp, WorldRayCasting.cpp); the BSP work is guarded by `__arm__`/`SPHERE_HACK`, not the NEON macro, because it mixes VFP + NEON instructions.

**Transfer analysis for ARM11 (no NEON):** items (a)–(c) as written **cannot compile** for the 3DS — they use 128-bit Q registers (`vmul.f32 q0`, `vld1.64 {d16,d17}` pairs spanning NEON register file semantics) that VFP-only hardware doesn't have in that form. But the *scalar VFP fallbacks are in the same functions* (the `#else` branches are plain C float dot products), and items (d) — PCS convention, 16-bit indices, float-instead-of-double BSP — are architecture-portable and were described by ptitSeb as part of the same speedup. **The honest decomposition of "up to 40%" is therefore: an unknown split between (i) NEON vectorisation of BSP/texcoord/raycast, which the 3DS loses, and (ii) float-precision + calling-convention + index-width work, which the 3DS keeps.** Nobody published the split. Phase 0 item 1.4 in the full plan exists precisely to measure it; §8 flags it as unverifiable from public sources.

### 1.4 gl4es in the Pandora render path [VERIFIED — gl4es's own documentation]

- The Pandora build does **not** port the renderer. The engine's desktop OpenGL 1.x code runs unmodified on top of **gl4es** (ptitSeb's OpenGL→GLES translation layer, forked from lunixbochs' glshim; early Pandora builds used glshim, with an autodetect script added in Build 03 before gl4es became the standard path). Package text: *"The game use gl4es."*
- gl4es provides OpenGL 1.5/2.x functionality over a GLES 1.1 or GLES 2.0 backend: it batches `glBegin/glEnd` immediate-mode submission, caches GL state, and can synthesise VBOs from display lists. Its own site states the performance model plainly: *"while gl4es is a wrapper, there are many caching and works done in gl4es to avoid slowdown and bottleneck… on other engine and games, gl4es can be (much) faster than straight GLES conversion (especially if there are a lot of glBegin/glEnd drawing commands)"* — https://ptitseb.github.io/gl4es/ . **No percentage overhead figure for gl4es on Serious Sam (or generally) has ever been published by ptitSeb** — §8.
- Hard limitation that touches Sam directly: *"GLES1.1 and GLES2.0 hardware do not allow reading Depth buffer… Some FPS are using it just for cosmetics (Lens flare) and run fine without, like Serious Sam (both First and Second Encounter)"* — ibid. So the Pandora port simply **loses the lens-flare occlusion test**; the flare renders unoccluded. (Matches audit §3.)
- Other documented gl4es limits relevant to SE1: no `GL_FEEDBACK`, occlusion queries implemented at 0-bit precision, NPOT textures restricted with repeat wrapping.
- Driver sensitivity is part of the record: both package pages advise *"use the latest SGX Driver for better performance and stability"* — i.e. on SGX530, the closed PowerVR driver version was a visible performance variable, a cost class a native citro3d backend doesn't have (and whose absence cuts in the 3DS's favour when comparing against Pandora results).

### 1.5 Pandora → Pyra (the same line, one generation up) [VERIFIED existence; ANECDOTE performance]

ptitSeb's tree also carries a `PYRA` build profile (added 2020–2021; `-mcpu=cortex-a15 -mfpu=neon-vfpv4` in the tx00100xt CMake the line later fed into). The DragonBox Pyra is dual Cortex-A15 @ 1.5 GHz + SGX544MP2, 720p. Forum reports on the Pyra DBP build: *"It's really good IMO, no noticeable slowdowns… on my 1GHZ Pandora the game ran really well"* and a build note that the gl4es build *"fails to initialize screen 4 tries out of 5. When it does work, it's fast"* — https://pyra-handheld.com/boards/posts/1696501/. A dual-A15 at 1.5 GHz is roughly 3–4× the Pandora's per-core throughput and far above an ARM11; this data point bounds the engine's CPU demand from above (it is *not* CPU-starved on A15-class cores) and says nothing direct about ARM11.

### 1.6 Battery / load times (Pandora)

**Nothing published.** No battery-life, load-time, or thermal figure exists in the package pages, release threads, or the repo. §8.

---

## 2. Android lines

### 2.1 aarcangeli → Skyrimus (the main line) [VERIFIED — repos]

- **aarcangeli/Serious-Sam-Android** (created 2019-02-18; releases v1.00→v1.04.0, Feb–May 2019) is the original Android port; **Skyrimus/Serious-Sam-Android** (created 2020-02-05; 85 stars; releases to v1.05.3, 2022-11-26; repo still pushed 2026) is its continuation with gyro aim, Android TV, auto-aim customisation, and both `armeabi-v7a` and `arm64-v8a` builds. Skyrimus's README still points at aarcangeli's release page for APKs. Repos: https://github.com/aarcangeli/Serious-Sam-Android · https://github.com/Skyrimus/Serious-Sam-Android
- **Renderer adaptation [VERIFIED from the aarcangeli tree's build files]:** the Engine library links **`GLESv2`, `EGL`, `OpenSLES`** (`Serious-Engine/Sources/Engine/CMakeLists.txt`: `target_link_libraries(Engine GLESv2 EGL log android OpenSLES)`), builds with `USE_PORTABLE_C` defined, and keeps the engine's own OpenGL wrapper (`Gfx_wrapper_OpenGL.cpp`) as the render path — i.e. this line retargeted the engine's GL seam at **OpenGL ES 2.0** directly, not via gl4es. Audio goes through OpenSL ES. There is no SDL in this line; platform glue is Android NDK/JNI (`AndroidBindings`).
- Changelog evidence of the performance trajectory (aarcangeli CHANGELOG.md, https://raw.githubusercontent.com/Skyrimus/Serious-Sam-Android/master/CHANGELOG.md): v1.02 (2019-03-11) *"Multithreading support"*; v1.03.0 (2019-04-14) *"Many more fps"* + original menu ported; v1.05.3 notes (via Steam Community guide summary) include fixed lighting/shadows "1 in 1 like on PC". **No version of the changelog attaches a number to "more fps", and no device-specific performance matrix was ever published.** §8.
- The only third-party review found (TapTap, of Skyrimus 1.05.3) is qualitative and mixed: *"Lag during hordes, occasional crashes"*, compressed/blurry textures, Russian-only menus — https://www.taptap.io/tw/post/10422880 **[ANECDOTE-tier review; device unspecified, which makes it unusable as a measurement]**. Its one useful signal is *which* failure mode survives onto (unspecified, presumably mid-2010s+) phone hardware: horde scenes.

### 2.2 glKarin / idTech4A++ (diii4a) [VERIFIED — project README]

- The idTech4A++ launcher (https://github.com/glKarin/com.n0n3m4.diii4a) lists **Serious Sam Classic TFE and TSE, engine version 1.10.7 (tx00100xt code), OpenGL ES version 1.1**, architectures **arm64 + armv7-a**, Android 4.4+, latest update 2026-09-25 (per audit §1.3, re-confirmed this stream from the README header: arch "arm64 armv7-a", platform "Android 4.4+").
- Significance: this is an independent second Android adaptation of the *maintained* tx00100xt code, and it targets **GLES 1.1** — a fixed-function profile. An SE1 renderer that already runs within GLES 1.1's feature envelope (no shaders required) is the strongest available evidence that PICA200's fixed-function TEV model covers the engine's needs without programmable-pipeline emulation.
- **No frame-rate or device-tier data is published for the Sam module specifically** (the README's performance material concerns its Doom 3/idTech4 core). §8.

### 2.3 What Android does and doesn't prove

Every Android device this code has ever been demonstrated on has NEON, an out-of-order or much newer in-order core, and a programmable GPU — the floor of the Android ecosystem (2019-era budget SoCs) is still well above an ARM11 + PICA200. Android proves *code portability and GLES retargeting*, and its changelogs prove the stock code needed "many more fps" of optimisation work even there. It provides **zero** usable performance prediction for the 3DS.

---

## 3. fgsfdsfgs — Switch and PS Vita (devkitPro line)

### 3.1 Codebase structure vs a hypothetical 3DS port [VERIFIED — repo]

- One repo, https://github.com/fgsfdsfgs/Serious-Engine (created 2018-10-04, 14 stars), based on **icculus' fork** (not tx00100xt, not ptitSeb). Branches: `master` (Switch + desktop) and `psvita`. Releases: `nx1` (2019-12-28), `psvita1` (2025-11-16), `psvita2` (2025-12-17).
- **Switch glue [VERIFIED from the local clone]:** devkitPro throughout — host Ecc built first (build-switch.sh carries the comment *"IMPORTANT: run another build script first to at least get a ecc binary for your host platform"*), then CMake with `$DEVKITPRO/switch.cmake`, `USE_ASM=FALSE`, packages `switch-mesa switch-libdrm_nouveau switch-libvorbis switch-libogg switch-sdl2 switch-zlib libnx` (README). Platform code is a thin `#ifdef PLATFORM_SWITCH` scatter (Timer, Console, Adapter, Gfx_OpenGL deinit) over the stock SDL2 + OpenGL engine: `GfxLibrary.cpp` drives a real SDL GL context (`SDL_GL_SetSwapInterval`, `SDL_GL_SwapWindow`, `SDL_GL_GetDrawableSize`). In other words the Switch port changed **almost nothing** in the engine — Mesa provides desktop-class GL on Tegra, SDL2 provides everything else, and the port is build-system + input/timer fixes (commit history is dominated by exactly that: "switch: finally fix the goddamn timers", "switch: hackfix resolution changes", swkbd menu input, NACP generation).
- **Vita glue [VERIFIED from branch tree via API]:** the `psvita` branch adds a `PSVita/` packaging tree (per-game `sce_sys` LiveArea assets for `ssam-tfe`/`ssam-tse`), a `Sources/build-psvita.sh`, and requires **`libshacccg.suprx`** at runtime (GameBrew) — the Vita homebrew shader-compiler runtime, i.e. the Vita build goes through the Vita's GLES-with-runtime-shader-compilation stack (the vitaGL family approach) rather than a native sceGxm rewrite. It is a *separate VPK per game* (TFE and TSE are distinct installs, unlike the Switch's single tree).
- **Lesson for the 3DS port, stated plainly:** fgsfdsfgs is the *minimum-effort* shape of an SE1 console port — viable only because Switch/Vita homebrew ecosystems supply SDL2 + a GL implementation. devkitARM/3DS supplies neither at that level (SDL for 3DS is thinner; there is no GL at all — citro3d is not GL). The fgsfdsfgs tree is therefore a reference for *build/Ecc/devkitPro plumbing only*; its renderer path is the one part that cannot be reused, which is exactly the audit/full-plan position. Its performance results (below) must also be read as "what stock icculus-tree code does when you change nothing" — a floor, not a target.

### 3.2 Vita performance record [VERIFIED — porter's own known-issues text]

There are **no fps numbers** for the Vita port anywhere — not in the repo, not on GameBrew, not on VitaDB (entries 1344/1345, linked from GameBrew: https://www.rinnegatamante.eu/vitadb/#/info/1344), not in the PSX-Place release thread. What the porter himself publishes (GameBrew "Serious Engine Vita", v psvita2, 2025/12/18: https://www.gamebrew.org/wiki/Serious_Engine_Vita; mirrored at https://psx-place.com/resources/serious-sam-tfe-vita-port-by-fgsfdsfgs.1630/ and https://store.brewology.com/vita/serious-sam-tfe/):

- *"The performance is not very good, especially in scenes with lots of dynamic lights."*
- *"The game takes a long time to load, both at startup and when loading into a level."* (No seconds figure for loads.)
- *"Saving takes a very long time (**30+ seconds**). The game autosaves at the start of each level, which can't be disabled."* — psvita2 changelog: *"The game will now buffer saves, which makes them take a lot less time"*; the in-level autosave hang is quantified as *"should take up to **10–15 seconds**"*.
- *"'Precache shadowmaps' is enabled by default, which results in less lag in game, but significantly increases load times"* — a direct, porter-made trade: shadowmap precaching moves cost from frame time to load time.
- Tuning knob offered to users: *"You can turn dynamic lights off for a performance increase by setting `shd_iAllowDynamic` in Scripts/PersistentSymbols.ini to 0"* — with the warning that dynamic lights are integral to some levels. The porter adds: *"Play around with the Scripts/PersistentSymbols.ini file and Advanced rendering settings. I still haven't figured out the optimal configuration."*
- *"TSE might run out of memory in levels with lots of enemies, though I haven't witnessed it happen."*
- *"Network multiplayer doesn't seem to work. Split screen kind of works, but probably runs like ass."*
- Stock demos desync (1.10 vs 1.07 demo version mismatch suspected by the porter).
- Resolution: **not stated anywhere**. The Vita panel is 960×544; whether the port renders at native or a lower internal resolution is undocumented — §8. (Do not assume native.)

Version history: psvita1 (2025-11-16) → psvita2 (2025-12-17/18). The only psvita2 change is the buffered-saves fix. There is no psvita3 and no performance-focused release as of this writing.

### 3.3 Switch performance record [VERIFIED — GameBrew known issues, v nx1]

GameBrew "Serious Engine Switch" (https://www.gamebrew.org/index.php?title=Serious_Engine_Switch): the port is *"still in very early stage and barebones"*; known issues as of nx1 (2019-12-29) include:

- *"Performance is quite bad, especially on some particular levels, which seems to mostly be caused by dynamic lights."*
- *"The game takes a long time to load."*
- *"Splitscreen seems to work… but it will probably not run well unless you overclock or disable dynamic lights."*
- *"Low framerate / broken timing in menus"*; NETRICSA menus not controllable except quit.
- Same `shd_iAllowDynamic=0` advice as Vita.

**No fps numbers for the Switch homebrew port exist either.** (The *commercial* Serious Sam Collection on Switch is a different engine line — HD remasters + Sam 3 — and its reviewed 60 fps TFE HD says nothing about SE1; it is excluded from this teardown deliberately. Nintendo Life's review of that collection: https://www.nintendolife.com/reviews/switch-eshop/serious_sam_collection)

### 3.4 What Vita/Switch imply — and don't — for ARM11/PICA200

The Vita is the cautionary data point of this whole stream, and it must be read carefully:

- Vita CPU: quad Cortex-A9 @ ~444 MHz (games) — ARMv7, NEON, out-of-order-ish class well above ARM11 per clock; GPU SGX543MP4+ is a programmable tile-based GPU an order of magnitude beyond PICA200; 512 MB RAM + 128 MB VRAM. The Switch is further away still (quad Cortex-A57 @ 1.02 GHz, Maxwell GPU, 4 GB).
- **And yet** the stock-code port on Vita earns "performance is not very good" from its own author, with dynamic lights named as the worst cost on *both* consoles. Two readings are possible and the record supports both simultaneously: (i) the fgsfdsfgs ports are deliberately unoptimised (stock icculus code, GL translation layer, no platform tuning — the author says he hasn't even found the optimal *config* yet), so they measure the cost of *not optimising*, not the engine's floor; (ii) SE1's dynamic-light/shadowmap path is genuinely expensive on tile-based mobile GPUs, and that specific subsystem — not raw polygon throughput — is what will hurt on PICA200 too. Reading (ii) is corroborated independently by the Pandora record (ptitSeb: TSE, the more GPU/lighting-heavy game, gained least from CPU optimisations) and by the plan's existing disposition (shadows downgraded, dynamic lights a config knob). 
- What Vita does **not** imply: that the engine's CPU sim is too heavy for weaker cores. The Vita complaints are about *rendering features* (dynamic lights, shadowmaps) and *I/O* (loads, saves) — never about entity counts or game logic. The Pandora record (single A8, completable games) remains the CPU-side anchor.
- The save/load numbers are a transferable warning of a different kind: SE1's save serialisation + slow storage = **30+ s** on Vita's memory card; the fix was trivial (buffered writes) and halved-plus the pain. On 3DS SD the same trap exists and the same fix (write-to-temp, buffered, off the frame path) applies — already in the full plan §3.2.

---

## 4. Raspberry Pi builds (tx00100xt line)

### 4.1 What's supported [VERIFIED — repo + CI + release notes]

- tx00100xt builds for Pi via `cmake -DRPI4=TRUE` (README, https://github.com/tx00100xt/SeriousSamClassic); CI produces **Raspberry Pi OS armv7l and aarch64** binaries (`.github/workflows/cibuild.yml`, read locally: `rpios-armv7l-bin.tar.xz`, `rpios-aarch64-bin.tar.xz`, both plain and XPLUS variants).
- Compiler flags for 32-bit ARM in this line (CMakeLists, read locally): `-march=armv8-a+crc -mfpu=neon-fp-armv8 -mfloat-abi=hard -ftree-vectorize -fomit-frame-pointer`, with `-mcpu=cortex-a72` added when RPI4. The Pi 3/AlphaRemake binary release notes (2023-04-14, https://github.com/tx00100xt/SeriousSamAlphaRemake/releases/tag/v1.5.1) state binaries are *"compatible with model Raspberry Pi 3B/3B+/4/400"*, Pi 3 built with `-mcpu=cortex-a53`, and — a memory data point — *"Raspberry Pi 3 users need to delete Levels/KarnakDemo.wld and Levels/DeathMatch/DesertTemple.wld before starting TFE to avoid running out of memory."* Pi 3 has 1 GB shared with the GPU; the instruction is about the Pi OS/GPU split environment, not a measured engine footprint, but it is the only OOM guidance in the entire Pi record.
- Known-issues in every tx00100xt release: TSE can freeze on the splash screen at New Game (workaround: `sam_strIntroLevel = "";` in `SamTSE/Scripts/Game_startup.ini`) — a Pi-listed issue, engine-wide cause.
- The Vulkan line (SeriousSamClassic-VK) supports the same Pi targets with the same `-DRPI4=TRUE` switch; its wiki documents Pi 3B/3B+/4/400 builds (https://github-wiki-see.page/m/tx00100xt/SeriousSamClassic-VK/wiki/How-to-build-and-setup-on-Raspberry-PI.md).

### 4.2 The one hard Pi number [VERIFIED — Igalia/Mesa benchmark]

The **only** measured Serious Sam frame rate on any Pi, from Igalia's Mesa/V3D "Super Pages" engineering post (Oct 28, 2024, https://mairacanal.github.io/unleashing-power-enabling-super-pages-on-RPi/): a captured graphics trace (`serious_sam_trace02_1280x720.gfxr`) replayed through the Mesa driver stack scores:

| Device | CPU | GPU | Trace @ 1280×720 | fps |
|---|---|---|---|---|
| Raspberry Pi 4 | 4× Cortex-A72 @ 1.5 GHz | VideoCore VI (V3D) | serious_sam_trace02 | **44.00 → 44.21** (super pages on/off) |
| Raspberry Pi 5 | 4× Cortex-A72-class A76 @ 2.4 GHz | VideoCore VII | same trace | **60.00 → 60.03** (at the trace's 60 cap) |

Caveats that keep this honest: it is a **GPU trace replay**, not live gameplay — it exercises the renderer/driver path with recorded GL calls and excludes game-logic CPU cost almost entirely; the scene ("trace02") is unidentified; 720p is 9.6× the 3DS's pixel count. What it proves: SE1's *render submission pattern* is cheap enough that a Pi 4's modest GPU sustains 44 fps at 720p under Mesa. It says nothing about sim cost — for that, Pandora remains the only witness.

### 4.3 Pi community reports

Beyond CI/release existence, **no Pi-specific playability or fps reports with settings were found** in this stream (no forum thread with a Pi 3/4 frame rate, resolution, or preset). A YouTube title references "Serious Sam: The Second Encounter on RPI 4 — 720p max settings" (via https://www.letsplayindex.com/channels/140029-pi-labs/most-controversial) — a video existence claim, no extractable numbers; treated as **[ANECDOTE, unusable]**. §8.

---

## 5. Other data points

### 5.1 PortMaster (Linux handhelds, aarch64) [VERIFIED existence; performance UNVERIFIED]

- PortMaster carries **"Serious Sam — The First Encounter"** (`serioussam-tfe`), updated **2025-09-16**, BYO data (per the unbaked.games index, checked against GitHub 2026-11-30: https://unbaked.games/games/serious-sam-the-first-encounter/); TSE is also listed by PortMaster's Steam curator page ("There are PortMaster version for First Encounter and Second Encounter", reviews dated 2024-12-24: https://store.steampowered.com/curator/45354978/). EmuELEC's PortMaster list likewise includes it.
- PortMaster's device floor is the RK3326 class (quad Cortex-A35 @ 1.3–1.5 GHz, Mali-G31, 1 GB — e.g. Anbernic RG351 family) and the H700 class (quad Cortex-A53 @ 1.5 GHz, Mali-G31 MP2 — RG35XX/RG40XX families); the catalogue presence means the game is *expected* to run acceptably on that floor, but **PortMaster publishes no per-game performance data and no per-device report for Sam was found**. One hard compatibility datum did surface: on Allwinner H700 devices under NextUI's PortMaster, TFE is a **32-bit-only** port needing a 32-bit graphics stack — listed as incompatible/untested there for that reason (https://github.com/logarythms/nextui-portmaster-h700/blob/HEAD/README.md). That is a packaging constraint, not a performance verdict.
- Relevance: RK3326/H700 handhelds are the modern mass-market proof that SE1 is *shipped* for ~1.5 GHz quad small-core + Mali-G31 hardware at 480p–720p. Their CPUs are still ARMv8 with NEON and their GPUs programmable; the gap to ARM11/PICA200 remains, but the *shipped-and-listed* status on $60 handhelds is a real (if coarse) feasibility signal.

### 5.2 PowerPC / AmigaOS 4 [VERIFIED release; performance ANECDOTE]

- **Serious Sam TFE+TSE for AmigaOS 4**, ported by Steffen Häuser, released Nov 2025 (OS4Depot: `serioussam.lha`, v1.1, 18 Nov 2025, ~1,220+ downloads: https://www.os4depot.net/?function=browse&cat=game/fps). Native, hardware-accelerated, big-endian PowerPC (AmigaOne X1000/X5000 class machines — PowerPC cores @ 1.8–2.0 GHz with discrete Radeon GPUs). Coverage describes it as running "smoothly" on supported systems (https://www.generationamiga.com/2026/02/22/serious-sam-reborn-bringing-arena-fps-action-to-amigaos-4-and-amigaone/) — no numbers. Its value to this dossier is narrow but real: (i) the codebase survived a **big-endian** port in 2025 (relevant to code-health, not to ARM11 speed); (ii) the tx00100xt line's CI also builds **ppc64le, riscv64, s390x, mipsel, loongarch64** (README supported-architectures note: x86/aarch64/e2k officially; armv7l/riscv64/ppc64le/s390x/mipsel/loongarch64 "have definitions in the source code and compile successfully") — SE1's portability breadth is unmatched by any other candidate engine in Nate's programme. The Elbrus (e2k) builds in ptitSeb's tree (2019, "initial support for MCST Elbrus") belong to the same story.

### 5.3 macOS ARM64 [VERIFIED — repo history]

ptitSeb's tree gained "Initial support for Apple ARM64" (2021-04, PR #30) with a telling follow-up: *"force -O0 flag for every build target as a temporary workaround for segfaults"* on macOS/ARM. Mac Source Ports ships universal builds; AppleGamingWiki rates TSE native "Perfect", verified 60+ fps @ 1920×1080 on an M1 MacBook Pro (https://applegamingwiki.com/wiki/Serious_Sam_Classic:_The_Second_Encounter) — an M1 is so far above every other device in this file that the number is only useful as an existence proof, plus one caution: even on a forgiving platform, the 2001 codebase produced optimisation-level-dependent crashes on a new ARM target. Budget for that class of bug on ARMv6K too.

### 5.4 Old-PC anchor (for calibration only)

A community benchmark table (Facebook post, Sep 2026, TSE at 1280×1024) puts a **Pentium 3 733 + GeForce2 GTS** and an Athlon XP 1100 + GF3 Ti200 at the bottom of a 5-test demo suite, far below modern systems (~125–217 fps for an Athlon 64 4800+/7900GT) — the actual per-demo numbers for the P3 system are not legible in the source. **[ANECDOTE, image-only]** It adds nothing beyond the audit's already-verified Steam spec sheet (PII-300 min / PIII-650 recommended), which remains the calibration anchor.

### 5.5 SeriousRecomp (Xbox static recomp)

Excluded from performance analysis: Windows/x64/D3D11 only. Its published menu/gameplay numbers (menus 11→43–49 fps during development; Hatshepsut spawn 48–52→150–186 fps on the dev PC, https://glitchmod.com/games/serious-sam-classic-the-first-encounter/mods/quiver-serious-sam-seriousrecomp) are recomp-development trivia on desktop hardware and must not be quoted as Sam performance data.

---

## 6. Cross-port synthesis

### 6.1 The table

Performance wording is quoted/paraphrased from the cited primary source; "—" means *nothing published exists* (see §8). NEON column = whether that port's build is known to use NEON-optimised code paths from §1.3.

| Port / device | CPU | GPU | RAM | Resolution | Renderer path | NEON? | Reported performance [tier] |
|---|---|---|---|---|---|---|---|
| **Pandora CC** | 1× A8 @ 600 MHz | SGX530 @110 MHz | 256 MB | 800×480 | gl4es → GLES (SGX driver) | Yes (from Build 05) | "Playable (even on CC)" [VERIFIED, porter] |
| **Pandora Rebirth** | 1× A8 @ 600 MHz | SGX530 | 512 MB | 800×480 | gl4es → GLES | Yes | TFE "playable"; TSE demo "a bit slowish" [VERIFIED, porter] |
| **Pandora Gigahertz** | 1× A8 @ 1 GHz | SGX530 | 512 MB | 800×480 | gl4es → GLES | Yes | TFE "runs ok"; TSE "runs ok… framerate globally a bit lower, still playable" [VERIFIED, porter]; notaz patch = **"up to 40% speedup"** (TFE) [VERIFIED, porter] |
| **Pyra** | 2× A15 @ 1.5 GHz | SGX544MP2 | 2–4 GB | 1280×720 | gl4es → GLES | Yes (NEON-VFPv4 profile) | "Really good, no noticeable slowdowns" (TFE); TSE on Pandora-era hw "a little sluggish" by comparison [ANECDOTE] |
| **PS Vita (fgs)** | 4× A9 @ ~444 MHz | SGX543MP4+ | 512 MB + 128 MB VRAM | **unstated** (panel 960×544) | vitaGL-family GLES + libshacccg runtime shaders, SDL-style glue, per-game VPK | Not documented (stock icculus code; assume compiler NEON only) | "Performance is not very good, especially… dynamic lights"; saves 30+ s → buffered in psvita2; autosave hang 10–15 s [VERIFIED, porter] |
| **Switch (fgs)** | 4× A57 @ 1.02 GHz | Maxwell | 4 GB | unstated (720p/1080p panel) | SDL2 + Mesa desktop GL, devkitA64 | N/A (AArch64) | "Performance is quite bad… mostly caused by dynamic lights"; split-screen needs overclock or lights off [VERIFIED, GameBrew/porter] |
| **Android (aarcangeli/Skyrimus)** | 2019+ phone SoCs, v7a + arm64 | various Adreno/Mali | ≥2 GB typ. | device-native | Engine GL seam → **GLES 2.0** + EGL, OpenSL ES audio, NDK/JNI (no SDL) | Compiler (no hand NEON documented) | No numbers; changelog "many more fps" (v1.03.0); third-party review notes horde lag [ANECDOTE] |
| **Android (idTech4A++)** | arm64 + armv7-a, Android 4.4+ | various | — | device-native | tx00100xt 1.10.7 module at **GLES 1.1** | — | No Sam-specific data [VERIFIED absence] |
| **Raspberry Pi 3B/3B+** | 4× A53 @ 1.2–1.4 GHz | VideoCore IV | 1 GB shared | user-set | SDL2 + OpenGL (Mesa), `-DRPI4=TRUE`, NEON flags | Yes (compiler, `-mfpu=neon-fp-armv8 -ftree-vectorize`) | Builds/releases exist; OOM-avoidance file-deletion note; **no fps** [VERIFIED existence] |
| **Raspberry Pi 4** | 4× A72 @ 1.5 GHz | VideoCore VI (V3D) | 1–8 GB | **1280×720** (trace) | Mesa GL trace replay | Yes | **44 fps** on trace02 (GPU replay only, no game logic) [VERIFIED, Igalia] |
| **Raspberry Pi 5** | 4× A76 @ 2.4 GHz | VideoCore VII | 4–8 GB | 1280×720 (trace) | Mesa GL trace replay | Yes | **60 fps** (trace cap) [VERIFIED, Igalia] |
| **PortMaster floor (RK3326 / H700 handhelds)** | 4× A35/A53 @ 1.3–1.5 GHz | Mali-G31 | 1 GB | 480p–720p | gl4es-family GLES (PortMaster standard) | Yes (aarch64) | Listed/shipped (`serioussam-tfe`, 2025-09-16); **no per-game perf data** [VERIFIED existence] |
| **AmigaOS 4 (AmigaOne X5000 class)** | PowerPC @ ~2 GHz | discrete Radeon | ≥1 GB | desktop | native GL, big-endian build | N/A | "Runs smoothly" [ANECDOTE]; release itself [VERIFIED] |
| **MacBook Pro M1** | Apple M1 | M1 GPU | 8 GB+ | 1920×1080 | native GL (universal build) | N/A (AArch64) | 60+ fps [VERIFIED, AppleGamingWiki single verification] |
| **New 3DS (target, for scale)** | 4× ARM11 @ 804 MHz (engine ~1 core) | PICA200 @ 268 MHz, fixed-function | 256 MB (176 app) | **400×240** (96,000 px) | **citro3d backend (to be written)** | **No NEON exists** | — (this dossier exists to predict it) |

### 6.2 The pattern that emerges

1. **The engine's CPU sim has never been the reported problem — on any port, ever.** Every performance complaint in the entire record names the same suspects: *dynamic lights* (Vita, Switch), *shadowmaps* (Vita precache trade), *GPU-intensiveness* (TSE on Pandora), *horde scenes* (Android review), *I/O* (Vita loads/saves). No porter, reviewer, or forum completer blames entity logic, AI, or physics. The one CPU optimisation saga that exists (notaz) targeted **BSP classification, model vertex prep, and ray casting** — i.e. the *rendering-adjacent* CPU work (culling + feeding the GPU), not game logic. For the 3DS this maps directly onto the plan's Phase 0 design: Build 1 (Dunes sim) is the right gate, but the precedent record predicts Build 2's *renderer + lights/shadows* decisions are where the real fight is.
2. **TFE < TSE, everywhere, always.** Pandora ("more demanding… framerate globally a bit lower"), Pyra forum ("Second Encounter did have a little sluggishness"), Vita (TSE is the one with the OOM warning). TSE-as-second-data-pack with its own validation gate (plan §5.1) is the correct shape; TSE's Grand Cathedral must not inherit TFE's pass.
3. **Every successful low-end port cut or configured the same features:** lens-flare depth test (dropped by gl4es's nature), dynamic lights (user knob on both fgs ports), shadowmap cost (precache-or-lag trade on Vita), LOD/detail bias (Pandora forum tuning via `mdl_fLODMul/Add`, `wld_iDetailRemovingBias`). The full plan's fidelity ledger (§2.2) is not pessimism — it is a list of the exact cuts every predecessor ended up making.
4. **Translation layers are survivable; stock code is the real tax.** Pandora ran *through gl4es + a closed SGX driver* on a 600 MHz–1 GHz single core and was completable; Vita ran near-stock code on much stronger hardware and earned "not very good". The difference between those outcomes is not hardware — it's that ptitSeb/notaz *optimised* (40% from one patch series, plus per-platform config) and fgsfdsfgs, by his own account, didn't (he hadn't found the optimal config, let alone profiled). Optimisation effort, not silicon, is the best predictor in this dataset.
5. **Resolution is the silent variable nobody documented.** Pandora's 800×480 is 4× the 3DS's 400×240 pixels; the Pi trace's 720p is 9.6×. Every GPU-side complaint in the record was filed at ≥4× the 3DS's pixel count, on GPUs that are stronger per-pixel but not 4–10× stronger in fill/bandwidth terms than PICA200 at 240p. This is the strongest quantitative reason to expect the 3DS GPU side to be *less* binding than the Vita/Pandora records suggest — and it is a reason about fill rate only; it does nothing for per-vertex/per-draw CPU submission cost, which is resolution-independent and is PICA's real risk (plan §4.3).
6. **I/O is a first-class performance feature in this engine.** Vita: 30+ s saves, long loads, shadowmap precache trading load time for frame time. Pi 3: OOM-avoidance instructions. A 3DS port on SD inherits all of it; the plan's buffered/temp-file save design and converter-side pre-packing are precedent-backed, not gold-plating.

### 6.3 Prediction for New 3DS (what this stream adds to the audit's verdict)

- **CPU sim (hordes):** the Pandora anchor survives scrutiny. A single Cortex-A8 @ 1 GHz — roughly 1.3–1.6× an 804 MHz ARM11 per clock-adjusted throughput on float-heavy code, *with* NEON — completed both games through a translation layer. The 3DS gives back: no gl4es/driver overhead, ¼ the pixels (less culling/vertex work per frame at the same scene), the transferable half of notaz's patch (float BSP, PCS convention, 16-bit indices), and a native backend. It loses: the NEON half of notaz's patch (BSP sphere-test vectorisation, texcoord loop) and per-core IPC. Net: the audit's "MARGINAL, Phase-0-measurable" stands, and this stream's decomposition says the kill-line test (sim+anim ≤ ~20 ms at real peak counts) is genuinely uncertain rather than pessimistic — the un-Neon-able functions are precisely the ones that run per-entity per-frame.
- **GPU/render:** precedent says the fight is dynamic lights + shadowmaps, at ¼ the precedent pixel count, with the engine's own off-switches for both. A citro3d backend that ships shadows-off/blob + dynamic-lights-as-config starts where every other port *ended up* after its users complained.
- **The fgsfdsfgs warning:** an unoptimised bring-up will look bad even if the hardware can do it — the Vita port is what "it builds and runs" looks like without a performance pass. Nate's Phase 0 gates exist to avoid mistaking that state for a verdict, in either direction.

---

## 7. Sources (primary first)

**Pandora / ptitSeb / notaz / gl4es**
- Package pages (porter text, full changelogs): https://repo.openpandora.org/?page=detail&app=serioussam1_ptitseb · https://repo.openpandora.org/?page=detail&app=serioussam2_ptitseb
- Release threads (40% speedup announcement, TSE qualification, completer reports): https://pyra-handheld.com/boards/threads/serious-sam-first-encounter.77225/ (+ /page-3) · https://www.pyra-handheld.com/boards/threads/serious-sam-the-second-encounter.77226/page-2 · Pyra retrospective: https://pyra-handheld.com/boards/posts/1696501/
- Source (read locally): https://github.com/ptitSeb/Serious-Engine — key files `Sources/Engine/Templates/BSP.cpp`, `Sources/Engine/Templates/BSP_internal.h`, `Sources/Engine/Models/RenderModel_View.cpp`, `Sources/Engine/World/WorldRayCasting.cpp`, `Sources/Engine/Base/Base.h`, `Sources/Engine/Brushes/Brush.h`; commits `4108f921` (notaz improvements), `79d8ee7b` (Pandora branch merge), `dce39158` (sin/cos), `360d19b0` (dithering)
- gl4es (performance model, depth-read limitation naming Serious Sam): https://ptitseb.github.io/gl4es/
- Pandora hardware: https://pandorawiki.org/index.php?title=User_manual · https://www.pandorawiki.org/index.php?title=DraStic_Compatibility_List

**Android**
- https://github.com/aarcangeli/Serious-Sam-Android (tree read locally; `Engine` links GLESv2/EGL/OpenSLES) · https://github.com/Skyrimus/Serious-Sam-Android (+ its CHANGELOG.md) · https://github.com/glKarin/com.n0n3m4.diii4a (Sam TFE/TSE, GLES 1.1, arm64/armv7-a) · TapTap review: https://www.taptap.io/tw/post/10422880

**fgsfdsfgs (Switch/Vita)**
- https://github.com/fgsfdsfgs/Serious-Engine (Switch glue read locally; branches master/psvita; releases nx1/psvita1/psvita2)
- GameBrew Vita (known issues, save times, psvita2 changelog): https://www.gamebrew.org/wiki/Serious_Engine_Vita · GameBrew Switch: https://www.gamebrew.org/index.php?title=Serious_Engine_Switch · Mirrors: https://psx-place.com/resources/serious-sam-tfe-vita-port-by-fgsfdsfgs.1630/ · https://store.brewology.com/vita/serious-sam-tfe/ · VitaDB: https://www.rinnegatamante.eu/vitadb/#/info/1344 (TFE), /info/1345 (TSE)

**Raspberry Pi / tx00100xt**
- https://github.com/tx00100xt/SeriousSamClassic (README RPi section, CMake flags and CI read locally) · Pi 3/4 binary notes: https://github.com/tx00100xt/SeriousSamAlphaRemake/releases/tag/v1.5.1 · Igalia Mesa trace benchmark (44 fps Pi 4 / 60 fps Pi 5 @ 720p): https://mairacanal.github.io/unleashing-power-enabling-super-pages-on-RPi/

**Other**
- PortMaster listing: https://unbaked.games/games/serious-sam-the-first-encounter/ · https://store.steampowered.com/curator/45354978/ · H700 32-bit note: https://github.com/logarythms/nextui-portmaster-h700/blob/HEAD/README.md
- AmigaOS 4: https://www.os4depot.net/?function=browse&cat=game/fps · https://www.generationamiga.com/2026/02/22/serious-sam-reborn-bringing-arena-fps-action-to-amigaos-4-and-amigaone/
- macOS ARM: https://applegamingwiki.com/wiki/Serious_Sam_Classic:_The_Second_Encounter · https://www.macsourceports.com/game/serioussamse/

---

## 8. Could not verify

1. **Any numeric frame rate for the Pandora, Vita, Switch, Android, PortMaster, Pyra, or AmigaOS ports.** None exists in any primary or forum source found. All "playable/ok/not very good" wording above is the strongest evidence that exists, and is quoted as such.
2. **The split of notaz's "up to 40%"** between NEON vectorisation (lost on ARM11) and the float-BSP / PCS-convention / 16-bit-index work (kept). No per-function profiling was ever published. This is the single most valuable missing number in the dossier.
3. **gl4es's overhead percentage** on Serious Sam or on SGX530 generally. ptitSeb documents gl4es's *techniques* (batching, state caching, VBO synthesis) and claims it can beat naive GLES conversions; no A/B number exists.
4. **Pandora shipped config contents** — ptitSeb preconfigured settings on first run (resolution presumably 800×480 native; shadow/detail levels unknown). The PND's config files are not documented in the repo, package page, or threads.
5. **Pandora battery life, load times, and per-model frame rates** (CC vs Rebirth vs Gigahertz beyond the porter's one-line summaries). Forum overclocking culture makes retrospective claims unusable.
6. **Vita rendering resolution and frame rate**; whether the Vita build uses compiler-generated NEON; Vita load times in seconds (only "long" / shadowmap-precache trade described).
7. **Switch homebrew rendering resolution and frame rate** (nx1 is the only release; no update since 2019-12-28).
8. **Android device-tier performance** for either line — no device matrix, no fps, for aarcangeli, Skyrimus, or the idTech4A++ Sam module. The TapTap review's device is unspecified.
9. **Raspberry Pi live-gameplay performance** on Pi 3/4 (the Igalia figure is a GPU trace replay without game logic; the Pi Labs TSE video's numbers could not be extracted). Pi 3 OOM note is the only memory data point.
10. **PortMaster per-device performance** for Sam on RK3326/H700-class hardware — catalogue presence verified, playability reports not found.
11. **Skyrimus local clone state** — the downloaded Skyrimus working tree was unpopulated at inspection time, so Skyrimus-specific code deltas vs aarcangeli (beyond README/changelog/release metadata) were not read at source level in this stream.
12. **AmigaOS 4 frame rates / settings** — release verified via OS4Depot; all performance characterisation is journalistic ("smoothly").
13. **Whether TSE's Pandora NEON build numbering** (NEON in Build 04, vs TFE's Build 05) reflects a different optimisation set — changelogs are identically worded; the trees are the same, so this is treated as release sequencing, but it was not diffed per-game.
