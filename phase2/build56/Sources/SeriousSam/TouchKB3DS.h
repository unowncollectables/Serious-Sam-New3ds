/* TouchKB3DS.h -- SAM3DS TOUCHKB lane: bottom-screen touch
 * keyboard & mouse (testing utility). Design:
 * phase2/touch-controls-design.md.
 *
 * The overlay is the swapped state of the bottom-screen UI: the
 * STATUS surface carries a toggle tab at (222,213)-(310,237); a tap
 * swaps the whole bottom surface to the keyboard+mouse surface, and
 * the same tab (labelled STATUS) swaps back. TouchKB_Frame() is
 * called once per frame from SubMain (PLATFORM_3DS, before DoGame).
 */
#ifndef SAM3DS_TOUCHKB_H
#define SAM3DS_TOUCHKB_H

// per-frame entry: poll touch, inject events, draw the active
// bottom surface (STATUS or KB) through CTR_BottomUI*.
void TouchKB_Frame(void);

// toggle seam for the shared bottom-UI crew: the status surface
// draws the tab at the reserved rect and routes taps through these.
bool TouchKB_HitTestToggle( int iTouchX, int iTouchY);
void TouchKB_SetActive( bool bActive);
bool TouchKB_IsActive(void);
// the STATUS state's one live status line (also reused by the
// future shared status surface).
const char *TouchKB_StatusText(void);

#endif
