/* TouchKB3DS.cpp -- SAM3DS TOUCHKB lane: bottom-screen touch
 * keyboard & mouse (testing utility). Design:
 * phase2/touch-controls-design.md.
 *
 * A port-layer overlay inside SubMain's loop. It owns the bottom
 * screen's interactive states: a STATUS surface (header + one live
 * status line + the toggle tab) and the KB surface it swaps to
 * (touchpad + latching mouse buttons + on-screen keyboard). It
 * never touches engine state directly: every key, click and cursor
 * move is a genuine SDL event pushed into the engine's one input
 * funnel (SDL_PushEvent / SDL_WarpMouseInWindow), so the B20
 * INPUT/STATE logging audits a rescue like any pad input. Every
 * injection is also logged here with a SAM3DS TOUCHKB prefix.
 *
 * Touch is read via hidTouchRead (libctru), the same direct read
 * the game selector uses; SDL's touch->mouse emulation is disabled
 * at init so this module is the single touch driver.
 */

#include "SeriousSam/StdH.h"
#include "TouchKB3DS.h"

#include "SDL.h"

#include <GameMP/Game.h>      // CGame, enum ConsoleState, CS_*
// (Menu.h -- GameMode, _gmRunningGameMode -- comes via StdH.h; it
// has no include guard and must not be included twice.)
#include "MainWindow.h"       // _hwndMain

#include <string.h>
#include <stdio.h>

// CTR bottom-UI primitives (Gfx_CTR.cpp) -- extern-declared here,
// the local-declaration pattern used across the port (Gfx_CTR.h
// pulls <3ds.h>, which this TU does not need).
extern void CTR_BottomUIBegin( void);
extern void CTR_BottomUIQuad( FLOAT fX0, FLOAT fY0, FLOAT fX1, FLOAT fY1,
                              FLOAT fR, FLOAT fG, FLOAT fB, FLOAT fA);
extern void CTR_BottomUIText( const char *strText, FLOAT fX, FLOAT fY, FLOAT fScale);
extern bool CTR_BottomUIEnd(unsigned *puPaintEpoch);
extern unsigned CTR_BottomPaintEpoch(void);
extern bool CTR_BottomRetainStatus(unsigned uEpoch);


// libctru touch read, declared locally (same reason as above).
struct TKTouchPos { unsigned short px; unsigned short py; };
extern "C" void hidTouchRead( TKTouchPos *pos);
// SAM3DS B40 (patch 47): pad scan for the SELECT toggle -- the
// same direct-read pattern GameSelect3DS and NetricsaHID3DS
// already use in this tree. KEY_SELECT is BIT(2) in libctru.
extern "C" unsigned int hidKeysHeld( void);   // SAM3DS B43: read-only; SDL owns hidScanInput
#define TK_KEY_SELECT (1u<<2)
// SAM3DS B41 (patch 48): witness stamps bracketing the SELECT
// arbitration block below (waypoints 38/39, Witness_CTR.h;
// extern-declared under this TU's local-declaration pattern).
// B40's arbitration left zero trace in the hardware log -- the
// verdict could not even prove the block had run. Now the block
// stamps its own span every frame it executes.
extern void Sam3DSWitnessStamp( INDEX iWaypoint);
#define TK_WP_ARB_IN  38
#define TK_WP_ARB_OUT 39

extern CGame *_pGame;
extern BOOL bMenuActive;
// Menu.cpp: set when the mouse was the last input used. Touch mouse
// activity IS mouse use -- the overlay sets it on warp/click so the
// menus show the cursor and take mouse focus; pad presses keep
// clearing it via the B20 fix-5 path in JoyMenuEvent.
extern BOOL _bMouseUsedLast;

/* ---- palette (the loading bar's, Gfx_CTR BUI) ----------------------- */
#define TK_COL_BORDER  0.35f, 0.45f, 0.65f
#define TK_COL_TRACK   0.07f, 0.09f, 0.14f
#define TK_COL_KEY     0.10f, 0.13f, 0.20f
#define TK_COL_ACCENT  0.30f, 0.55f, 1.00f

/* ---- geometry (design doc section 3) -------------------------------- */
#define TK_TAB_X0 222
#define TK_TAB_Y0 213
#define TK_TAB_X1 310
#define TK_TAB_Y1 237
#define TK_PAD_X0 4
#define TK_PAD_Y0 20
#define TK_PAD_X1 316
#define TK_PAD_Y1 84
#define TK_GAME_W 400
#define TK_GAME_H 240

/* ---- key table ------------------------------------------------------- */
#define TK_KIND_KEY   0
#define TK_KIND_SHIFT 1
#define TK_KIND_CTRL  2
#define TK_KIND_ALT   3

struct TKKeyDef {
  const char *strLabel;
  SDL_Keycode sym;
  char chN;          // TEXTINPUT char, unshifted (0 = none)
  char chS;          // TEXTINPUT char, shifted (0 = use chN)
  INDEX iWeight;
  INDEX iKind;
};
struct TKRowDef {
  FLOAT fY, fH, fMaxX;   // fMaxX: right layout limit (R5 stops for the tab)
  const TKKeyDef *pKeys;
  INDEX ctKeys;
};

