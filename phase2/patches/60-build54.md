# Patch 60 — Serious Sam Build 54 (v1.54.0): pad menus, NETRICSA pad navigation, network sockets

Status: **source only, not compiled, not run in Azahar.** Written in a
cloud session. The 3DS toolchain now runs there (devkitARM image pulled
through a registry mirror), but the pinned upstream engine
(fgsfdsfgs/Serious-Engine at 9caba3c) is outside this session's
repository access, so the full overlay can't be built there. Azahar and
the game data aren't available in the cloud either. The one new
function with its own logic, `Sam3DSNetEnsureSockets`, was compiled on
its own with devkitARM against libctru (-Wall, clean). The rest is
checked by reading the code. Build and test it with the 1.54.0 card:
builds/test-card-build54.md.

Base: main at 3e45b42 (1.53.0, "Build 53 Dot QA0", PR #3). Every other
file rides unchanged from its newest overlay copy.

## Why

Nate, Dec 16: keep going past Build 53, in this order: 1) stutter and fps,
2) every menu navigable with the pad, NETRICSA included, 3) the
multiplayer path and TSE alongside TFE in the combined build. One build,
one test.

## 1) Stutter and fps

No change in this patch. The plan was to reproduce slow frames with the
B53 SPIKE lines in Azahar (boot, menu, Hatshepsut, play) and fix what they
show, including the water/fire texture cost that B53 now times (`fx=`).
That needs Azahar and the game data, which the cloud session doesn't have,
and the only hardware log since B53 (1.52.0, Dec 16) was menu only.
Effect textures re-render in upstream `CTextureData::SetAsCurrent` /
`TextureEffects.cpp`, which no overlay carries yet; changing them blind,
with no frame-time number before or after, would break the one-step-per-
build rule. B53's `fxlow.txt` switch and SPIKE `fx=` timing stay as they
are, so a single in-level 1.54.0 log answers whether effect textures
matter.

## 2) Pad menus

1. **SeriousSam/Menu.cpp — R applies.** The APPLY button of the advanced
   and game option lists (`mgVarApply`) has no up/down link from the list,
   so with the pad you could change those settings but never apply them.
   The Vita port maps its R trigger to "apply" in `CGameMenu::OnKeyDown`
   (`case VK_F24`); that case was `#ifdef PLATFORM_PSVITA`. It is now on
   for 3DS too, where R is already `SDLK_F24` in `JoyButtonToMenuKey`. It
   presses whichever apply button the current menu has (options, video,
   audio). Nothing else used F24 on 3DS.
2. **GameMP/Computer.cpp — NETRICSA pad navigation.** In NETRICSA the pad
   gives A = click at the circle-pad cursor, B/START = exit, D-pad up/down
   = scroll. D-pad left/right and L/R arrived as `VK_LEFT`/`VK_RIGHT` and
   `VK_F23`/`VK_F24` and `ComputerKeyDown` ignored them. On 3DS: D-pad
   left/right = previous/next message (the same as the `[`/`]` keys),
   L/R = previous/next category (wrapping, the same as pressing 1–5).
   Changing message or category with the pad no longer needs the cursor.
3. Both files gain a guarded fallback `#define VK_F23/VK_F24 SDLK_F23/F24`
   in case the SDL key shim doesn't define them for this platform.

## 3) Multiplayer and TSE

4. **Engine/Graphics/Gfx_CTR.cpp + SeriousSam/Menu.cpp — network sockets.**
   Until 1.52.0 the only `socInit` in the port lived in the witness's UDP
   client (`SAM3DS_WITNESS_NET`). The witness is compiled out now
   (CMakeLists: `SAM3DS_WITNESS=0`, `SAM3DS_WITNESS_NET=0`), so nothing
   started the 3DS socket service and every socket the NETWORK menus open
   (LAN browse, join, host) would fail. New `Sam3DSNetEnsureSockets()`
   starts soc:U once, on the first press of NETWORK in the main menu,
   never at boot, because heap is tight at the menu (about 1.9 MB free in
   the B52 log). It asks for a 512 KB context, falls back to 256 KB, logs
   `SAM3DS B54 NET socInit rc=... size=... up=...`, and registers
   `socExit` at exit. With the witness network client compiled in, it does
   nothing (that client stays the owner).
5. **TSE in the combined build: checked by reading, no change needed.**
   `GameSelect3DS.cpp` still detects `sdmc:/sam3ds/data/1_00c.gro` and
   `sdmc:/sam3ds-tse/data/SE1_00.gro` and shows the chooser when both
   exist. The B53 and B54 changes are game-neutral: the log goes to the
   chosen game's root; the `synclog.txt` and `fxlow.txt` switches sit in
   `sdmc:/sam3ds/` for both games on purpose (that folder always exists,
   the selector creates it); Menu.cpp and Computer.cpp are shared by TFE
   and TSE (GameMP serves both).

## Not done here

- Measured fps work (needs an in-level log or Azahar with game data).
- Proving multiplayer works end to end: that needs two consoles or a
  console plus a PC on the same network.
- The witness logger stays compiled out; no new on-screen text.
