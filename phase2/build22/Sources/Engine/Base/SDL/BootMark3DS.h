/* SAM3DS Build 2 boot markers: one line per startup segment, appended
 * to sdmc:/sam3ds/boot.log, open-write-fflush-close per call so a hard
 * crash loses at most the in-flight marker. The LAST marker present
 * brackets the fault to the segment that follows it. */
#ifndef SAM3DS_BOOTMARK_H
#define SAM3DS_BOOTMARK_H
#ifdef PLATFORM_3DS
#include <stdio.h>
static inline void Sam3dsBootMark(const char *seg) {
  FILE *f = fopen("sdmc:/sam3ds/boot.log", "a");
  if (f == NULL) return;            /* absence of all markers is data too */
  fprintf(f, "MARK %s\n", seg);
  fflush(f);
  fclose(f);
}
#define SAM3DS_BOOTMARK(seg) Sam3dsBootMark(seg)
/* Build 4 death capture (patch 09): append one line to the engine log
 * (build22.log under the selected game's root -- Build 20 made the
 * path flavour-aware) with the boot markers' dependency-free
 * open-append-flush-close discipline, so an abort/assert/terminate
 * leaves its reason in the log instead of dying mute on the discarded
 * stderr. Implemented in SeriousSam/BootMark3DS.cpp. */
void Sam3dsDeathLog(const char *strLine);
/* Install the std::set_terminate hook (the __assert_func override is
 * a strong symbol and needs no install). Call once, early. */
void Sam3dsInstallDeathCapture(void);
#define SAM3DS_INSTALL_DEATH_CAPTURE() Sam3dsInstallDeathCapture()
#else
#define SAM3DS_BOOTMARK(seg) ((void)0)
#define SAM3DS_INSTALL_DEATH_CAPTURE() ((void)0)
#endif
#endif