static const TKKeyDef tk_aFRow[] = {
  { "F1", SDLK_F1, 0, 0, 26, 0 }, { "F2", SDLK_F2, 0, 0, 26, 0 },
  { "F3", SDLK_F3, 0, 0, 26, 0 }, { "F4", SDLK_F4, 0, 0, 26, 0 },
  { "F5", SDLK_F5, 0, 0, 26, 0 }, { "F6", SDLK_F6, 0, 0, 26, 0 },
  { "PGUP", SDLK_PAGEUP, 0, 0, 38, 0 }, { "PGDN", SDLK_PAGEDOWN, 0, 0, 38, 0 },
  { "HOME", SDLK_HOME, 0, 0, 34, 0 },   { "END", SDLK_END, 0, 0, 34, 0 },
};
static const TKKeyDef tk_aRow1[] = {
  { "ESC", SDLK_ESCAPE, 0, 0, 30, 0 }, { "~", SDLK_BACKQUOTE, '`', '~', 22, 0 },
  { "1", SDLK_1, '1', '!', 22, 0 }, { "2", SDLK_2, '2', '@', 22, 0 },
  { "3", SDLK_3, '3', '#', 22, 0 }, { "4", SDLK_4, '4', '$', 22, 0 },
  { "5", SDLK_5, '5', '%', 22, 0 }, { "6", SDLK_6, '6', '^', 22, 0 },
  { "7", SDLK_7, '7', '&', 22, 0 }, { "8", SDLK_8, '8', '*', 22, 0 },
  { "9", SDLK_9, '9', '(', 22, 0 }, { "0", SDLK_0, '0', ')', 22, 0 },
  { "BKSP", SDLK_BACKSPACE, 0, 0, 46, 0 },
};
static const TKKeyDef tk_aRow2[] = {
  { "TAB", SDLK_TAB, 0, 0, 30, 0 },
  { "Q", SDLK_q, 'q', 'Q', 24, 0 }, { "W", SDLK_w, 'w', 'W', 24, 0 },
  { "E", SDLK_e, 'e', 'E', 24, 0 }, { "R", SDLK_r, 'r', 'R', 24, 0 },
  { "T", SDLK_t, 't', 'T', 24, 0 }, { "Y", SDLK_y, 'y', 'Y', 24, 0 },
  { "U", SDLK_u, 'u', 'U', 24, 0 }, { "I", SDLK_i, 'i', 'I', 24, 0 },
  { "O", SDLK_o, 'o', 'O', 24, 0 }, { "P", SDLK_p, 'p', 'P', 24, 0 },
  { "DEL", SDLK_DELETE, 0, 0, 46, 0 },
};
static const TKKeyDef tk_aRow3[] = {
  { "A", SDLK_a, 'a', 'A', 25, 0 }, { "S", SDLK_s, 's', 'S', 25, 0 },
  { "D", SDLK_d, 'd', 'D', 25, 0 }, { "F", SDLK_f, 'f', 'F', 25, 0 },
  { "G", SDLK_g, 'g', 'G', 25, 0 }, { "H", SDLK_h, 'h', 'H', 25, 0 },
  { "J", SDLK_j, 'j', 'J', 25, 0 }, { "K", SDLK_k, 'k', 'K', 25, 0 },
  { "L", SDLK_l, 'l', 'L', 25, 0 }, { ";", SDLK_SEMICOLON, ';', ':', 25, 0 },
  { "ENTER", SDLK_RETURN, 0, 0, 66, 0 },
};
static const TKKeyDef tk_aRow4[] = {
  { "SHIFT", SDLK_LSHIFT, 0, 0, 38, TK_KIND_SHIFT },
  { "Z", SDLK_z, 'z', 'Z', 24, 0 }, { "X", SDLK_x, 'x', 'X', 24, 0 },
  { "C", SDLK_c, 'c', 'C', 24, 0 }, { "V", SDLK_v, 'v', 'V', 24, 0 },
  { "B", SDLK_b, 'b', 'B', 24, 0 }, { "N", SDLK_n, 'n', 'N', 24, 0 },
  { "M", SDLK_m, 'm', 'M', 24, 0 },
  { ",", SDLK_COMMA, ',', '<', 22, 0 }, { ".", SDLK_PERIOD, '.', '>', 22, 0 },
  { "/", SDLK_SLASH, '/', '?', 22, 0 },
  { "UP", SDLK_UP, 0, 0, 24, 0 }, { ">", SDLK_RIGHT, 0, 0, 24, 0 },
};
static const TKKeyDef tk_aRow5[] = {
  { "CTRL", SDLK_LCTRL, 0, 0, 36, TK_KIND_CTRL },
  { "ALT", SDLK_LALT, 0, 0, 36, TK_KIND_ALT },
  { "SPACE", SDLK_SPACE, ' ', ' ', 88, 0 },
  { "<", SDLK_LEFT, 0, 0, 26, 0 }, { "DN", SDLK_DOWN, 0, 0, 26, 0 },
};

static const TKRowDef tk_aRows[] = {
  { 113, 18, 320, tk_aFRow, ARRAYCOUNT(tk_aFRow) },
  { 133, 18, 320, tk_aRow1, ARRAYCOUNT(tk_aRow1) },
  { 153, 18, 320, tk_aRow2, ARRAYCOUNT(tk_aRow2) },
  { 173, 18, 320, tk_aRow3, ARRAYCOUNT(tk_aRow3) },
  { 193, 18, 320, tk_aRow4, ARRAYCOUNT(tk_aRow4) },
  { 213, 24, 214, tk_aRow5, ARRAYCOUNT(tk_aRow5) },
};
#define TK_CTROWS ARRAYCOUNT(tk_aRows)

/* computed key rectangles, built once */
struct TKKeyRect { FLOAT fX0, fY0, fX1, fY1; const TKKeyDef *pDef; };
#define TK_MAXKEYS 80
static TKKeyRect tk_aRects[TK_MAXKEYS];
static INDEX tk_ctRects = 0;

/* mouse-button row (y 89..110): LMB latch, RMB latch, wheel up/dn */
struct TKBtnRect { FLOAT fX0, fX1; const char *strLabel; INDEX iId; };
static const TKBtnRect tk_aBtns[] = {
  { 2,   106, "LMB",  0 },
  { 109, 213, "RMB",  1 },
  { 216, 266, "W-UP", 2 },
  { 269, 318, "W-DN", 3 },
};
#define TK_BTN_Y0 89
#define TK_BTN_Y1 110

