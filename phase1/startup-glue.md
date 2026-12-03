# Lane 2 — Startup / Runtime Glue Analysis (Build 1: boot to menu, GAT_NONE)

Scope: fgs tree at `repo/fgs-psvita/Sources` (paths below are relative to
`Sources/` unless prefixed `SDL:` = `tools/SDL2-src/`). All patches are in
`phase1/patches/`, guarded `#ifdef PLATFORM_3DS`, and **verified**: they apply
cleanly with both `patch -p1` and `git apply` against the pristine tree.
Apply order: 01 → 06 in filename order (all hunks are disjoint).

**Patch manifest**

| # | File(s) | What |
|---|---------|------|
| 01 | `Engine/Base/Unix/UnixFileSystem.cpp` | 3DS exe/user paths → SD layout (§4, §5) |
| 02 | `SeriousSam/SeriousSam.cpp` | 3DS defaults (GAT_NONE, 400×240), Init() chdir + log name, window-open for GAT_NONE, acceleration-check carve-out, GAT_NONE recovery row, joystick→menu-key path with 3DS button table (§1, §2, §7) |
| 03 | `SeriousSam/MainWindow.cpp` | No `SDL_WINDOW_OPENGL` on 3DS (§2) |
| 04 | `Engine/Graphics/GfxLibrary.cpp`, `SeriousSam/GLSettings.cpp` | `gl_gaAPI[-1]` write/read guards, `gl_pvpActive` under GAT_NONE (§2) |
| 05 | `Engine/Base/Console.cpp` | Build banner as log line 1 (§5) |
| 06 | `Engine/Base/SDL/SDLEvents.cpp` | Forward SDL joystick events to the message loop on 3DS (§7) |
| — | `patches/PersistentSymbols.build1.ini` | Data-side belt-and-braces (copy to `sdmc:/sam3ds/data/Scripts/PersistentSymbols.ini`) (§2, §3) |

---

## 1. main() flow

