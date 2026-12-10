/* Sam3DSBuild.h -- SAM3DS Build 28 (patch 35): the build number's
 * SINGLE source of truth.
 *
 * Why this exists (hardware-verdict-build27.md section 1 + section 9
 * item 1): the log banner froze at "Build 22" (Console.cpp), the
 * boot banner at "BUILD 21" (BootMark3DS.cpp) and the log filename
 * was a per-build hand edit in SeriousSam.cpp, while the CIA version
 * was a fourth hand edit (-ver in the packaging script). Build 27's
 * hardware run arrived named build26.log and the verdict could not
 * formally attribute the binary from the log -- attribution rode on
 * a filename a human had remembered to bump.
 *
 * From Build 28 on, SAM3DS_BUILD_NUMBER below is the ONLY place the
 * number is written. Everything else derives from it:
 *   - the log header banner (Console.cpp): SAM3DS_BUILD_BANNER
 *   - the engine log filename (SeriousSam.cpp) and the death-log
 *     path (BootMark3DS.cpp): SAM3DS_BUILD_LOGNAME ("build28")
 *   - the boot banner (BootMark3DS.cpp): SAM3DS_BUILD_NUMBER
 *   - the CIA version: packaging/build-cia-buildNN.sh READS this
 *     define and computes makerom's -ver as 1024 + 16*N (the frozen
 *     1.N.0 packing), so the shipped CIA's TMD version and the log's
 *     self-stamp can never disagree.
 * Bump the number here, once, per build -- nowhere else. */
#ifndef SAM3DS_BUILD_H
#define SAM3DS_BUILD_H

#define SAM3DS_BUILD_NUMBER 51
#define SAM3DS_BUILD_REVISION 9

#define SAM3DS_STR_(x) #x
#define SAM3DS_STR(x) SAM3DS_STR_(x)
#define SAM3DS_BUILD_LOG_STEM "build" SAM3DS_STR(SAM3DS_BUILD_NUMBER) "-dotqa" SAM3DS_STR(SAM3DS_BUILD_REVISION)
#define SAM3DS_BUILD_LOGNAME (SAM3DS_BUILD_LOG_STEM)
#define SAM3DS_BUILD_BANNER \
  ("Serious Sam 3DS Build " SAM3DS_STR(SAM3DS_BUILD_NUMBER) " Dot QA" SAM3DS_STR(SAM3DS_BUILD_REVISION))

#endif