/* ---- state ------------------------------------------------------------ */
static BOOL tk_bInit = FALSE;
static BOOL tk_bActive = FALSE;         // KB surface shown
static int  tk_iCurX = 200, tk_iCurY = 120;   // virtual cursor, game px
static BOOL tk_bShiftLatch = FALSE;     // one-shot
static BOOL tk_bCtrlHeld = FALSE;       // toggle
static BOOL tk_bAltHeld = FALSE;        // toggle
static BOOL tk_bBtnDown[2] = { FALSE, FALSE };  // latched LMB/RMB
static BOOL tk_bTouchWas = FALSE;       // touch was down last frame

/* SAM3DS B48 (patch 55, item 4): STYLUS AIM. Nate: "a way to aim with
 * a stylus, like a toggle to switch aiming styles". In game, with the
 * keyboard surface hidden, dragging on the bottom screen turns and
 * looks like a mouse; the C-stick keeps working alongside it. SELECT
 * (which has no game action since layout v47) toggles stylus aim in
 * game; outside the game it still toggles the keyboard. The drag is
 * accumulated here in screen pixels and consumed by
 * CControls::CreateAction (GameMP/Game.cpp), which turns it into
 * view rotation at sam3ds_fTouchAimSpeed degrees per pixel. */
BOOL  _sam3ds_bTouchAim = TRUE;
extern INDEX _sam3ds_iAimStyle;   // B49: SDLInput.cpp (0 sticks, 1 stylus right hand, 2 stylus left hand)
static const char *TK_AimStyleName(void)
{
  switch (_sam3ds_iAimStyle) {
  case 1:  return "AIM: STYLUS (R hand)";
  case 2:  return "AIM: STYLUS (L hand)";
  default: return "AIM: STICKS";
  }
}
// The SDL timer and render prescan can both create an action. Make
// the two axes a single transfer: either consumer gets the entire
// sample once, never a torn pair or a delta reset by the other reader.
namespace {
struct Sam3DSTouchAimMailbox {
  unsigned int state=0;
  static_assert(sizeof(state)==4 && __atomic_always_lock_free(4,0),
                "Need an indivisible non-blocking 32-bit input packet");
  static int Decode(unsigned int bits) {
    bits &= 0xffffu;
    return int(bits & 0x7fffu) - int(bits & 0x8000u);
  }
  static unsigned int Encode(int x,int y) {
    return (unsigned(x)&0xffffu)|((unsigned(y)&0xffffu)<<16);
  }
  static int Bound(int n) {
    return n < -32768 ? -32768 : n>32767 ? 32767 : n;
  }
  void Add(int x,int y) {
    unsigned int old=__atomic_load_n(&state,__ATOMIC_RELAXED);
    unsigned int packed;
    do {
      packed=Encode(Bound(Decode(old)+x),Bound(Decode(old>>16)+y));
    } while(!__atomic_compare_exchange_n(&state,&old,packed,true,
               __ATOMIC_RELAXED,__ATOMIC_RELAXED));
  }
  unsigned int Take() {
    return __atomic_exchange_n(&state,0u,__ATOMIC_RELAXED);
  }
};
Sam3DSTouchAimMailbox tk_aimMailbox;
}
void Sam3DSConsumeTouchAim(FLOAT &dx,FLOAT &dy)
{
  const unsigned int sample=tk_aimMailbox.Take();
  const int x=Sam3DSTouchAimMailbox::Decode(sample);
  const int y=Sam3DSTouchAimMailbox::Decode(sample>>16);
  dx=(FLOAT)x;dy=(FLOAT)y;
}
FLOAT sam3ds_fTouchAimSpeed = 0.35f;
static BOOL tk_bAimDrag = FALSE;
static int  tk_iAimLastX = 0, tk_iAimLastY = 0;
static INDEX tk_iTouchTarget = -1;      // what the current touch grabbed
static INDEX tk_iTouchFrames = 0;       // frames the current touch is old
static const TKKeyDef *tk_pKeyHeld = NULL;    // momentary key currently down
static INDEX tk_iKeyDownFrame = 0;      // frame counter when it went down
static ULONG tk_ulFrame = 0;
/* deferred key-ups (minimum-hold enforcement) */
struct TKPendingUp { SDL_Keycode sym; const char *strName; INDEX iFramesLeft; };
static TKPendingUp tk_aPending[8];
static INDEX tk_ctPending = 0;
/* pad double-tap click detection */
static ULONG tk_ulLastPadTapEnd = 0;
static BOOL  tk_bPadTapValid = FALSE;

#define TK_TARGET_NONE  -1
#define TK_TARGET_TAB   -2
#define TK_TARGET_PAD   -3
#define TK_TARGET_BTN0  -4   // -4-iId for the mouse-button row

static SDL_Window *TK_Window(void)
{
  return (SDL_Window *)_hwndMain;
}
static Uint32 TK_WindowID(void)
{
  SDL_Window *pw = TK_Window();
  return (pw != NULL) ? SDL_GetWindowID(pw) : 0;
}
static Uint16 TK_ModMask(void)
{
  Uint16 us = 0;
  if (tk_bShiftLatch) us |= KMOD_SHIFT;
  if (tk_bCtrlHeld)   us |= KMOD_CTRL;
  if (tk_bAltHeld)    us |= KMOD_ALT;
  return us;
}

