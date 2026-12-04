/* GameSelect3DS.h -- SAM3DS Build 20 (patch 27): the combined title's
 * boot-time game selector (compilation-disc front-end).
 *
 * Sam3DS_RunGameSelect() runs inside Init() before SE_InitEngine:
 * it detects which game data sets are installed (main-archive
 * presence only -- it never parses game data, R-SCAN-3), shows the
 * selector UI when both are present, and returns the flavour to boot:
 *   0 = The First Encounter, 1 = The Second Encounter.
 * With exactly one set present it returns that set without any UI.
 * With neither present it shows the error state and exits the process
 * (there is no engine state to unwind yet at this point in Init()).
 * The choice is remembered in sdmc:/sam3ds/lastgame.ini and only sets
 * the next boot's default highlight.
 */
#ifndef SAM3DS_GAMESELECT_H
#define SAM3DS_GAMESELECT_H

int Sam3DS_RunGameSelect(void);

#endif