Entry is SDL2main's, not the engine's: `SDL:src/main/n3ds/SDL_n3ds_main.c:36-52`
wraps the engine `main` — `N3DS_Init()` does `osSetSpeedupEnable(true)` +
`romfsInit()`, then calls `SDL_main`, then `romfsExit()` on return. So the
process exits by **returning from main**; there is no `aptMainLoop` requirement
at top level (APT is polled inside SDL's event pump, §7).

Engine `main` (`SeriousSam/SeriousSam.cpp:1623-1643`, non-Win32 branch) only
concatenates argv into one command-line string, sets the file-static `argv0 =
argv[0]`, and calls `CommonMainline(NULL, NULL, cmdLine, 0)`
(`SeriousSam.cpp:1604-1618`), which wraps `SubMain` in the CTSTREAM
exception frame and afterwards runs `CheckModReload / CheckTeaser /
CheckBrowser` — all three are `STUBBED`/no-ops off Win32/Vita
(`SeriousSam.cpp:1480-1510` region; CheckModReload's non-Win32/non-Vita arm is
`STUBBED("reload ourself?")`), so a clean `_fnmModToLoad==""` exit just returns.

`SubMain` (`SeriousSam.cpp:1046-…`): `Init()` → main loop
`while(_bRunning && _fnmModToLoad=="")` { drain `PeekMessage` queue → 
`UpdateInputEnabledState()` → `UpdatePauseState()` → `DoGame()` →
`LimitFrameRate()` } → `_pInput->DisableInput()`, `_pGame->StopGame()`,
optional `QuitScreenLoop()`, `End()`, return TRUE.

`Init()` (`SeriousSam.cpp:552-780`), in order:

1. (Vita-only block; 3DS block added by patch 02 at the same spot.)
2. `SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO)` — `SeriousSam.cpp:575-577`;
   failure → `FatalError`. Then `atexit(atexit_sdlquit)` and a best-effort
   `SDL_Init(SDL_INIT_JOYSTICK)` (`:578`).
3. `ShowSplashScreen()` (`:593`) — non-Win32 version
   (`SeriousSam/SplashScreen.cpp:139-…`) does `SDL_LoadBMP("splash.bmp")`
   relative to cwd and **returns silently if missing** — harmless.
4. `DetermineDesktopWidth()` (`:596`; `Engine/Graphics/SDL/SDLAdapter.cpp:12`)
   — `SDL_GetDesktopDisplayMode(0)`; n3ds reports 400×240, only stored in
   `_pixDesktopWidth`. Harmless.
5. `MainWindow_Init()` (`:599`) — `STUBBED` off Win32 (`MainWindow.cpp:145-…`).
   `OpenMainWindowInvisible()` (`:600`) — also `STUBBED` off Win32
   (`MainWindow.cpp:317-…`), so **`_hwndMain` stays NULL until StartNewMode**.
   Consequences: `UpdateInputEnabledState()` early-outs while NULL
   (`SeriousSam.cpp:262`), and FatalError's `SDL_DestroyWindow(_hwndMain)`
   is a safe NULL call.
6. `ParseCommandLine(strCmdLine)` (`:603`).
7. `SE_InitEngine(argv0, sam_strGameName)` (`:606`) — §4/§5 for paths/log.
   Inside (`Engine/Engine.cpp:530-754`): filesystem instance → console+log
   open (`:568`) → stocks → `CShell` → **`CTimer` (`:592`), `CGfxLibrary`,
   `CSoundLibrary`, `CInput`, `CNetworkLibrary` constructed in that order**
   → `InitStreams()` (`:695`, mounts the .gro files, §4) →
   `_pInput->Initialize()` (`:725`) → `_pGfx->Init()` (`:727`) →
   `_pSound->Init()` (`:728`, format stays `SF_NONE` here,
   `Engine/Sound/SoundLibrary.cpp:1064`) → `_pNetwork->Init()` + mandatory
   `Classes\Player.ecl` obtain, **FatalError if missing** (`Engine.cpp:743-750`).
8. `SE_LoadDefaultFonts()` (`:609`) — loads `Fonts\Display3-narrow.fnt` +
   `Fonts\Console1.fnt`; **any failure → FatalError** (`Engine.cpp:813-831`).
9. `DirectoryLockOn()` (`:614`) — creates `_fnmUserDir+"SeriousSam.loc"`,
   FatalError if it can't (`SeriousSam.cpp:236-252`).
10. Translation tables (`:617-624`) — missing dir is non-fatal
    (`AddTranslationTablesDir_t` just lists what exists,
    `Engine/Base/Translation.cpp:183-191`; the Init catch would only fire on a
    corrupt table).
11. Shell symbols declared (`:627-666`), incl. `sam_iGfxAPI` as **persistent**
    (`:635`) — this is what makes the data-side override in
    `PersistentSymbols.build1.ini` work.
12. `InitializeGame()` (`:668`) → `CGame::Initialize("Data\SeriousSam.gms")`.
    The .gms is only stored as the settings save-name
    (`GameMP/WEDInterface.cpp:26-28`); a failed settings load is caught →
    "Cannot load game settings… Using defaults" (`GameMP/Game.cpp:1087-1089`).
    It also `include`s `Scripts\PersistentSymbols.ini` (`GameMP/Game.cpp:42,
    1054`) and `Scripts\Game_startup.ini` (`:43, 1057`) — a missing include is
    a shell `ErrorF` log line only, **not** fatal
    (`Engine/Base/Scanner.l:95-102`).
13. Sound format actually applied: `_pSound->SetFormat(snd_iFormat)` (`:682`),
    `snd_iFormat` default 3 = `SF_44100_16` (`SoundLibrary.cpp:82`,
    `SoundLibrary.h:61-65`). See §6.
14. Logo textures (`:695-697`, failures caught → pointer NULL), version vars,
    `InitializeMenus()` (`:705`, §3), `InitGLSettings()` (`:714`),
    `LoadLevelsList()`/`LoadDemosList()` (`:717-718`).
15. **`StartNewMode((GfxAPIType)sam_iGfxAPI, …)` (`:721`)** — §2.
16. `HideSplashScreen()` (`:730`); then command-line join/world handling, else
    `StartNextDemo()` (`:776`) — §3's autoplay caveat.

`FatalError` (`Engine/Base/ErrorReporting.cpp:40-92`): re-entrancy-guarded →
`CDS_ResetMode()` → destroys the SDL window → prints to console and
**`_pConsole->CloseLog()` (log is complete on disk)** → non-Win32:
`SDL_ShowSimpleMessageBox(...)` — the n3ds video device has **no
ShowMessageBox implementation** (`SDL:src/video/n3ds/SDL_n3dsvideo.c:124`,
bootstrap comment), SDL returns an error immediately, no hang → `SDL_Quit()`
→ `exit(EXIT_FAILURE)`. One caveat: a FatalError *before* the console exists
(e.g. the `SDL_Init` failure at `SeriousSam.cpp:576`) prints nowhere —
`CPrintF` no-ops while `_pConsole==NULL` (`Engine/Base/Console.cpp:262-266`).
Acceptable for Build 1; the log's first engine line ("--- Serious Engine
Startup ---", `Engine.cpp:598`) is the marker that SE_InitEngine was reached.

`End()` (`SeriousSam.cpp:782-…`): destroy canvas → close window → destroy
menus → game end → `DirectoryLockOff()` (unlinks the .loc) → `SE_EndEngine()`
→ `SDL_Quit()` (also registered via atexit, double-guarded).

**Timer**: `CTimer` on ARM/UNIX uses `gettimeofday` — `ReadTSC` selects
`USE_GETTIMEOFDAY` for `PLATFORM_UNIX && !x86` (`Engine/Base/Timer.cpp:32-37,
50-62`), frequency pinned to 1 MHz (`Timer.cpp:~365`). No SERIOUS_MHZ /
/proc/cpuinfo path is taken (that's the fallback `#else` branch only). If the
build is *not* `SINGLE_THREADED` (CMake option `USE_SINGLE_THREAD`,
`Sources/CMakeLists.txt:344-347`, default OFF), the timer also starts an
`SDL_AddTimer` thread (`Timer.cpp:439-447`) — SDL n3ds timers are thread-based
and work; either configuration ticks. `LimitFrameRate`
(`SeriousSam.cpp:295-…`) is *not* compiled out on 3DS (only
PANDORA/PYRA/PSVITA skip it) — it caps at `sam_iMaxFPSActive=500` via
`_pTimer->Sleep` = `SDL_Delay` (`Engine/Base/SDL/SDLTimer.cpp:14-17`).
Effectively no pacing; see §3.

## 2. Display mode — getting GAT_NONE selected and accepted

`GAT_NONE = -1`, `GAT_OGL = 0` (`Engine/Graphics/GfxLibrary.h:63-71`);
`GfxValidApi` already accepts GAT_NONE (`:74-80`). The GFX function-pointer
table has a complete null implementation: `GFX_SetFunctionPointers`'s else
branch assigns `none_void`/`none_*` stubs (`Engine/Graphics/Gfx_wrapper.cpp:
802-850`, stubs at `:142, 673-691`), and `CGfxLibrary`'s ctor already resets
pointers to GAT_NONE (`GfxLibrary.cpp:1069`).

**Selection.** `sam_iGfxAPI` defaults to 0 (OGL) at `SeriousSam.cpp:84` and is
a persistent shell symbol (`:635`), loaded from
`Scripts\PersistentSymbols.ini` during `InitializeGame()` — i.e. *before*
`StartNewMode` at `:721`. Two independent ways in, both shipped:
patch 02 changes the compiled default to `-1` (+ 400×240) under
`PLATFORM_3DS`; `PersistentSymbols.build1.ini` sets `sam_iGfxAPI = -1;` etc.
data-side. Use both (ini also covers a stale binary).

**The mode machinery itself is GAT_NONE-ready**: `StartDisplayMode`'s else
branch asserts `eAPI==GAT_NONE`, sets `gl_eCurrentAPI = GAT_NONE`, installs
the null pointers, returns TRUE (`GfxLibrary.cpp:1452-1472`);
`StopDisplayMode` likewise (`:1498-1517`); `SetCurrentViewport` returns TRUE
for GAT_NONE (`:1529`); `LockDrawPort`/`UnlockDrawPort`/`SwapBuffers` all
branch OGL/D3D-only and otherwise just do bookkeeping.

**Four traps, all patched:**

1. **Window never opened for GAT_NONE** (patch 02). `TryToSetDisplayMode`
   (`SeriousSam.cpp:1651-…`): fullscreen branch opens the window only
   `if (bSuccess && eGfxAPI==GAT_OGL)` (`:1681`), windowed branch likewise
   (`:1687`); the D3D arms are `SE1_D3D`-only. With GAT_NONE `_hwndMain`
   stays NULL into `_pGfx->CreateWindowCanvas(_hwndMain, …)` (`:1696`).
2. **`SDL_WINDOW_OPENGL` window** (patch 03). Even when opened,
   `OpenMainWindowFullScreen/Normal` (non-Win32 arms,
   `SeriousSam/MainWindow.cpp:263, 295`) pass `SDL_WINDOW_OPENGL`. SDL2's
   n3ds device registers **no `GL_CreateContext`**
   (`SDL:src/video/n3ds/SDL_n3dsvideo.c`, `N3DS_CreateDevice`), and
   `SDL_CreateWindow` refuses the flag when no GL context creator exists
   (`SDL:src/video/SDL_video.c`, `SDL_CreateWindow` graphics-flag check) →
   NULL → `FatalError("Cannot open main window!")`. Patch drops the flag on
   3DS. Once a real window exists, `CreateWindowCanvas`
   (`GfxLibrary.cpp:1608-1635`) is safe: its non-Win32 size query
   `SDL_GL_GetDrawableSize` falls back to `SDL_GetWindowSizeInPixels` when
   the driver has no `GL_GetDrawableSize` (`SDL:src/video/SDL_video.c:4180-
   4190`; n3ds sets none) — returns the requested 400×240.
   `CViewPort::OpenCanvas` off Win32 is just `vp_hWnd = vp_hWndParent`
   (`Engine/Graphics/ViewPort.cpp`, non-Win32 arm). ✔
3. **`IsCurrentModeAccelerated()` rejection** (patch 02).
   `TryToSetDisplayMode:1731`: `if (!bSuccess ||
   !_pGfx->IsCurrentModeAccelerated())` tears the fresh canvas down and
   returns FALSE. `IsCurrentModeAccelerated` is `gl_ulFlags &
   GLF_HASACCELERATION` (`GfxLibrary.h:96, 270`), a flag set *only* by the
   OGL/D3D driver inits (`Engine/Graphics/SDL/SDLOpenGL.cpp:134`,
   `Gfx_Direct3D.cpp:583`) — the GAT_NONE branch of `StartDisplayMode`
   never sets it, so **GAT_NONE always "fails" this check**. Patch carves
   out `eGfxAPI==GAT_NONE` on 3DS.
4. **OGL-only recovery list** (patch 02). On any failure `StartNewMode`
   (`SeriousSam.cpp:1782-1827`) resets to 640×480 fullscreen and walks
   `aDefaultModes` (`:1768-1779`) — every row is `GAT_OGL` (D3D rows are
   `SE1_D3D`-only) — then `FatalError("Cannot set display mode!… hardware
   acceleration…")`. Patch prepends a `{DD_DEFAULT, GAT_NONE, 0}` row on
   3DS so recovery lands back on the null backend instead of OpenGL.

**Two more GAT_NONE landmines on the same path** (patch 04):

5. `CGfxLibrary::SetDisplayMode` (`GfxLibrary.cpp:1340`) runs
   `gl_gaAPI[gl_eCurrentAPI].ga_iCurrentAdapter = iAdapter` *after*
   `StartDisplayMode` set `gl_eCurrentAPI = GAT_NONE = -1` →
   **`gl_gaAPI[-1]` out-of-bounds write** on the (default) fullscreen path.
   (`ResetDisplayMode:1357-1385`, the windowed path, assigns
   `gl_iCurrentAdapter = 0` directly and is safe.) Patch guards the write.
6. `ApplyGLSettings(FALSE)` at the end of every `StartNewMode`
   (`SeriousSam.cpp:1824`) reads `gl_gaAPI[gl_eCurrentAPI]`
   (`SeriousSam/GLSettings.cpp:122`) — same `[-1]` index, this time a read
   whose garbage vendor/renderer strings feed `GetGLSettings`. Patch
   no-ops it under GAT_NONE on 3DS.
   Also: `CGfxLibrary::SwapBuffers` (`GfxLibrary.cpp:1821-1825`) returns
   early forever under GAT_NONE because `gl_pvpActive` is only assigned by
   the OGL/D3D `SetCurrentViewport_*` (`SDL/SDLOpenGL.cpp:132`,
   `Gfx_Direct3D.cpp:458`), never by the GAT_NONE branch (`:1529`). Not a
   crash (release builds compile `ASSERTALWAYS` out,
   `Engine/Base/Assert.h:47-50`), but frame counter/shadow upkeep in
   SwapBuffers would never run; patch 04 sets `gl_pvpActive = pvp` in the
   NONE branch. The rest of SwapBuffers under NONE is safe: the OGL/D3D
   bodies are branch-guarded, and `gfxSetTextureFiltering/Biasing`
   (`Gfx_wrapper.cpp:247, 292`) only call through the (null) pointers.

After patches, the expected log sequence is: `* START NEW DISPLAY MODE ...`
→ `Starting display mode: 400x240xDefault (fullscreen)` → success (no
"does not support hardware acceleration", no recovery walk).

## 3. The menu under GAT_NONE

**Rendering is safely no-op.** Menu drawing goes through `CDrawPort`
(`DoMenu`, `SeriousSam/Menu.cpp:2554-…`; main loop calls it from `DoGame`,
`SeriousSam.cpp:857-…`) — `Fill`, `FillZBuffer`, `PutTexture`, `PutText` etc.
Every `CDrawPort` primitive sets state via the `gfx*` pointers (null stubs
under GAT_NONE) and then branches `if (eAPI==GAT_OGL) … #ifdef SE1_D3D …
#endif` with **no GAT_NONE work** (representative: `DrawPoint`,
`Engine/Graphics/DrawPort.cpp:444-487`). The menu backdrop is the game's LCD
helpers (`LCDPrepare/LCDRenderClouds1/LCDRenderGrid/LCDRenderClouds2`,
`Menu.cpp:2611-2617` → `GameMP/Game.cpp:2873-…` → `GameMP/LCDDrawing.cpp:49,
129, 156`), which draw textured quads through the same DrawPort path — also
no-ops. Text renders via `CFontData` glyph textures through `PutTexture` —
no-op. **Net effect: the menu loop runs at full logic speed and draws
nothing** (black/absent screen is expected for Build 1; judge by log +
input response, not pixels). `PrintDisplayModeInfo`
(`SeriousSam.cpp:~800`) only appends an API string for OGL/D3D — safe.

**Data the menu path actually loads (all hard requirements before the menu):**

| Load | Where | Failure mode |
|------|-------|--------------|
| `Fonts\Display3-narrow.fnt`, `Fonts\Console1.fnt` (+ their .tex) | `SE_LoadDefaultFonts`, Engine.cpp:813-831 | **FatalError** |
| `Classes\Player.ecl` | `SE_InitEngine`, Engine.cpp:743-750 | **FatalError** |
| `Fonts\Display3-{narrow,normal,caps}.fnt`, `Fonts\Title2.fnt` | `InitializeMenus`, Menu.cpp:2163-2166 | **FatalError** (catch → FatalError, :2192-2194) |
| `Sounds\Menu\Select.wav`, `Sounds\Menu\Press.wav` | Menu.cpp:2180-2182 | **FatalError** (same catch) |
| `Textures\General\Pointer.tex`, `Textures\Logo\sam_menulogo256{a,b}.tex` | Menu.cpp:2184-2190 | **FatalError** (same catch) |
| `Textures\Logo\{LogoCT,GodGamesLogo,LogoEAX}.tex` | Init, SeriousSam.cpp:695-697 | caught per-file → NULL, safe |
| `Data\Translations\*.txt` | Init, SeriousSam.cpp:617-624 | missing = untranslated strings only |
| Levels/demos lists | LevelInfo.cpp:104-134, 241-271 | missing = empty lists only |

**⚠ Data-supply blocker (not code): `builds/SE1_10b.gro` alone cannot reach
the menu.** Listing it (114 entries) shows it contains *only*
`Textures/` + `TexturesMP/` files — no Fonts, no Classes, no Sounds/Menu,
no Data. Boot with only SE1_10b.gro in `data/` dies at the
`Classes\Player.ecl` FatalError in `SE_InitEngine`, before fonts.
The full TSE gro set already staged at `~/workspace/user-data/sam-tse/`
covers every hard requirement — verified by listing `SE1_00.gro` (3,142
entries): `Fonts/Display3-*.fnt`, `Fonts/Console1.fnt`,
`Textures/Logo/sam_menulogo256{a,b}.tex`, `Sounds/Menu/Select.wav`,
`classes/Player.ecl`, `Data/Translations/*.txt`, `Controls/00-Default.ctl`
are all inside it; `Levels/LevelsMP/Intro.wld` is in `SE1_00_Levels.gro`.
**Build 1's SD data folder therefore needs Nate's TSE .gro set (SE1_00,
SE1_00_Levels, SE1_00_Music, SE1_00_Extra, 1_04_patch — plus SE1_10b),
not SE1_10b alone.** Loose `Scripts/Game_startup.ini` /
`Scripts/PersistentSymbols.ini` are *not* in any gro; both are non-fatal if
absent (Scanner.l include error), and patch-set's
`PersistentSymbols.build1.ini` supplies the latter.

**Autoplay caveat:** with no command line, `Init` ends in `StartNextDemo()`
(`SeriousSam.cpp:776`). `LoadDemosList` *always* puts the intro level at the
head of `_lhAutoDemos` (`LevelInfo.cpp:263-270`), and `sam_bAutoPlayDemos`
defaults TRUE (`SeriousSam.cpp:110`), so stock boot goes into the
**Intro flyover, not the menu** — a full world load through the null
backend (slow, and it exercises far more than the menu). The ini's
`sam_bAutoPlayDemos = 0;` makes `StartNextDemo` return immediately
(`SeriousSam.cpp:340-344`), after which the message loop's `bMenuForced`
condition (`_gmRunningGameMode==GM_NONE`, `SeriousSam.cpp:1194-…`) calls
`StartMenus()` on the first iteration. Keep the ini line.

**Loop pacing:** nothing in the menu loop blocks on vsync — `SwapBuffers`
under GAT_NONE never calls SDL at all (§2.6), and the only sleep is
`LimitFrameRate`'s 500 fps cap. `DoMenu`'s think-loop advances gadgets by
`TickQuantum` steps against `GetRealTimeTick()` (`Menu.cpp:2576-2586`), so
menu animation/selection logic runs on wall time regardless of frame rate.
The loop will spin hot (no presentation, no vsync) — expected for Build 1;
watch thermals on long menu idles, and use the log, not the screen, as the
"menu reached" signal: the first `StartMenus` has no CPrintF of its own, so
the practical markers are the display-mode success lines (§2) followed by
steady loop iterations with no FatalError; a menu keypress (§7) that
produces a `Sounds\Menu\…` load / gadget sound attempt in the log is the
positive input proof.

## 4. File system / game root

**How the root is found (stock):** `SE_InitEngine` →
`CFileSystem::GetInstance(argv0, gamename)` (`Engine.cpp:538`) →
`CUnixFileSystem` ctor ignores `argv0` entirely and sets
`exePath = SDL_GetBasePath()`, `userDir = SDL_GetPrefPath("Serious Engine",
gamename)` (`Engine/Base/Unix/UnixFileSystem.cpp:98-101`, non-Vita arm).
`AnalyzeApplicationPath` (`Engine.cpp:262-297`) strips the last **two** path
components off exePath → `_fnmApplicationPath`. Relative file access does
**not** use cwd: `CTFileName::SetAbsolutePath()` is an empty stub
(`Engine/Base/FileName.h:45`), and `ExpandFilePath` resolves everything
against `_fnmApplicationPath` (loose file first, then zip index)
(`Engine/Base/Stream.cpp:1537-1665`). Writes also go to
`_fnmApplicationPath` (`Stream.cpp:1666-1690`), except the log/lockfile,
which use `_fnmUserDir`.

**The 3DS problem, exactly as flagged:** SDL2 n3ds
`SDL_GetBasePath()` returns the constant `"romfs:/"`
(`SDL:src/filesystem/n3ds/SDL_sysfilesystem.c`, `SDL_GetBasePath`) — the
CIA's romfs, which contains no game data. Stock result: app path ≈
`romfs:/`, and `SDL_GetPrefPath` would put the user dir at
`sdmc:/3ds/<gamename>/` (`MakePrefPath`, same file) — wrong on both counts.

**.gro mounting:** `InitStreams()` (`Engine/Base/Stream.cpp:122-…`), called
from `SE_InitEngine` (`Engine.cpp:695`) *after* `_fnmApplicationPath` is
set: it scans **`_fnmApplicationPath` itself** for `*.gro`
(`Stream.cpp:186-195`, via `CUnixFileSystem::FindFiles` = `opendir/readdir`,
`UnixFileSystem.cpp:113-…`), `UNZIPAddArchive`s each, then the mod subdir
and CD path if set (both empty by default), then `UNZIPReadDirectoriesReverse_t`.
There is no recursion and no other search directory — **the .gro files must
sit directly in the engine root**.

**Cleanest 3DS arrangement (patch 01, mirrors the Vita precedent at
`UnixFileSystem.cpp:88-97`):**

```c
userDir = SDL_strdup("sdmc:/sam3ds/");
exePath = SDL_strdup("sdmc:/sam3ds/data/Bin/ssam");
```

The fake `Bin/ssam` tail is load-bearing: two-component stripping turns it
into `_fnmApplicationPath = "sdmc:/sam3ds/data/"` — exactly Build 0's data
folder, so the existing SD layout works unchanged, all .gro in `data/` are
mounted, and all engine writes (saves, `Scripts\PersistentSymbols.ini`
rewrite, `Temp\`, screenshots) land under `data/` on SD. `_fnmUserDir =
"sdmc:/sam3ds/"` puts the log and lockfile beside it (§5). Patch 02 also
`chdir("sdmc:/sam3ds/data")` at the top of `Init()` — pure insurance: the
only cwd-relative opens found are `SplashScreen`'s `SDL_LoadBMP("splash.bmp")`
(`SplashScreen.cpp:141`, fails soft) and nothing else on the boot path;
everything else goes through the stream layer. No wrapper main is needed —
SDL2main's wrapper (§1) is untouched, and `argv[0]` is unused by the Unix
filesystem (good: CIA launches give an unreliable argv).

One side effect to know: `LoadStringVar("DefaultMod.txt")` and the
`ModEXT.txt` probe (`Stream.cpp:141, 174`) resolve in the data root — the
fgs repo root ships a `ModEXT.txt`; if Nate's data folder inherits one, a
mod ext could silently activate. Keep `data/` to .gro files + `Scripts\`
only.

## 5. Logging → `sdmc:/sam3ds/build1.log`

**Stock routing:** `CPrintF` → `CConsole::PutString`
(`Engine/Base/Console.cpp:262-275, 190-…`). PutString writes to the console
log file with **`fprintf` + `fflush` per call** (`Console.cpp:201-204`) —
already crash-safe per segment; a hard crash loses at most the in-flight
line. It does **not** go to stdout/stderr on UNIX (stderr echo is
`#if PLATFORM_PSVITA`-only, `Console.cpp:216-218`; stdout only for the
dedicated server, `:210-213`) — on 3DS both would be /dev/null anyway, so
the file is the only channel, which is what we want.
The file is opened in `SE_InitEngine` as `_fnmUserDir + _strLogFile +
".log"` (`Engine.cpp:563-568`), where `_strLogFile` defaults to the exe
file name. `FatalError` closes it cleanly before exiting (§1).

**Minimal Build 1 routing (patches 01 + 02 + 05, no new code paths):**

- Patch 01 sets `_fnmUserDir = "sdmc:/sam3ds/"`.
- Patch 02 sets `_strLogFile = "build1"` in `Init()` before
  `SE_InitEngine` (`_strLogFile` is `ENGINE_API extern`,
  `Engine/Engine.h:170`; assigned only if empty-check passes — it starts
  empty, `Engine.cpp:56, 563`).
- Result: **`sdmc:/sam3ds/build1.log`**, matching Lane 3's layout.
- Patch 05 replaces the console's dummy first `"\n"` (`Console.cpp:97`)
  with `CPrintF("Serious Sam 3DS Build 1\n")` on 3DS — since `con_fLog` is
  already open at that point (`Console.cpp:90`), the banner is literally
  **line 1**, flushed immediately. (Without patch 05 the log's line 1 is
  blank and the first content is `--- Serious Engine Startup ---`.)

Pre-console output (SDL_Init failure) is unlogged — see §1 caveat.

## 6. Sound — risks only, no startup blocker

- `CSoundLibrary::Init()` only sets `SF_NONE` and loads decoder plugins
  (`SoundLibrary.cpp:1018-1064`). The real open happens at
  `SeriousSam.cpp:682` with `snd_iFormat=3` → 44.1 kHz / 16-bit / stereo
  (`SoundLibrary.cpp:82`, `SetWaveFormat` ~`:940`).
- The SDL path (`StartUp_SDLaudio`, `SoundLibrary.cpp:202-…`) calls
  `SDL_OpenAudioDevice(NULL, 0, &desired, &obtained, 0)` — **allowed-changes
  = 0**, so SDL must accept 44100/S16LSB/stereo exactly or fail. SDL n3ds
  audio (`SDL:src/audio/n3ds/SDL_n3dsaudio.c`) supports PCM16 (and PCM8),
  clamps channels to 2, and sets the NDSP rate from the spec
  (`N3DSAUDIO_OpenDevice:85-…`, format search `:306-332`) — 44.1 kHz S16
  stereo is inside its envelope.
- **Failure is non-fatal by design**: `SDL_OpenAudioDevice` failure prints
  the SDL error and returns FALSE (`SoundLibrary.cpp:251-255`), and
  `SetFormat_internal` then reverts to `SF_NONE` and continues
  (`:1004-1007`). Worst case on hardware: silent boot, log line
  `SDL_OpenAudioDevice() error: …`, menu still reached.
- Real risk to watch in the log, not a blocker: NDSP needs a dumped DSP
  firmware on the SD (`sdmc:/3ds/dspfirm.cdc`); without it `ndspInit()`
  fails with `RS_NOTFOUND/RM_DSP` and SDL returns the error above
  (`SDL_n3dsaudio.c:97-103`) — same silent-boot outcome. Build 0 already
  proved NDSP init on Nate's unit (phase0 hardware verdict), so this is a
  known-good on his card.
- Secondary: the engine's SDL audio callback + mixer timer handler run off
  `CTimer` handlers; under `SINGLE_THREADED` they are pumped from
  `DoGame` (`SeriousSam.cpp:859-861`), otherwise from the SDL timer thread.
  Either way, no menu-path dependency.

## 7. Input — menu navigation + exit

**How 3DS buttons actually arrive:** *not* as keyboard events. SDL n3ds's
`N3DS_PumpEvents` (`SDL:src/video/n3ds/SDL_n3dsevents.c`) only polls touch
and pushes `SDL_QUIT` when `aptMainLoop()` goes false (HOME-button exit —
this is the guaranteed exit path: it surfaces in the engine loop as
`WM_QUIT` (`SDLEvents.h:30`) → `_bRunning=FALSE, _bQuitScreen=FALSE`
(`SeriousSam.cpp:1152`) → clean `End()` → return from main). Buttons come
from the **joystick** driver (`SDL:src/joystick/n3ds/SDL_sysjoystick.c`):
raw button index = libctru HID bit position, confirmed against its own
gamepad mapping (`N3DS_JoystickGetGamepadMapping:194-…`): **0=A, 1=B,
2=SELECT, 3=START, 4=D-RIGHT, 5=D-LEFT, 6=D-UP, 7=D-DOWN, 8=R, 9=L, 10=X,
11=Y**; circle pad = axes 0/1, C-stick = axes 2/3. `SDL_Init(SDL_INIT_JOYSTICK)`
is already called (`SeriousSam.cpp:578`) and `CInput::Initialize` opens the
stick (`Engine/Base/Input.cpp:102-110` → `SDLInput.cpp:589-…`).

**The gap (patch 06 + patch 02):** the engine's joystick→menu plumbing is
Vita-only in three places — `SDLEvents.cpp:90-…` forwards
`SDL_JOYBUTTONDOWN/UP`/`SDL_JOYAXISMOTION` into `MSG` only under
`PLATFORM_PSVITA` (other platforms drop them in the switch's default arm),
and `SeriousSam.cpp`'s `JoyMenuEvent` translator + its `SubMain` call site
+ the quit-screen joy check are likewise Vita-guarded (`:424, :1065, :1399`). Patches widen all guards to `PLATFORM_PSVITA || PLATFORM_3DS` and
add a 3DS table to `JoyButtonToMenuKey` (the Vita table is sceCtrl
numbering — e.g. Vita START=11, DOWN=6 — and would be wrong on HID
numbering): **A→Return (confirm), B→Escape (back), START→Escape,
D-pad→arrows, SELECT→F1, L/R→F23/F24, X→Backspace.**

**Menu/exit flow once patched:** in the message loop, `JoyMenuEvent` runs
first (`SubMain`, `SeriousSam.cpp:1065-1068`); a translated `WM_KEYDOWN`
with `VK_ESCAPE` toggles the menu via the existing `bMenuToggle` logic,
arrows/Return reach `MenuOnKeyDown(msg.wParam)` through the
`bMenuActive && !_pInput->IsInputEnabled()` branch — and input *is*
disabled in menus by design (`UpdateInputEnabledState`,
`SeriousSam.cpp:257-…`: menu active ⇒ `DisableInput`), so menu keys flow.
**START-to-exit:** START→Escape opens the menu / backs to the root menu;
the root menu's EXIT gadget → confirm → `QuitGame` (`SeriousSam.cpp:199-203`)
sets `_bRunning=FALSE, _bQuitScreen=TRUE` → `QuitScreenLoop`, where *any*
button (patch widens its `WM_JOYBUTTONDOWN` check too) or the credits
volume decay ends it → `End()` → clean return. HOME at any point is the
other clean exit (SDL_QUIT, above, skips the quit screen).

**Flagged, not blocking for Build 1:**
- No mouse on 3DS menus: gadgets are keyboard-focus driven
  (`MenuOnKeyDown`), D-pad covers it; `MenuOnMouseMove` simply never fires.
  Touch arrives as SDL mouse events via `N3DS_PollTouch` — untested path,
  ignore for Build 1.
- `VK_` codes are SDL keycodes (`SDLEvents.h:69-…`), and `MenuOnKeyDown`
  compares against `VK_UP/VK_RETURN/…` = `SDLK_*` — the table's SDLK values
  are consistent with that. ✔
- Circle-pad menu navigation is *not* wired (axis events are forwarded by
  patch 06 but `JoyMenuEvent` only uses them for the in-game computer
  cursor). D-pad only — fine for Build 1.
- Don't open the Video options menu on hardware: `APIToSwitch(GAT_NONE)`
  hits its `default: ASSERT(FALSE)` arm (`Menu.cpp:1936-1945`) — harmless
  in release (asserts compiled out, returns 0=OGL in the trigger), but
  touching that trigger would call `StartNewMode(GAT_OGL)` and walk the
  (now GAT_NONE-first) recovery list back. Cosmetic risk only; out of
  scope for the boot-to-menu goal.

---

## Coordinator checklist (what "good" looks like on hardware)

1. Apply patches 01–06; drop `PersistentSymbols.build1.ini` at
   `sdmc:/sam3ds/data/Scripts/PersistentSymbols.ini`.
2. Data folder = Nate's TSE gro set (§3), not SE1_10b alone.
3. Expected `sdmc:/sam3ds/build1.log`: line 1 `Serious Sam 3DS Build 1` →
   `--- Serious Engine Startup ---` → `Assumed engine directory:
   sdmc:/sam3ds/data/` → `Loading group files...` listing the gro set →
   `* START NEW DISPLAY MODE ...` / `Starting display mode: 400x240...`
   with **no** "does not support hardware acceleration", **no** recovery
   walk, **no** FatalError. Screen stays dark (null backend) — that is
   success for Build 1.
4. Input proof: D-pad/A presses at the menu produce menu sound/load
   activity; START→(menu EXIT)→any button, or HOME, exits cleanly and the
   log ends through `End()` (lockfile removed: no "didn't shut down
   properly" warning on the next boot).