/* ---- injection -------------------------------------------------------- */
static void TK_InjectKey( SDL_Keycode sym, BOOL bDown, const char *strName)
{
  SDL_Event ev;
  SDL_zero(ev);
  ev.type = bDown ? SDL_KEYDOWN : SDL_KEYUP;
  ev.key.windowID = TK_WindowID();
  ev.key.state = bDown ? SDL_PRESSED : SDL_RELEASED;
  ev.key.repeat = 0;
  ev.key.keysym.sym = sym;
  ev.key.keysym.scancode = SDL_GetScancodeFromKey(sym);
  ev.key.keysym.mod = TK_ModMask();
  SDL_PushEvent(&ev);
  CPrintF( "SAM3DS TOUCHKB key %s %s\n", strName, bDown ? "down" : "up");
}

static void TK_InjectText( char ch)
{
  SDL_Event ev;
  SDL_zero(ev);
  ev.type = SDL_TEXTINPUT;
  ev.text.windowID = TK_WindowID();
  ev.text.text[0] = ch;
  ev.text.text[1] = '\0';
  SDL_PushEvent(&ev);
}

static void TK_InjectButton( INDEX iBtn, BOOL bDown)   // 0 = left, 1 = right
{
  SDL_Event ev;
  SDL_zero(ev);
  ev.type = bDown ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
  ev.button.windowID = TK_WindowID();
  ev.button.which = 0;   // the standard mouse, not a touch synthesis
  ev.button.button = (iBtn == 0) ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
  ev.button.state = bDown ? SDL_PRESSED : SDL_RELEASED;
  ev.button.clicks = 1;
  ev.button.x = tk_iCurX;
  ev.button.y = tk_iCurY;
  SDL_PushEvent(&ev);
  _bMouseUsedLast = TRUE;
  CPrintF( "SAM3DS TOUCHKB button %s %s at %d %d\n",
           (iBtn == 0) ? "LEFT" : "RIGHT", bDown ? "down" : "up",
           tk_iCurX, tk_iCurY);
}

static void TK_InjectWheel( INDEX iDir)
{
  SDL_Event ev;
  SDL_zero(ev);
  ev.type = SDL_MOUSEWHEEL;
  ev.wheel.windowID = TK_WindowID();
  ev.wheel.which = 0;
  ev.wheel.x = 0;
  ev.wheel.y = (Sint32)iDir;
  ev.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
  SDL_PushEvent(&ev);
  CPrintF( "SAM3DS TOUCHKB wheel %+d\n", (int)iDir);
}

static void TK_WarpTo( int iGX, int iGY, BOOL bLog)
{
  if (iGX < 0) iGX = 0;
  if (iGX > TK_GAME_W - 1) iGX = TK_GAME_W - 1;
  if (iGY < 0) iGY = 0;
  if (iGY > TK_GAME_H - 1) iGY = TK_GAME_H - 1;
  tk_iCurX = iGX;
  tk_iCurY = iGY;
  SDL_WarpMouseInWindow( TK_Window(), iGX, iGY);
  _bMouseUsedLast = TRUE;
  if (bLog) {
    CPrintF( "SAM3DS TOUCHKB mouse warp %d %d\n", iGX, iGY);
  }
}

static void TK_WarpFromPad( int iTX, int iTY, BOOL bLog)
{
  const int iGX = (iTX - TK_PAD_X0) * TK_GAME_W / (TK_PAD_X1 - TK_PAD_X0);
  const int iGY = (iTY - TK_PAD_Y0) * TK_GAME_H / (TK_PAD_Y1 - TK_PAD_Y0);
  TK_WarpTo( iGX, iGY, bLog);
}

/* ---- key press/release semantics -------------------------------------- */
static void TK_KeyDown( const TKKeyDef *pKey)
{
  switch (pKey->iKind) {
  case TK_KIND_SHIFT:
    tk_bShiftLatch = !tk_bShiftLatch;
    TK_InjectKey( pKey->sym, tk_bShiftLatch, pKey->strLabel);
    return;
  case TK_KIND_CTRL:
    tk_bCtrlHeld = !tk_bCtrlHeld;
    TK_InjectKey( pKey->sym, tk_bCtrlHeld, pKey->strLabel);
    return;
  case TK_KIND_ALT:
    tk_bAltHeld = !tk_bAltHeld;
    TK_InjectKey( pKey->sym, tk_bAltHeld, pKey->strLabel);
    return;
  default:
    break;
  }
  tk_pKeyHeld = pKey;
  tk_iKeyDownFrame = (INDEX)tk_ulFrame;
  TK_InjectKey( pKey->sym, TRUE, pKey->strLabel);
  // character text, unless a control modifier is held
  if (pKey->chN != 0 && !tk_bCtrlHeld && !tk_bAltHeld) {
    const char ch = (tk_bShiftLatch && pKey->chS != 0) ? pKey->chS : pKey->chN;
    TK_InjectText(ch);
  }
  // one-shot shift releases right after the key it modified
  if (tk_bShiftLatch) {
    tk_bShiftLatch = FALSE;
    TK_InjectKey( SDLK_LSHIFT, FALSE, "SHIFT");
  }
}

static void TK_KeyUp( const TKKeyDef *pKey)
{
  // enforce a 3-frame minimum hold so a fast tap cannot fall
  // between two of the engine's input polls
  const INDEX iHeld = (INDEX)tk_ulFrame - tk_iKeyDownFrame;
  if (iHeld >= 3) {
    TK_InjectKey( pKey->sym, FALSE, pKey->strLabel);
  } else if (tk_ctPending < ARRAYCOUNT(tk_aPending)) {
    tk_aPending[tk_ctPending].sym = pKey->sym;
    tk_aPending[tk_ctPending].strName = pKey->strLabel;
    tk_aPending[tk_ctPending].iFramesLeft = 3 - iHeld;
    tk_ctPending++;
  } else {
    TK_InjectKey( pKey->sym, FALSE, pKey->strLabel);
  }
  tk_pKeyHeld = NULL;
}

