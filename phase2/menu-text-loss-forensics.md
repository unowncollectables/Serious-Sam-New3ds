# Serious Sam — Build 36 menu text-loss forensics

**Verdict: CONVICTED. The text was not corrupted, mis-coloured, or mis-bound. It was never uploaded.**
B36's M3 frontend pre-upload ran during `Init()`, *before* `StartNewMode()` created the CTR backend. The engine's `SetAsCurrent` treated the upload as done, freed the textures' only copy of their pixel data (stock engine behaviour for non-static textures), and the menu's later re-upload attempts passed a NULL source pointer, which the CTR backend correctly dropped. Every menu texture therefore stayed `bAllocated == FALSE` for the whole session, and the CTR draw path — by design — renders an unallocated texture as a flat quad of its vertex colour. Green menu items became green bars, the gold logo became a white/gold bar, the corner icons became white squares. That is Nate's photo, pixel for pixel.

Paper + log/source forensics only; no build was made. Evidence: `~/workspace/user/files/build36.log`, `build35.log`, `build36-witness.log`, the B36 Azahar gate log (`phase2/build36/gate-evidence/load-gate-engine-tfe.log`), B36 tree sources (`phase2/build36/Sources/`), citro3d source (`~/workspace/toolchain/src/citro3d/`), patch doc `phase2/patches/43-build36.md`, and Nate's B36 photo.

---

## 1. What the photo actually shows

The photo is the standard TFE main menu, drawn with **zero textures**:

| Photo element | What it is | Why it looks that way |
|---|---|---|
| White bar across the top | The SERIOUS SAM logo (two 256×64 halves) | Logo quads drawn untextured → flat vertex colour |
| Merged green stepped blob, centre-left | The seven menu items (SINGLE PLAYER / NETWORK / SPLIT SCREEN / DEMO / MODS / HIGH SCORES / OPTIONS / QUIT) | Each glyph is a quad; untextured, the glyph quads merge into solid green bars of the item colour |
| Two white squares, bottom corners | The corner gadget icons | Same: flat white quads |
| Dark green background | The `C_dGREEN` fill `DoGame` paints under the menu | Not a texture at all — renders correctly |
| Bottom screen: "SERIOUS SAM / IN MENU", legible | The port's own bottom-UI | **Positive control in the same photo.** The bottom UI draws from its own BAR font atlas (log: `BAR: font atlas ready (128x32, 45 glyphs)`), created inside canvas creation with the backend live. A separate path from the engine font textures — and it works. |

Reference: B35's Azahar gate menu screenshot (`phase2/build35/gate-load/evidence-20261207-064759/shot-3-menu.png`) shows the identical layout with glyphs legible. The B36 menu is the same menu with the texture layer missing.

## 2. The mechanism, link by link (all source-verified)

