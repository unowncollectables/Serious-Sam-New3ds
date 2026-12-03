/*
 * Serious Sam 3DS — Build 0 (Phase 0 infrastructure / memory-mode probe)
 *
 * This is NOT the game. It is the platform skeleton the port will stand on:
 *   - SD logging in house style (build number in the run header, flush per
 *     line so a crash or forced power-off never loses the record)
 *   - the task6 memory-mode measurement set (APPMEMALLOC via RESLIMIT_COMMIT,
 *     heap sizes, linear free, largest-malloc probe)
 *   - the SD data-mount check: lists the .gro files in sdmc:/sam3ds/data/
 *     exactly the way the real port will mount user data
 *   - HOME suspend/resume survival markers (READY -> START), per the
 *     task6 two-minute hardware protocol
 *
 * Two CIAs are built from this one source: BUILD0-178 (SystemModeExt 178MB)
 * and MEMPROBE-A-124 (SystemModeExt 124MB, the control). The MEMMODE_TAG
 * define is set by the build script per variant.
 */
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <dirent.h>
#include <sys/stat.h>

#ifndef MEMMODE_TAG
#define MEMMODE_TAG "BUILD0-178"
#endif
#ifndef MEMMODE_RSF
#define MEMMODE_RSF "178MB"
#endif

#define BUILD_NUMBER 0
#define LOG_PATH "sdmc:/sam3ds/build0.log"
#define DATA_DIR "sdmc:/sam3ds/data"

/* Explicit heap overrides (task6 §5.1): same modest values in both variants
 * so the auto-split cannot confound the free-memory reading. */
u32 __ctru_heap_size = 16 * 1024 * 1024;
u32 __ctru_linear_heap_size = 8 * 1024 * 1024;

static FILE *g_log = NULL;
static u64 g_t0 = 0;

static void logline(const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  printf("%s\n", buf);
  if (g_log) {
    /* open/write/close per line: a hang loses nothing already written */
    FILE *f = fopen(LOG_PATH, "a");
    if (f) { fprintf(f, "%s\n", buf); fclose(f); }
  }
}

static u64 now_ms(void) { return osGetTime(); }

/* largest single malloc that succeeds, binary probe, capped */
static size_t malloc_probe(size_t cap) {
  size_t lo = 0, hi = cap;
  while (lo + (1 << 20) <= hi) {
    size_t mid = lo + (hi - lo) / 2;
    void *p = malloc(mid);
    if (p) { memset(p, 0xA5, 1); free(p); lo = mid; }
    else hi = mid - 1;
  }
  return lo;
}

static void scan_data_dir(void) {
  DIR *d = opendir(DATA_DIR);
  if (!d) {
    logline("DATA-DIR %s : NOT FOUND (create it and copy your .gro files there)", DATA_DIR);
    return;
  }
  logline("DATA-DIR %s : open", DATA_DIR);
  int ct = 0;
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    const char *n = e->d_name;
    size_t len = strlen(n);
    if (len > 4 && strcasecmp(n + len - 4, ".gro") == 0) {
      char path[512];
      snprintf(path, sizeof(path), "%s/%s", DATA_DIR, n);
      struct stat st;
      long long sz = (stat(path, &st) == 0) ? (long long)st.st_size : -1;
      logline("DATA-GRO %s %lld bytes%s", n, sz,
              strcmp(n, "SE1_10b.gro") == 0 ? "  <-- free scaffolding pack" : "");
      ct++;
    }
  }
  closedir(d);
  logline("DATA-GRO-COUNT %d", ct);
}

int main(int argc, char **argv) {
  (void)argc; (void)argv;
  g_t0 = now_ms();

  gfxInitDefault();
  consoleInit(GFX_TOP, NULL);
  printf("SERIOUS SAM 3DS - BUILD %d\n%s memory-mode probe\n", BUILD_NUMBER, MEMMODE_TAG);
  printf("log: sdmc:/sam3ds/build0.log\n\n");

  /* make sure the log folder exists */
  mkdir("sdmc:/sam3ds", 0777);
  mkdir(DATA_DIR, 0777);
  g_log = fopen(LOG_PATH, "a");
  if (g_log) fclose(g_log); /* existence check; logline reopens per line */
  g_log = (FILE *)1;         /* sentinel: logging enabled */

  logline("SAM3DS BUILD %d tag=%s rsf-SystemModeExt=%s", BUILD_NUMBER, MEMMODE_TAG, MEMMODE_RSF);

  bool isN3DS = false;
  APT_CheckNew3DS(&isN3DS);
  logline("MODEL new3ds=%d", isN3DS ? 1 : 0);

  /* memory mode verdict numbers (task6 §5.3) */
  Handle resLimit = 0;
  if (R_SUCCEEDED(svcGetResourceLimit(&resLimit, CUR_PROCESS_HANDLE))) {
    ResourceLimitType names[1] = { RESLIMIT_COMMIT };
    s64 lim[1] = {0}, cur[1] = {0};
    if (R_SUCCEEDED(svcGetResourceLimitLimitValues(lim, resLimit, names, 1)))
      logline("APPMEMALLOC limit (RESLIMIT_COMMIT) = %lld bytes (%.1f MiB)", lim[0], lim[0] / 1048576.0);
    if (R_SUCCEEDED(svcGetResourceLimitCurrentValues(cur, resLimit, names, 1)))
      logline("APPMEMALLOC current at start = %lld bytes (%.1f MiB)", cur[0], cur[0] / 1048576.0);
    svcCloseHandle(resLimit);
  } else {
    logline("APPMEMALLOC read FAILED");
  }
  logline("HEAP app=%u MiB linear=%u MiB (explicit overrides)",
          (unsigned)(__ctru_heap_size >> 20), (unsigned)(__ctru_linear_heap_size >> 20));
  logline("LINEAR-FREE after init = %u bytes (%.1f MiB)",
          (unsigned)linearSpaceFree(), linearSpaceFree() / 1048576.0);

  size_t probe = malloc_probe(220u * 1024 * 1024);
  logline("MALLOC-PROBE largest single malloc = %u bytes (%.1f MiB)", (unsigned)probe, probe / 1048576.0);

  Result ndspRes = ndspInit();
  logline("NDSP init = 0x%08lX (%s)", (unsigned long)ndspRes, R_SUCCEEDED(ndspRes) ? "ok" : "FAILED - see log notes");

  scan_data_dir();

  logline("ELAPSED main->READY = %llu ms", (unsigned long long)(now_ms() - g_t0));
  logline("READY - press HOME to test suspend, START to exit cleanly");

  while (aptMainLoop()) {
    hidScanInput();
    u32 down = hidKeysDown();
    if (down & KEY_START) break;
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
  }

  logline("START pressed at elapsed %llu ms - process alive after any suspend",
          (unsigned long long)(now_ms() - g_t0));
  logline("CLEAN-EXIT markers: closing ndsp/gfx now");
  if (R_SUCCEEDED(ndspRes)) ndspExit();
  gfxExit();
  /* final line written directly, gfx is gone */
  FILE *f = fopen(LOG_PATH, "a");
  if (f) { fprintf(f, "SAM3DS BUILD %d tag=%s EXIT clean\n", BUILD_NUMBER, MEMMODE_TAG); fclose(f); }
  return 0;
}