/* ---- layout ----------------------------------------------------------- */
static void TK_BuildLayout(void)
{
  tk_ctRects = 0;
  for (INDEX iRow = 0; iRow < TK_CTROWS; iRow++) {
    const TKRowDef &row = tk_aRows[iRow];
    INDEX iTotalWeight = 0;
    for (INDEX i = 0; i < row.ctKeys; i++) iTotalWeight += row.pKeys[i].iWeight;
    const FLOAT fAvail = (row.fMaxX - 4) - 2.0f * (row.ctKeys - 1);
    FLOAT fX = 2.0f;
    for (INDEX i = 0; i < row.ctKeys; i++) {
      if (tk_ctRects >= TK_MAXKEYS) return;
      TKKeyRect &rc = tk_aRects[tk_ctRects++];
      const FLOAT fW = (i == row.ctKeys - 1)
        ? (row.fMaxX - 2.0f - fX)
        : fAvail * row.pKeys[i].iWeight / iTotalWeight;
      rc.fX0 = fX;         rc.fY0 = row.fY;
      rc.fX1 = fX + fW;    rc.fY1 = row.fY + row.fH;
      rc.pDef = &row.pKeys[i];
      fX += fW + 2.0f;
    }
  }
}

/* ---- drawing ------------------------------------------------------------ */
static FLOAT TK_TextWidth( const char *str, FLOAT fScale)
{
  const size_t len = strlen(str);
  if (len == 0) return 0;
  return (FLOAT)((len * 4 - 1)) * fScale;   // BUI advance 4*scale, last glyph 3*scale-1
}
static void TK_TextCentered( const char *str, FLOAT fX0, FLOAT fX1,
                             FLOAT fY0, FLOAT fY1, FLOAT fScale)
{
  const FLOAT fW = TK_TextWidth( str, fScale);
  const FLOAT fH = 5.0f * fScale;
  CTR_BottomUIText( str, fX0 + (fX1 - fX0 - fW) * 0.5f,
                    fY0 + (fY1 - fY0 - fH) * 0.5f, fScale);
}
static void TK_KeyQuad( FLOAT fX0, FLOAT fY0, FLOAT fX1, FLOAT fY1, BOOL bLit)
{
  CTR_BottomUIQuad( fX0, fY0, fX1, fY1, TK_COL_BORDER, 1);
  if (bLit) {
    CTR_BottomUIQuad( fX0 + 1, fY0 + 1, fX1 - 1, fY1 - 1, TK_COL_ACCENT, 1);
  } else {
    CTR_BottomUIQuad( fX0 + 1, fY0 + 1, fX1 - 1, fY1 - 1, TK_COL_KEY, 1);
  }
}
static void TK_DrawTabQuad(void)
{
  CTR_BottomUIQuad( TK_TAB_X0 - 1, TK_TAB_Y0 - 1, TK_TAB_X1 + 1, TK_TAB_Y1 + 1,
                    TK_COL_BORDER, 1);
  CTR_BottomUIQuad( TK_TAB_X0, TK_TAB_Y0, TK_TAB_X1, TK_TAB_Y1, TK_COL_ACCENT, 1);
}

extern void CTR_BottomUIUseSmooth(void);
extern FLOAT CTR_BottomUITextWidth(const char* text, FLOAT scale);
static void TK_SmoothCentered(const char* text,FLOAT x0,FLOAT x1,FLOAT y0,FLOAT y1,FLOAT scale)
{
  CTR_BottomUIText(text,x0+(x1-x0-CTR_BottomUITextWidth(text,scale))*0.5f,
                   y0+(y1-y0-5.0f*scale)*0.5f,scale);
}
static void TK_DrawAimStatus(void)
{
  CTR_BottomUIUseSmooth();
  const INDEX mode = _sam3ds_iAimStyle;
  const BOOL bStylus = _sam3ds_bTouchAim;
  // Static input briefing. No touch hitbox: SELECT is the hardware key;
  // in stylus modes the entire panel can still receive aim drags.
  CTR_BottomUIQuad( 0, 0, 320, 240, .10f, .075f, .055f, 1);
  CTR_BottomUIQuad( 12, 34, 308, 36, .77f, .43f, .15f, 1);
  CTR_BottomUIQuad( 12, 46, 308, 148, .165f, .12f, .085f, 1);
  CTR_BottomUIQuad( 12, 46, 15, 148, .77f, .43f, .15f, 1);
  CTR_BottomUIQuad( 12, 213, 308, 234, .28f, .185f, .105f, 1);
  CTR_BottomUIText( "SERIOUS SAM", 12, 11, 3.0f);
  CTR_BottomUIText( "CONTROLS", 244, 16, 2.0f);
  TK_SmoothCentered( mode==1 ? "RIGHT-HAND STYLUS" :
                   mode==2 ? "LEFT-HAND STYLUS" : "DUAL STICKS",
                   16, 308, 51, 80, 3.0f);
  TK_SmoothCentered( bStylus ? "DRAG TO AIM" : "C-STICK TO AIM",
                   16, 308, 86, 141, 3.0f);
  CTR_BottomUIText( mode==2 ? "C-STICK   MOVE" : "CIRCLE PAD   MOVE",
                    16, 160, 2.0f);
  CTR_BottomUIText( mode==1 ? "L FIRE   ZL JUMP" :
                    mode==2 ? "R FIRE   ZR JUMP" : "R FIRE   A JUMP",
                    16, 185, 2.0f);
  CTR_BottomUIText( "DEFAULTS", 244, 163, 2.0f);
  TK_SmoothCentered( "PRESS SELECT TO CHANGE AIM", 12, 308, 213, 234, 2.0f);
}

