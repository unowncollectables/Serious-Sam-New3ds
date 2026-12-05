/* SAM3DS Build 21 (patch 28) -- raw HID snapshot for the NETRICSA
 * polled exit. This TU exists so that Computer.cpp never has to
 * include <3ds.h> (its PrintConsole typedef collides with the
 * PrintConsole() function declared by EntitiesMP Common headers
 * in engine TUs -- the LoadingHook.cpp constraint).
 *
 * Why raw HID: every pad path in this port funnels through
 * SDL_PollEvent -- the frontend message pump AND CInput's own
 * "polled" button buffer alike (SDL's n3ds joystick driver only
 * refreshes its state from HID when the event pump runs). Build
 * 20's trap proved that layer can go silently dead for a whole
 * session while the game renders on: Nate mashed the pad and zero
 * presses reached any engine layer. libctru's HID reads sit BELOW
 * SDL and cannot be starved by it: hidScanInput() is the same
 * call SDL's own pump makes, and hidKeysHeld() reads the shared
 * state it maintains. The computer's render path calls this once
 * per frame while NETRICSA is up and works from the snapshot.
 */

// Deliberately NOT StdAfx.h: only the base types are needed, and
// keeping the include chain this short is what keeps <3ds.h>
// collision-free here. (Types.h is not self-contained -- it uses
// size_t -- so the C headers come first.)
#include <stddef.h>
#include <string.h>
#include <Engine/Base/Types.h>

#ifdef PLATFORM_3DS

#include <3ds.h>

// Layout shared with Computer.cpp (declared there identically).
struct Sam3DSRawPad {
  ULONG ulHeld;      // libctru KEY_* bitmask of currently held buttons
  BOOL  bTouch;      // touchscreen currently touched
  INDEX iTouchX;     // touch position (320x240 bottom-screen pixels)
  INDEX iTouchY;
  INDEX iCircleX;    // circle pad deflection, roughly -156..+156
  INDEX iCircleY;
};

void Sam3DSReadRawPad(Sam3DSRawPad &pad)
{
  hidScanInput();
  pad.ulHeld = (ULONG)hidKeysHeld();
  touchPosition tp;
  hidTouchRead(&tp);
  pad.bTouch = (pad.ulHeld & KEY_TOUCH) != 0;
  pad.iTouchX = (INDEX)tp.px;
  pad.iTouchY = (INDEX)tp.py;
  circlePosition cp;
  hidCircleRead(&cp);
  pad.iCircleX = (INDEX)cp.dx;
  pad.iCircleY = (INDEX)cp.dy;
}

#endif // PLATFORM_3DS
