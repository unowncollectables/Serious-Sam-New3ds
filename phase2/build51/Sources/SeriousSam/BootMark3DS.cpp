#include <Engine/Base/SDL/BootMark3DS.h>
#include <Engine/Base/Sam3DSBuild.h>   // SAM3DS B28: build-number source of truth
#ifdef PLATFORM_3DS
#include <3ds/svc.h>
#include <3ds/gpu/gpu.h>   // Build 18: gpuCmdBuf* globals for the BREAK line
// Build 5: gates the svcBreak logger -- set once the boot ctor has
// run (SD mounted, logging safe). A break before that must break
// immediately, without touching the filesystem.
static volatile int sam3ds_bBreakLogReady = 0;

__attribute__((constructor(101)))
static void Sam3dsBootMarkCtor(void) {
  // Build 5 banner: the first line of boot.log names the build (the
  // file is appended across runs, so the banner also separates runs).
  FILE *f = fopen("sdmc:/sam3ds/boot.log", "a");
  if (f != NULL) {
    fprintf(f, "SAM3DS BUILD %d (combined title: dual library sets + game selector + bounded level scan)\n",
            SAM3DS_BUILD_NUMBER);
    fflush(f);
    fclose(f);
  }
  SAM3DS_BOOTMARK("C0-ctor");
  sam3ds_bBreakLogReady = 1;
}

/* ---- Death capture (patch 09, extended in Build 5) ------------------
 * Build 3 died via svcBreak(USERBREAK_PANIC) with its reason printed
 * to a stderr this CIA discards (crash-analysis-build3.md). These
 * hooks write the reason into the engine log file BEFORE the stock
 * abort path runs, so a death can no longer be silent. The writer is
 * dependency-free (open-append-flush-close per line), exactly like
 * the boot markers, and safe to call from assert/terminate context.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exception>

void Sam3dsDeathLog(const char *strLine)
{
  // Build 20 (patch 27): the death log follows the selected game --
  // it names the CURRENT build's per-root engine log (buildNN.log
  // under sdmc:/sam3ds/ or sdmc:/sam3ds-tse/), so a TSE death is
  // captured in the TSE root where its session ran. Deaths before
  // the selector runs (flag still clear) land in the TFE root,
  // exactly as the single-game builds behaved.
  // SAM3DS B28 (patch 35): the name derives from SAM3DS_BUILD_NUMBER
  // (Sam3DSBuild.h), like the engine log's own name.
  extern int _sam3ds_iSecondEncounter;
  char strPath[64];
  snprintf(strPath, sizeof(strPath), "sdmc:/sam3ds%s/%s.log",
           _sam3ds_iSecondEncounter ? "-tse" : "", SAM3DS_BUILD_LOGNAME);
  FILE *f = fopen(strPath, "a");
  if (f == NULL) return;
  fputs(strLine, f);
  fflush(f);
  fclose(f);
}

/* Build 5: capture the svcBreak class. Builds 3 AND 4 were killed by
 * libctru's own panic guards calling svcBreak directly (gxCmdQueueAdd
 * gxqueue.c:66) -- a path that never passes through abort(),
 * __assert_func or std::terminate, so the patch-09 hooks were
 * structurally blind to it (crash-analysis-build4.md). The ssam link
 * carries -Wl,--wrap=svcBreak (Sources/CMakeLists.txt): every
 * reference to svcBreak in every object, libctru's included, lands
 * here first. Log the break type, then take the real break. */
extern "C" void __real_svcBreak(UserBreakType breakReason);
extern "C" void __wrap_svcBreak(UserBreakType breakReason)
{
  if (sam3ds_bBreakLogReady) {
    // Build 18 (patch 24, crash-analysis-build17.md section 9 item 3):
    // carry the three gpuCmdBuf* globals in the line. Build 17's dump
    // proved its break was a full command buffer only by elimination
    // (the exact offset was clobbered before the dump); with these in
    // the log line, any future GPUCMD guard death names its own fill
    // level. Buffer pointer printed as an address, never dereferenced.
    char strBuf[256];
    snprintf(strBuf, sizeof(strBuf),
             "SAM3DS BREAK type=%d (libctru svcBreak -- a panic guard fired) cmdbuf=%p off=%u size=%u\n",
             (int)breakReason, (void*)gpuCmdBuf,
             (unsigned)gpuCmdBufOffset, (unsigned)gpuCmdBufSize);
    Sam3dsDeathLog(strBuf);
  }
  __real_svcBreak(breakReason);
  // svcBreak(USERBREAK_PANIC) never returns; if a future break type
  // ever did, do not fall back into the code that asked to die.
  for (;;) { }
}

/* Strong override of newlib's __assert_func (a weak symbol there):
 * name the assertion in the engine log, then take the stock abort path.
 * Verified to win at link time via nm on the Build 4 ELF (see
 * phase2/work-log.md); the fallback would be -Wl,--wrap=__assert_func. */
extern "C" void __assert_func(const char *file, int line,
                              const char *func, const char *failedexpr)
{
  char strBuf[512];
  snprintf(strBuf, sizeof(strBuf), "SAM3DS ASSERT %s:%d %s: %s\n",
           file ? file : "?", line, func ? func : "?",
           failedexpr ? failedexpr : "?");
  Sam3dsDeathLog(strBuf);
  abort();
}

/* std::terminate hook: an uncaught exception (SE1 throws char* on
 * asset failures) lands here. Rethrow inside the handler to name a
 * char* throw specifically, then abort as terminate would. */
static void Sam3dsTerminateHandler(void)
{
  const char *strWhat = NULL;
  try {
    throw;
  } catch (char *strError) {
    strWhat = strError;
  } catch (...) {
  }
  char strBuf[512];
  if (strWhat != NULL) {
    snprintf(strBuf, sizeof(strBuf),
             "SAM3DS TERMINATE uncaught char*: %s\n", strWhat);
  } else {
    snprintf(strBuf, sizeof(strBuf),
             "SAM3DS TERMINATE (uncaught exception?)\n");
  }
  Sam3dsDeathLog(strBuf);
  abort();
}

void Sam3dsInstallDeathCapture(void)
{
  std::set_terminate(Sam3dsTerminateHandler);
}
#endif