static void TK_DrawStatus(void)
{
  if (strcmp( TouchKB_StatusText(), "IN GAME") == 0) {
    TK_DrawAimStatus();
    return;
  }
  CTR_BottomUIQuad( 0, 0, 320, 240, TK_COL_TRACK, 1);
  TK_DrawTabQuad();
  CTR_BottomUIText( "SERIOUS SAM", 16, 48, 3.0f);
  CTR_BottomUIText( TouchKB_StatusText(), 16, 96, 2.0f);
  TK_TextCentered( "SEL:KB", TK_TAB_X0, TK_TAB_X1, TK_TAB_Y0, TK_TAB_Y1, 2.0f);
}

static BOOL TK_KeyLit( const TKKeyDef *pKey)
{
  if (pKey == tk_pKeyHeld) return TRUE;
  switch (pKey->iKind) {
  case TK_KIND_SHIFT: return tk_bShiftLatch;
  case TK_KIND_CTRL:  return tk_bCtrlHeld;
  case TK_KIND_ALT:   return tk_bAltHeld;
  default:            return FALSE;
  }
}

static void TK_DrawKB(void)
{
  // -- quads --
  CTR_BottomUIQuad( 0, 0, 320, 240, TK_COL_TRACK, 1);
  CTR_BottomUIQuad( 0, 0, 320, 16, TK_COL_BORDER, 1);                    // header
  CTR_BottomUIQuad( 2, 18, 318, 86, TK_COL_BORDER, 1);                   // pad frame
  CTR_BottomUIQuad( TK_PAD_X0, TK_PAD_Y0, TK_PAD_X1, TK_PAD_Y1,
                    TK_COL_KEY, 1);                                      // pad
  // cursor cross marker, at the pad position of the virtual cursor
  const FLOAT fMX = TK_PAD_X0 + (FLOAT)tk_iCurX * (TK_PAD_X1 - TK_PAD_X0) / TK_GAME_W;
  const FLOAT fMY = TK_PAD_Y0 + (FLOAT)tk_iCurY * (TK_PAD_Y1 - TK_PAD_Y0) / TK_GAME_H;
  CTR_BottomUIQuad( fMX - 4, fMY, fMX + 5, fMY + 1, TK_COL_ACCENT, 1);
  CTR_BottomUIQuad( fMX, fMY - 4, fMX + 1, fMY + 5, TK_COL_ACCENT, 1);
  // mouse-button row
  for (INDEX i = 0; i < ARRAYCOUNT(tk_aBtns); i++) {
    const BOOL bLit = (tk_aBtns[i].iId < 2) && tk_bBtnDown[tk_aBtns[i].iId];
    TK_KeyQuad( tk_aBtns[i].fX0, TK_BTN_Y0, tk_aBtns[i].fX1, TK_BTN_Y1, bLit);
  }
  // keyboard
  for (INDEX i = 0; i < tk_ctRects; i++) {
    TK_KeyQuad( tk_aRects[i].fX0, tk_aRects[i].fY0,
                tk_aRects[i].fX1, tk_aRects[i].fY1,
                TK_KeyLit( tk_aRects[i].pDef));
  }
  TK_DrawTabQuad();
  // -- text --
  CTR_BottomUIText( "TOUCH KB", 6, 3, 2.0f);
  char strCur[24];
  snprintf( strCur, sizeof(strCur), "CUR %03d %03d", tk_iCurX, tk_iCurY);
  CTR_BottomUIText( strCur, 314 - TK_TextWidth( strCur, 2.0f), 3, 2.0f);
  for (INDEX i = 0; i < ARRAYCOUNT(tk_aBtns); i++) {
    TK_TextCentered( tk_aBtns[i].strLabel, tk_aBtns[i].fX0, tk_aBtns[i].fX1,
                     TK_BTN_Y0, TK_BTN_Y1, 2.0f);
  }
  for (INDEX i = 0; i < tk_ctRects; i++) {
    TK_TextCentered( tk_aRects[i].pDef->strLabel,
                     tk_aRects[i].fX0, tk_aRects[i].fX1,
                     tk_aRects[i].fY0, tk_aRects[i].fY1, 2.0f);
  }
  TK_TextCentered( "SEL:BACK", TK_TAB_X0, TK_TAB_X1, TK_TAB_Y0, TK_TAB_Y1, 2.0f);
}

/* ---- public seam -------------------------------------------------------- */
bool TouchKB_HitTestToggle( int iTouchX, int iTouchY)
{
  /* SAM3DS B40 KEYS arbitration (patch 47; the JK M5B15 F3
   * pattern, carried in patch 46's register): the KB+MOUSE
   * pill is now a PURE INDICATOR with no touch hitbox -- a
   * bottom-screen touch target can never again sit on top of
   * something the user means to tap. SELECT toggles the
   * overlay in non-game states (see TouchKB_Frame). This seam
   * stays for API compatibility and always answers FALSE. */
  (void)iTouchX; (void)iTouchY;
  return false;
}

void TouchKB_SetActive( bool bActive)
{
  if (tk_bActive == (BOOL)bActive) return;
  tk_bActive = bActive;
  CPrintF( "SAM3DS TOUCHKB toggle %s\n", bActive ? "on" : "off");
  if (!bActive) {
    // leaving KB mode must never strand a held input
    if (tk_pKeyHeld != NULL) TK_KeyUp( tk_pKeyHeld);
    for (INDEX i = 0; i < 2; i++) {
      if (tk_bBtnDown[i]) {
        tk_bBtnDown[i] = FALSE;
        TK_InjectButton( i, FALSE);
      }
    }
    if (tk_bCtrlHeld) { tk_bCtrlHeld = FALSE; TK_InjectKey( SDLK_LCTRL, FALSE, "CTRL"); }
    if (tk_bAltHeld)  { tk_bAltHeld = FALSE;  TK_InjectKey( SDLK_LALT, FALSE, "ALT"); }
    if (tk_bShiftLatch) { tk_bShiftLatch = FALSE; TK_InjectKey( SDLK_LSHIFT, FALSE, "SHIFT"); }
  }
}