1. **M3's call site is before the display mode exists.** In `SeriousSam/SeriousSam.cpp` (`Init()`, ~lines 1024–1050) the M3 block — `Sam3DSMenuPreUpload()` (3 engine logos via `CTextureData::SetAsCurrent(0, TRUE)`), `Sam3DSMenuPreUpload()` in `SeriousSam/Menu.cpp:2385` (4 fonts via `fd_ptdTextureData`, pointer, 2 logo halves), `Sam3DSLcdPreUpload()` in `GameMP/Game.cpp:3017` (Background6, pointer, grid) — runs after `InitializeMenus()` and **before `StartNewMode(...)`** (~line 1080). The code comment claims "INSIDE the menu stage… while the load presentation owns the screen." As built, neither is true: there is no canvas, no context, no presentation yet.
2. **The log proves the ordering.** In `build36.log`, the entire M3 block (engine `TEXCHK at-upload` lines with real data pointers for LogoCT, GodGamesLogo, the four fonts, Pointer, both logo halves, Background6, Grid; then `M3 menu population pre-uploaded n=7` / `lcd population pre-uploaded n=3`) appears **before** `SAM3DS: GAT_NONE requested; upgrading to GAT_CTR` → `* START NEW DISPLAY MODE` → `* CTR context created` → `LOADTIMER stage=gfx-init`. The first real backend upload in the run is log line 257 (`F1 upload 64x64 lv4` — the ORIENT probe texture, after context creation). The next F1 uploads are at line 1459+, in the load phase. **The whole menu ran with zero backend uploads.**
3. **Under GAT_NONE the upload call is a silent no-op.** `gfxUploadTexture` (`Engine/Graphics/Gfx_wrapper.cpp:395`) dispatches on `gl_eCurrentAPI`; there is no NONE branch that reaches any backend, and the function-pointer table for NONE is the `none_*` stubs (`none_GenDelTexture` etc. in the same file). No CTR wrapper function was entered at M3 time — proven negatively by the log: no `F1 upload`, no `TEXCHK at-capture`, and no `upload dropped` lines anywhere near the M3 block. The upload "succeeded" from the engine's point of view because nothing reported failure.
4. **`SetAsCurrent` then destroys the only copy of the pixels.** `CTextureData::SetAsCurrent` (`Engine/Graphics/Texture.cpp:1363`), at the end of its `bNeedUpload` block, runs `td_tpLocal.Clear()` and — for any texture without `TEX_STATIC` — `FreeMemory(td_pulFrames); td_pulFrames = NULL;`, then returns believing the texture is on the GPU. `TEX_STATIC` is `(1UL<<5)` = 0x20 (`Engine/Graphics/Texture.h:33`). The M3 population's flags are 0x241 / 0x243 (fonts, Background6), 0x43 / 0xc1 (logos) — **none carries 0x20**. On a desktop GL build this free is safe because the upload was real. Here the upload went to a dispatcher with no backend behind it, so the free orphaned the textures permanently.
5. **The menu re-attempts the upload with NULL and is dropped.** In the menu, `SetAsCurrent` takes the upload branch again (`td_ulObject` was still NONE — the M3-time generate call also went to the stub), now against the live backend: `gfxGenerateTexture` creates the registry object, `gfxUploadTexture` passes `td_pulFrames == NULL`, and `UploadTexture_CTR` (`Engine/Graphics/Gfx_wrapper_CTR.cpp:2653`) drops it at its head guard. `build36.log` lines 352–416: **9 "upload dropped … bad source (data=0x0 …)" lines inside the menu window** — 256×256 ×5, 256×64 ×2 (logo halves), 32×32 ×1 (Pointer), 256×128 ×1 (Display3-narrow) — exactly the M3 population's size multiset, plus one more identical drop at line 1418 in a later phase. B35's log contains **zero** "upload dropped" lines in its entire run.
6. **Draws of an unallocated texture are flat colour by construction.** `CTR_EmitState` (`Gfx_wrapper_CTR.cpp`, ~line 984): `bTextured = GFX_abTexture[0] && ptx != NULL && ptx->bAllocated`. With `bAllocated == FALSE` the TEV is set to REPLACE on `GPU_PRIMARY_COLOR` — every glyph quad renders as a solid rectangle of its vertex colour. The B36 CLIPLOG (the port's own draw instrument) records it directly: tex=1 (ORIENT) `alloc=1`, but **tex=2, 4, 6, 8, 10, 12, 14, 16, 18 all `alloc=0` with `texon=1`**, at draw positions that map one-to-one onto the menu: tex2 fullscreen background quad, tex4/6 corner icons at (358,207)/(7,207), tex8/10 logo halves at (72,5)/(200,5), tex14 the item font stepping ~16 px per line down the screen, tex16 background at (−1,−1), tex18 bottom item at (20,204). B35's CLIPLOG for the same draws: **every one `alloc=1`**.
7. **The menu itself was alive.** `build36.log` line 345: `FRONTEND computer -1->0 mode=0 menuactive=1 menurendering=1 gameon=0`. The render path ran; the failure is entirely below it, in texture state.

## 3. Corroborating evidence

- **The source data was good.** Engine `TEXCHK at-upload` checksums are byte-identical between B35 and B36 for every font: Display3-narrow `9b3729e0`, Display3-normal `13dcf82b`, Display3-caps `ef7584ec`, Numbers3 `76e80350`. The engine handed correct pixels to the backend in both builds. (This also acquits I2/zlib independently of its full-corpus byte-identity gate.)
- **The backend never received the data, anywhere.** None of those checksums appears in any `TEXCHK at-capture` line in `build36.log`. The fonts/logos were never captured by the CTR backend in the entire 8m25s session.
- **B35 is the mirror image.** In `build35.log`, the frontend population uploads *inside* the menu stage (stage=menu at line 252; F1 uploads at lines 317–406: 256×256 ×5, 256×64 ×2, 32×32, 256×128 — the same size multiset), because B35 had no M3 and first touched each texture with the backend live and frames intact. Upload allocated; the subsequent stock frame-free was harmless.
- **The Azahar gate log contains the same conviction, unread.** `load-gate-engine-tfe.log`: 20 "upload dropped" lines, CLIPLOG `alloc=0` for the menu population, identical GAT_NONE ordering. The bug is deterministic and environment-independent — Azahar reproduces it exactly.
- Minor observation: only LogoCT + GodGamesLogo at-upload lines precede "M3 logos pre-uploaded"; LogoEAX prints none. Not load-bearing for the conviction; worth one line in any fix brief that touches the logo set.

## 4. Process finding (why the gate passed a broken menu)

B36's Azahar gate produced **no menu screenshot at all** — `phase2/build36/` contains only the C0 desk-test PNGs; `gate-evidence/` holds logs only. The gate's menu check was log-based (stage reached, M3 lines present, zero gx-budget resets), and patch 43's U1 entry nonetheless claims "Gate screenshot confirms the layout in-menu." No such screenshot exists in the tree. The gate verified that the load completed; it never looked at the menu. This is precisely the failure mode Nate's Dec 7 visual-gate rule (Azahar, real user path, captured frames inspected) now prohibits — and this bug is the demonstration case: **the log said the menu was fine while the menu was unreadable, in the emulator and on hardware identically.**

## 5. Acquittals (each source- or log-verified)

- **F1 (fused colour multiplies in `ctr_DrawElements`)** — read in source: the change is exactly four multiplies `sc.ub.*(1.0f/255.0f)` replacing divides, on `dv.cr/cg/cb/ca` only; numerically identical; UV staging untouched (texcoords copied from the texcoord array as before). Cannot remove glyphs.
- **M4 (upload booking removal)** — citro3d `texture.c:112`: for non-VRAM textures `C3D_TexLoadImage` is a plain `memcpy` into `tex->data` (Sam's textures are linear — `UploadTexture_CTR` inits with `C3D_TexInitWithParams(..., GPU_RGBA8, GPU_TEX_2D, false)`, onVram=false), and `C3D_TexFlush` (`texture.c:236`) is a `GSPGPU_FlushDataCache` over the whole texture. There is no async DMA for the removed booking to lose — and an upload that never ran cannot be lost by a missing force-cycle. B36's load-phase uploads (200 F1 uploads) went through the same path and worked.
- **M5 (first-bind backstop)** — gated on `CTR_bWorldClipArmed`, which arms at the first `RenderScene`; the frontend/menu population is exempt by construction and the menu precedes any scene. Log check: the first `M5 defer` line in `build36.log` is at line 3512, deep in the load phase, on world textures.
- **U1 (bottom-UI kit rebuild)** — bottom-screen only, and the bottom screen renders *correctly* in the photo (see §1, positive control).
- **I2 (zlib 1.3.1)** — identical at-upload checksums (§3) plus the full-corpus byte-identity gate.
- **Bind state / stale bind** — `CTR_EmitState` re-binds `apBoundTex[0]` via `C3D_TexBind` on every textured draw inside the frame; a stale bind cannot produce a session-long, population-wide `alloc=0`. (Citro3d's `C3D_TexBind` no-ops when the context lacks `C3DiF_Active`, which is consistent with M3-time backend calls being inert — but the per-draw bind is not the failure.)
- **C3 / colour sender work** — the photo's green cast on the logo blob is the *vertex colour showing through untextured*, not the C0 field-cycle transform; colour was never collected in this run (per the B36 verdict) and is a separate, still-open receipt.

## 6. Falsifiers for the fix build

Log falsifiers (necessary, not sufficient):

1. Menu-window CLIPLOG shows `alloc=1` for every frontend texture (the tex=2–18 population or its successors).
2. **Zero** "upload dropped" lines in the entire run.
3. F1 upload + `TEXCHK at-capture` lines for the font/logo dimensions (256×256, 256×128, 256×64, 32×32) appear **inside the menu window**, before the first menu draw that uses them — i.e., the B35 pattern.
4. Every engine `TEXCHK at-upload` checksum for the frontend set appears in a backend `TEXCHK at-capture` line. An at-upload with no at-capture partner is the signature of an upload into a dead dispatcher.

Visual falsifier (the gate, per Nate's rule — decisive):

5. The Azahar gate must capture and **inspect** the menu frame on the real user path (boot → selector → menu): item glyphs legible as text (SINGLE PLAYER / NETWORK / …), logo readable, corner icons textured. A gate that reports only counters, stage lines, or "menu reached" does not satisfy this — B36's gate is the counterexample. The same capture discipline extends to start-game → in-game rendering before any build is talked about as working.

## 7. Fix directions (for the sibling B37 lane — not built here)

- **Minimal correct fix:** move M3 to after `StartNewMode(...)` / CTR context creation (e.g., first menu frame, pre-present), so `SetAsCurrent`'s uploads reach a live backend. B35's lazy in-menu upload path is the known-good fallback and must remain reachable if the pre-upload is skipped.
- **Defence in depth (recommended):** make `SetAsCurrent`'s frame-free conditional on a confirmed backend upload (an at-capture receipt / `bAllocated` check), so a future early caller can never again orphan a texture's only pixel copy. This converts the whole class — any texture first touched before its backend exists — from silent permanent loss to a retryable miss.
- Whichever is chosen, falsifiers §6.1–6.5 are the acceptance test, with §6.5 (inspected menu frame) as the gate that cannot be waived.

## 8. Key source locations

- M3 call site: `phase2/build36/Sources/SeriousSam/SeriousSam.cpp` ~1024–1050 (before `StartNewMode` ~1080); `SeriousSam/Menu.cpp:2385` (`Sam3DSMenuPreUpload`); `GameMP/Game.cpp:3017` (`Sam3DSLcdPreUpload`).
- Frame-free: `phase2/build36/Sources/Engine/Graphics/Texture.cpp:1363` (`CTextureData::SetAsCurrent`, end of the `bNeedUpload` block); `TEX_STATIC` at `Engine/Graphics/Texture.h:33`.
- Dead dispatcher: `phase2/build36/Sources/Engine/Graphics/Gfx_wrapper.cpp:395` (`gfxUploadTexture`, no NONE→backend branch; `none_*` stub table in the same file).
- Drop guard / alloc branch / draw state: `phase2/build36/Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp` — `UploadTexture_CTR` :2653 (bad-source drop at its head, alloc branch ~2780), `CTR_EmitState` + `ctr_DrawElements` ~984–1210, `CTR_SetTexture` ~3219.
- citro3d: `~/workspace/toolchain/src/citro3d/source/texture.c` (`C3D_TexLoadImage` :112, `C3D_TexFlush` :236).
- Logs: `~/workspace/user/files/build36.log` (M3 block pre-context; drops at 352–416 + 1418; CLIPLOG alloc matrix; FRONTEND line 345), `build35.log` (alloc=1 matrix; in-menu F1 uploads at 317–406; zero drops), `phase2/build36/gate-evidence/load-gate-engine-tfe.log` (same signature in the gate).
