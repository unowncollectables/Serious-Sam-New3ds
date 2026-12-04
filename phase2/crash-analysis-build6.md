# Sam Build 6 analysis — why the live menu was invisible (Dec 3, 2026)

Build 6 verdict (hardware-verdict-build6.md): the menu is ALIVE — Nate
hears navigation beeps, input and audio work, canvas handles are real
(hwndMain=0x83076e0 = vp_hWnd) — but the screen is a fast green
flicker. The Build 6 log names both remaining defects, and both are
root-caused below from source + log. Build 7 (patch 13) fixes both.

## Defect 1 — textures never loaded, then never uploaded (two breaks)

### 1a. FRMS skip at load: every menu texture's frames are NULL

`CTextureData::Read_t` (Engine/Graphics/Texture.cpp) reads the FRMS
chunk only if there is a driver context:

    const BOOL bHasContext = (_pGfx->gl_ctRealTextureUnits>0);
    ...
    if( !(bHasContext || td_ulFlags&TEX_STATIC))
    { /* seek over frames -- skip them */ }

Boot order in `Init()` (SeriousSam/SeriousSam.cpp): `_pGame->LCDInit()`
(line 749) loads all LCD/menu backdrop textures and
`InitializeMenus()` (line 786) loads the rest — both BEFORE
`StartNewMode()` (line 799). Our CTR driver init is deferred past even
that, to the first viewport lock (GLF_INITONNEXTWINDOW), and
`gl_ctRealTextureUnits` stays 0 until `InitDriver_CTR` runs. So at load
time every non-TEX_STATIC texture had its frames skipped, leaving
`td_pulFrames == NULL` for the entire run. Nothing ever reloads them.

At draw time `SetAsCurrent` therefore calls
`gfxUploadTexture(td_pulFrames==NULL, ...)` and `UploadTexture_CTR`
drops it: the log's `upload dropped: bad source (data=0x0 256x256)`
lines (the clouds texture, drawn first by the LCD backdrop, is
256x256). Across the whole 3,410-line log there are ZERO successful
`F1 upload` lines — no texture was ever uploaded, so every draw went
untextured (vertex colour only): green-on-green.

Fix (patch 13): in Read_t's FRMS branch only, PLATFORM_3DS always
loads frames (`bLoadFrames = TRUE`). The context always exists by
first draw on this platform; the skip exists for headless loading,
which this port never does. The upload-at-load at the end of Read_t
stays gated on the real `bHasContext` — only the skip is disapplied.

### 1b. Probe binds unresolved: ctr_DeleteTexture broke the handle contract

`SetAsCurrent` generates TWO names per texture >16x16: the object and
a probe object. For TEX_CONSTANT textures it then deletes the probe:

    if( td_ulFlags&TEX_CONSTANT) gfxDeleteTexture(td_ulProbeObject);
    if( td_ulProbeObject==NONE)  bUseProbe = FALSE;
    ...
    if( td_ulProbeObject!=NONE) { gfxSetTexture( td_ulProbeObject, ...);
                                   gfxUploadTexture( ...probe... ); }

`ogl_DeleteTexture` resets the caller's handle to NONE after deleting;
the engine's `==NONE` tests depend on that contract. Our
`ctr_DeleteTexture` freed the registry entry but left the stale name
in the handle, so the probe bind ran against a freed entry:
`SAM3DS B6 bind unresolved tex name=2 (unit 0)` — and likewise 4, 6,
8, ... every even name (object=odd, probe=even, in lockstep pairs in
the log). All menu/LCD/font textures are Force()d TEX_CONSTANT
(Game.cpp LCDInit, Font.cpp), so every one of them hit this.

Fix (patch 13): `ctr_DeleteTexture` now mirrors `ogl_DeleteTexture` —
any nonzero handle passed in comes out NONE.

## Defect 2 — frame pairing: 3 citro3d frames per engine frame

Counts in the Build 6 log: 2,496 stale-frame lines vs endframes
reaching heartbeat 1200 — and between heartbeats 300 and 600 there
are EXACTLY 600 stale lines and nothing else: a deterministic 2
stale-ends per endframe, i.e. 3 CTR_BeginFrame calls per 1
CTR_EndFrame.

The capped F1 choreography shows where: within one DoGame,
`lock -> fill -> fillz -> menu-in -> STALE -> [menu draws] -> STALE
-> menu-out -> modeinfo -> console -> swap -> endframe`. The two
extra begins are inside DoMenu (SeriousSam/Menu.cpp:2556-2558 and
2792-2793):

    pdp->Unlock();
    CDrawPort dpMenu(pdp, TRUE);
    dpMenu.Lock();
    ...
    dpMenu.Unlock();
    pdp->Lock();

Each unlock drops the shared raster's lock count to 0 and each lock
raises it 0->1, and a 0->1 raster lock runs
`LockRaster -> SetCurrentViewport_CTR -> CTR_BeginFrame`. GL's lock
model is refcounted and has no frame concept, so this is free on
desktop. Our Build 5 self-heal treated the re-begin as an abandoned
frame and ended it on the spot — presenting each partial frame
immediately. Every engine frame therefore presented THREE times:
(green fill+fillz) / (menu draws) / (mode-info text) — the last being
the only one ended by SwapBuffers. At speed: fast green flicker with
the menu flashing through it, exactly Nate's report. (The stale
frames' gxsub was always 3 = begin-clear + Fill + FillZ of the next
frame's prologue — consistent.)

Fix (patch 13): `CTR_BeginFrame` is idempotent within an engine
frame. A re-begin while a frame is open re-asserts
`C3D_FrameDrawOn` and returns; the frame is ended only by
SwapBuffers -> CTR_EndFrame. Absorbed rebegins are counted and
reported in the 300-frame heartbeat (expect ~2 per endframe in the
menu). The Build 5 GX budget force-cycle remains as the queue safety
net for genuinely abandoned frames, and the svcBreak death capture is
unchanged. Marker caps raised per the Build 6 lesson (endframe prints
60 -> 120; texgen/bind caps 10 -> 40; upload-dropped cap 5 -> 20).

## Expected healthy Build 7 signature

- boot.log banner: "SAM3DS BUILD 7 (texture load fix + idempotent
  frame begin)"; engine log build7.log, first line "Serious Sam 3DS
  Build 7".
- `SAM3DS B7 canvas:` with two identical non-NULL handles.
- `SAM3DS B7 menus started (per-frame gate)` at boot.
- `SAM3DS F1 upload WxH lvN` lines during menu-in (uploads actually
  happening), ZERO `B7 upload dropped` and ZERO `B7 bind unresolved`.
- `SAM3DS B7 endframe N` lines; heartbeats `SAM3DS HB frame=300
  gxsub=~3 rebegins=~600`; ZERO stale-frame lines (the code path no
  longer exists).
- On screen: the main menu — backdrop, logo, legible text — stable,
  no flicker; D-pad navigation with beeps.