bool TouchKB_IsActive(void)
{
  return tk_bActive != FALSE;
}

const char *TouchKB_StatusText(void)
{
  if (_pGame != NULL) {
    if (_pGame->gm_csComputerState == CS_ON
        || _pGame->gm_csComputerState == CS_TURNINGON) {
      return "NETRICSA OPEN";
    }
    if (_pGame->gm_csConsoleState == CS_ON
        || _pGame->gm_csConsoleState == CS_TURNINGON) {
      return "CONSOLE OPEN";
    }
  }
  if (bMenuActive) return "IN MENU";
  if (_gmRunningGameMode != GM_NONE) return "IN GAME";
  return "MAIN MENU";
}

/* ---- touch handling ----------------------------------------------------- */
static INDEX TK_HitKey( int iTX, int iTY)
{
  for (INDEX i = 0; i < tk_ctRects; i++) {
    if (iTX >= tk_aRects[i].fX0 && iTX < tk_aRects[i].fX1
        && iTY >= tk_aRects[i].fY0 && iTY < tk_aRects[i].fY1) {
      return i;
    }
  }
  return -1;
}
static INDEX TK_HitBtn( int iTX, int iTY)
{
  if (iTY < TK_BTN_Y0 || iTY > TK_BTN_Y1) return -1;
  for (INDEX i = 0; i < ARRAYCOUNT(tk_aBtns); i++) {
    if (iTX >= tk_aBtns[i].fX0 && iTX <= tk_aBtns[i].fX1) return i;
  }
  return -1;
}
static BOOL TK_InPad( int iTX, int iTY)
{
  return iTX >= TK_PAD_X0 && iTX <= TK_PAD_X1
      && iTY >= TK_PAD_Y0 && iTY <= TK_PAD_Y1;
}

static void TK_TouchDown( int iTX, int iTY)
{
  // SAM3DS B40: no tab branch any more -- the pill has no
  // hitbox (see TouchKB_HitTestToggle); SELECT is the toggle.
  if (!tk_bActive) {
    tk_iTouchTarget = TK_TARGET_NONE;
    return;
  }
  if (TK_InPad( iTX, iTY)) {
    tk_iTouchTarget = TK_TARGET_PAD;
    TK_WarpFromPad( iTX, iTY, TRUE);
    return;
  }
  const INDEX iBtn = TK_HitBtn( iTX, iTY);
  if (iBtn >= 0) {
    tk_iTouchTarget = TK_TARGET_BTN0 - tk_aBtns[iBtn].iId;
    switch (tk_aBtns[iBtn].iId) {
    case 0:
    case 1: {
      const INDEX iB = tk_aBtns[iBtn].iId;
      tk_bBtnDown[iB] = !tk_bBtnDown[iB];
      TK_InjectButton( iB, tk_bBtnDown[iB]);
      break;
    }
    case 2: TK_InjectWheel( +1); break;
    case 3: TK_InjectWheel( -1); break;
    }
    return;
  }
  const INDEX iKey = TK_HitKey( iTX, iTY);
  if (iKey >= 0) {
    tk_iTouchTarget = iKey;
    TK_KeyDown( tk_aRects[iKey].pDef);
    return;
  }
  tk_iTouchTarget = TK_TARGET_NONE;
}

static void TK_TouchUp( void)
{
  if (tk_iTouchTarget == TK_TARGET_PAD) {
    // (no release warp: hidTouchRead reports 0,0 once the finger is
    // up, and the drag already warped on every held frame. The
    // final cursor position is the one from the last held frame.)
    CPrintF( "SAM3DS TOUCHKB mouse rest %d %d\n", tk_iCurX, tk_iCurY);
    // double-tap on the pad = a plain left click
    if (tk_iTouchFrames <= 6) {
      if (tk_bPadTapValid && (tk_ulFrame - tk_ulLastPadTapEnd) <= 24) {
        TK_InjectButton( 0, TRUE);
        TK_InjectButton( 0, FALSE);
        tk_bPadTapValid = FALSE;
      } else {
        tk_bPadTapValid = TRUE;
        tk_ulLastPadTapEnd = tk_ulFrame;
      }
    }
  } else if (tk_iTouchTarget >= 0 && tk_pKeyHeld != NULL) {
    TK_KeyUp( tk_pKeyHeld);
  }
  tk_iTouchTarget = TK_TARGET_NONE;
}

/* ---- per-frame entry ---------------------------------------------------- */
void TouchKB_Frame(void)
{
  if (!tk_bInit) {
    tk_bInit = TRUE;
    // SDL's touch->mouse synthesis (bottom-screen coordinates on the
    // game window) is superseded by this overlay; turn it off so the
    // overlay is the single touch driver.
    SDL_SetHint( SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_GetMouseState( &tk_iCurX, &tk_iCurY);
    TK_BuildLayout();
    CPrintF( "SAM3DS TOUCHKB init: touch keyboard/mouse overlay ready\n");
  }
  tk_ulFrame++;

  // deferred key-ups (minimum hold)
  for (INDEX i = 0; i < tk_ctPending; ) {
    if (--tk_aPending[i].iFramesLeft <= 0) {
      TK_InjectKey( tk_aPending[i].sym, FALSE, tk_aPending[i].strName);
      tk_aPending[i] = tk_aPending[--tk_ctPending];
    } else {
      i++;
    }
  }

  // SAM3DS B40 KEYS arbitration (patch 47): SELECT toggles the
  // overlay in NON-GAME states (menu / console / NETRICSA /
  // main menu) -- JK M5B15's proven pattern, replacing the
  // pill's touch hitbox. In game the button is left entirely
  // to the game.
  {
    Sam3DSWitnessStamp( TK_WP_ARB_IN);
    /* SAM3DS B43 (patch 50, item 6): NO hidScanInput here.
     * SDL's n3ds pump (N3DS_PumpEvents) is the owner of
     * hidScanInput, and its joystick driver turns hidKeysDown /
     * hidKeysUp -- edges since the PREVIOUS scan -- into button
     * events. A second scan here (B40) re-based those edges every
     * frame: a press or release landing between SDL's pump and
     * this line was consumed here and never reached SDL (lost
     * presses, stuck buttons). Edge-detect SELECT ourselves from
     * the held mask of SDL's latest scan instead. */
    static unsigned int ulHeldPrev = 0;
    const unsigned int ulHeld = hidKeysHeld();
    const unsigned int ulDown = ulHeld & ~ulHeldPrev;
    ulHeldPrev = ulHeld;
    if( (ulDown & TK_KEY_SELECT) != 0
        && strcmp( TouchKB_StatusText(), "IN GAME") != 0) {
      TouchKB_SetActive( !tk_bActive);
      CPrintF( "SAM3DS TOUCHKB SELECT toggle %s\n",
               tk_bActive ? "on" : "off");
    } else if( (ulDown & TK_KEY_SELECT) != 0) {
      // B48: in game, SELECT switches the aiming style
      _sam3ds_iAimStyle = (_sam3ds_iAimStyle+1)%3;
      _sam3ds_bTouchAim = (_sam3ds_iAimStyle!=0);
      (void)tk_aimMailbox.Take();
      CPrintF( "SAM3DS B49 AIMSTYLE %d %s\n", (int)_sam3ds_iAimStyle, TK_AimStyleName());
    }
    Sam3DSWitnessStamp( TK_WP_ARB_OUT);
  }

  // touch poll (single-touch panel: pressed iff px/py nonzero --
  // the same test SDL's n3ds driver uses)
  TKTouchPos touch;
  hidTouchRead( &touch);
  const BOOL bTouch = (touch.px != 0 || touch.py != 0);
  const BOOL bAimNow = _sam3ds_bTouchAim && !tk_bActive
                    && strcmp( TouchKB_StatusText(), "IN GAME") == 0;
  if (bAimNow) {
    // B48 stylus aim: frame-to-frame drag, ignoring the first touch
    // frame (no jump to where the stylus lands) and any single-frame
    // leap over 64 px (panel noise on lift-off).
    if (bTouch && tk_bAimDrag) {
      const int iDX = (int)touch.px - tk_iAimLastX;
      const int iDY = (int)touch.py - tk_iAimLastY;
      if (iDX > -64 && iDX < 64 && iDY > -64 && iDY < 64) {
        if(iDX || iDY) {
          tk_aimMailbox.Add(iDX,iDY);
        }
      }
    }
    tk_bAimDrag = bTouch;
    tk_iAimLastX = touch.px; tk_iAimLastY = touch.py;
    if (!bTouch && tk_bTouchWas) TK_TouchUp();
  } else if (tk_bAimDrag) {
    tk_bAimDrag = FALSE;
    (void)tk_aimMailbox.Take();
  } else if (bTouch && !tk_bTouchWas) {
    tk_iTouchFrames = 0;
    TK_TouchDown( touch.px, touch.py);
  } else if (bTouch && tk_bTouchWas) {
    tk_iTouchFrames++;
    if (tk_iTouchTarget == TK_TARGET_PAD) {
      TK_WarpFromPad( touch.px, touch.py, FALSE);
    }
  } else if (!bTouch && tk_bTouchWas) {
    TK_TouchUp();
  }
  tk_bTouchWas = bTouch;

  // Input above is independent of drawing. Only the static in-game
  // status panel can be retained: menus and the keyboard still draw
  // every frame. Repaint on controls/target/resume changes and at least
  // once every 30 main-loop passes as a conservative display refresh.
  static unsigned uLastEpoch = 0;
  static ULONG ulLastPaintFrame = 0;
  static INDEX iLastAim = -1;
  static BOOL bLastTouchAim = FALSE;
  const bool bStatusOnly = !tk_bActive && strcmp(TouchKB_StatusText(), "IN GAME")==0;
  if( !bStatusOnly) iLastAim = -1;
  const unsigned uEpoch = CTR_BottomPaintEpoch();
  if( bStatusOnly && uEpoch==uLastEpoch && iLastAim==_sam3ds_iAimStyle
      && bLastTouchAim==_sam3ds_bTouchAim && tk_ulFrame-ulLastPaintFrame<30
      && CTR_BottomRetainStatus(uEpoch)) return;

  CTR_BottomUIBegin();
  if (tk_bActive) {
    TK_DrawKB();
  } else {
    TK_DrawStatus();
  }
  unsigned uPaintEpoch=0;
  const bool bPainted=CTR_BottomUIEnd(&uPaintEpoch);
  if( bStatusOnly) {
    // Record the token of this real target mark, never a concurrent
    // restore notification nor an unsuccessful frame-open.
    if( bPainted) {
      uLastEpoch = uPaintEpoch;
      ulLastPaintFrame = tk_ulFrame;
      iLastAim = _sam3ds_iAimStyle;
      bLastTouchAim = _sam3ds_bTouchAim;
    } else {
      iLastAim = -1;
    }
  }
}
