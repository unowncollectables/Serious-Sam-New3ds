/* Copyright (c) 2002-2012 Croteam Ltd. 
This program is free software; you can redistribute it and/or modify
it under the terms of version 2 of the GNU General Public License as published by
the Free Software Foundation


This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA. */

#include "Engine/StdH.h"

#include <Engine/Base/Console.h>
#include <Engine/Base/Sam3DSBuild.h>   // SAM3DS B28: build-number source of truth
#include <Engine/Base/Console_internal.h>

#include <Engine/Base/Timer.h>
#include <Engine/Base/ErrorReporting.h>
#include <Engine/Base/CTString.h>
#include <Engine/Base/FileName.h>
#include <Engine/Base/Memory.h>

#include <Engine/Math/Functions.h>

#ifdef PLATFORM_3DS
#include <3ds.h>
#include <stdlib.h>

/* SAM3DS B53 (patch 59): asynchronous SD log writer.
 *
 * Why: through B52 every log line was fprintf + fflush to the SD card
 * on the thread that printed it -- the main thread, mid-frame. The
 * heartbeat prints a burst of 7-9 lines every 300 frames (HB, HB2,
 * PHASE, PHASE2, STAGECOHERENCE, RSPLIT, RSPLIT2, ...), and each
 * flush is a synchronous FS round trip, so a playing frame stalls on
 * SD I/O about every 10 seconds: the "odd stutter" Nate reported on
 * 1.52.0 (Dec 15). The log keeps every line; only the writing moves.
 *
 * Design (single producer, single consumer):
 *   - PutString already serialises producers under con_csConsole, so
 *     the ring has one writer of `head` at a time.
 *   - One writer thread (core 2, else core 1, else core 0 at a lower
 *     priority than the game) drains the ring with fwrite and flushes
 *     after each batch. It is the only thread that touches the FILE
 *     while async is on, except the fallback below.
 *   - Every touch of the FILE happens under sam3ds_lkLogFile, and
 *     `tail` only moves under that lock, so the fallback path (ring
 *     full, async off, shutdown) drains the ring itself before
 *     writing: line order is always preserved.
 *   - Async starts at the first presented frame (the menu mark), so
 *     boot and the first load keep the old per-line flush, which is
 *     what a boot crash needs. After that, a hard crash can lose the
 *     last few milliseconds of lines (writer batches every ~4 ms).
 *   - Marker sdmc:/sam3ds/synclog.txt keeps the old synchronous flush
 *     for the whole run (for crash hunts).
 *   - CloseLog (FatalError), the destructor, exit() and the OOM stop
 *     (Memory.cpp) all drain the ring before the process goes away. */
#define SAM3DS_LOGRING_SIZE (64*1024)
static char sam3ds_achLogRing[SAM3DS_LOGRING_SIZE];
// Shared counters are read/written with __atomic acquire/release.
static u32 sam3ds_ulLogHead = 0;      // bytes ever enqueued (producer)
static u32 sam3ds_ulLogTail = 0;      // bytes ever written (under lkFile)
static u32 sam3ds_ulLogFlushed = 0;   // tail as of the last fflush
static LightLock  sam3ds_lkLogFile;
static LightEvent sam3ds_evLog;
static Thread     sam3ds_thrLog = NULL;
static BOOL sam3ds_bLogAsync = FALSE;   // __atomic
static BOOL sam3ds_bLogStop = FALSE;    // __atomic
static BOOL       sam3ds_bLogInit = FALSE;
static FILE      *sam3ds_fLogFile = NULL;      // the console's log FILE (set at Initialize)
static INDEX      sam3ds_ctLogRingFull = 0;
static INDEX      sam3ds_iLogCore = -1;

static void Sam3DSLogPrimInit(void)
{
  if (!sam3ds_bLogInit) {
    LightLock_Init(&sam3ds_lkLogFile);
    LightEvent_Init(&sam3ds_evLog, RESET_ONESHOT);
    sam3ds_bLogInit = TRUE;
  }
}

// Write everything between tail and head to the FILE. Caller holds
// sam3ds_lkLogFile. Never allocates.
static void Sam3DSLogDrainLocked(void)
{
  const u32 ulHead = __atomic_load_n(&sam3ds_ulLogHead, __ATOMIC_ACQUIRE);
  u32 ulTail = __atomic_load_n(&sam3ds_ulLogTail, __ATOMIC_RELAXED);
  if (ulHead==ulTail) return;
  while (ulTail!=ulHead) {
    const u32 ulOff = ulTail % SAM3DS_LOGRING_SIZE;
    u32 ulChunk = ulHead - ulTail;
    if (ulChunk > SAM3DS_LOGRING_SIZE - ulOff) ulChunk = SAM3DS_LOGRING_SIZE - ulOff;
    if (sam3ds_fLogFile!=NULL) fwrite(sam3ds_achLogRing+ulOff, 1, ulChunk, sam3ds_fLogFile);
    ulTail += ulChunk;
    __atomic_store_n(&sam3ds_ulLogTail, ulTail, __ATOMIC_RELEASE);   // frees ring space
  }
  if (sam3ds_fLogFile!=NULL) fflush(sam3ds_fLogFile);
  __atomic_store_n(&sam3ds_ulLogFlushed, ulTail, __ATOMIC_RELEASE);
}

static void Sam3DSLogWriterProc(void *)
{
  for (;;) {
    LightEvent_Wait(&sam3ds_evLog);
    const BOOL bStop = __atomic_load_n(&sam3ds_bLogStop, __ATOMIC_ACQUIRE);
    // let a heartbeat burst land so it goes out as one SD write
    if (!bStop) svcSleepThread(4000000LL);
    LightLock_Lock(&sam3ds_lkLogFile);
    Sam3DSLogDrainLocked();
    LightLock_Unlock(&sam3ds_lkLogFile);
    if (bStop || __atomic_load_n(&sam3ds_bLogStop, __ATOMIC_ACQUIRE)) break;
  }
}

// Caller holds con_csConsole. Returns TRUE when the string was taken.
static BOOL Sam3DSLogEnqueue(const char *str, u32 ulLen)
{
  if (!__atomic_load_n(&sam3ds_bLogAsync, __ATOMIC_ACQUIRE)) return FALSE;
  const u32 ulHead = __atomic_load_n(&sam3ds_ulLogHead, __ATOMIC_RELAXED);
  const u32 ulFree = SAM3DS_LOGRING_SIZE
                   - (ulHead - __atomic_load_n(&sam3ds_ulLogTail, __ATOMIC_ACQUIRE));
  if (ulLen > ulFree) {
    __atomic_fetch_add(&sam3ds_ctLogRingFull, 1, __ATOMIC_RELAXED);
    return FALSE;
  }
  const u32 ulOff = ulHead % SAM3DS_LOGRING_SIZE;
  const u32 ulFirst = (ulLen <= SAM3DS_LOGRING_SIZE-ulOff) ? ulLen : SAM3DS_LOGRING_SIZE-ulOff;
  memcpy(sam3ds_achLogRing+ulOff, str, ulFirst);
  if (ulFirst<ulLen) memcpy(sam3ds_achLogRing, str+ulFirst, ulLen-ulFirst);
  __atomic_store_n(&sam3ds_ulLogHead, ulHead + ulLen, __ATOMIC_RELEASE);
  LightEvent_Signal(&sam3ds_evLog);
  return TRUE;
}

// The old path, made order-safe: drain whatever is queued, then write.
static void Sam3DSLogWriteSync(FILE *f, const char *str)
{
  Sam3DSLogPrimInit();
  LightLock_Lock(&sam3ds_lkLogFile);
  sam3ds_fLogFile = f;   // same FILE as Initialize set; kept for safety
  Sam3DSLogDrainLocked();
  fprintf(f, "%s", str);
  fflush(f);
  LightLock_Unlock(&sam3ds_lkLogFile);
}

// Stop the writer and put every queued byte on the card. Idempotent.
static void Sam3DSLogStopAsync(void)
{
  if (!sam3ds_bLogInit) return;
  __atomic_store_n(&sam3ds_bLogAsync, FALSE, __ATOMIC_RELEASE);   // new lines go sync
  if (sam3ds_thrLog!=NULL) {
    __atomic_store_n(&sam3ds_bLogStop, TRUE, __ATOMIC_RELEASE);
    LightEvent_Signal(&sam3ds_evLog);
    const Result rc = threadJoin(sam3ds_thrLog, 1000000000ULL);
    if (R_SUCCEEDED(rc)) threadFree(sam3ds_thrLog);
    sam3ds_thrLog = NULL;
  }
  LightLock_Lock(&sam3ds_lkLogFile);
  Sam3DSLogDrainLocked();
  LightLock_Unlock(&sam3ds_lkLogFile);
}

static void Sam3DSLogAtExit(void)
{
  Sam3DSLogStopAsync();
}

// For the OOM stop (Memory.cpp): no locks, no allocation, bounded.
// Nudges the writer and waits until what was queued is flushed.
void Sam3DSLogWaitDrained(INDEX iMaxMs)
{
  if (!__atomic_load_n(&sam3ds_bLogAsync, __ATOMIC_ACQUIRE) || sam3ds_thrLog==NULL) return;
  const u32 ulTarget = __atomic_load_n(&sam3ds_ulLogHead, __ATOMIC_ACQUIRE);
  for (INDEX i=0; i<iMaxMs; i++) {
    if ((s32)(__atomic_load_n(&sam3ds_ulLogFlushed, __ATOMIC_ACQUIRE) - ulTarget) >= 0) return;
    LightEvent_Signal(&sam3ds_evLog);
    svcSleepThread(1000000LL);
  }
}

INDEX Sam3DSLogRingFullCount(void) { return __atomic_load_n(&sam3ds_ctLogRingFull, __ATOMIC_RELAXED); }
INDEX Sam3DSLogAsyncCore(void) { return __atomic_load_n(&sam3ds_bLogAsync, __ATOMIC_ACQUIRE) ? sam3ds_iLogCore : -1; }

extern BOOL Sam3DSParCoreGranted(INDEX iCore);

// Called once from CTR_EndFrame at the menu mark (main thread).
void Sam3DSLogAsyncStart(void)
{
  static BOOL bTried = FALSE;
  if (bTried) return;
  bTried = TRUE;
  Sam3DSLogPrimInit();
  FILE *fMarker = fopen("sdmc:/sam3ds/synclog.txt", "rb");
  if (fMarker!=NULL) {
    fclose(fMarker);
    CPrintF("SAM3DS B53 LOG sync (synclog.txt marker) -- every line flushed as it is printed\n");
    return;
  }
  INDEX iCore = 0;
  if (Sam3DSParCoreGranted(2)) iCore = 2;
  else if (Sam3DSParCoreGranted(1)) iCore = 1;
  s32 iPrio = 0x30;
  svcGetThreadPriority(&iPrio, CUR_THREAD_HANDLE);
  // On a spare core priority only orders it against that core's own
  // threads; on core 0 it must yield to the game (higher number = lower).
  const int iWriterPrio = (iCore==0) ? (((int)iPrio+2 > 0x3F) ? 0x3F : (int)iPrio+2) : (int)iPrio;
  __atomic_store_n(&sam3ds_bLogStop, FALSE, __ATOMIC_RELEASE);
  sam3ds_thrLog = threadCreate(Sam3DSLogWriterProc, NULL, 16*1024,
                               iWriterPrio, (int)iCore, false);
  if (sam3ds_thrLog==NULL) {
    CPrintF("SAM3DS B53 LOG sync (writer thread failed on core %d)\n", (int)iCore);
    return;
  }
  sam3ds_iLogCore = iCore;
  atexit(Sam3DSLogAtExit);
  CPrintF("SAM3DS B53 LOG async core=%d prio=0x%x ring=%dKB (synclog.txt restores per-line flush)\n",
          (int)iCore, (unsigned)iWriterPrio, (int)(SAM3DS_LOGRING_SIZE/1024));
  // From the next line on, PutString queues instead of flushing.
  __atomic_store_n(&sam3ds_bLogAsync, TRUE, __ATOMIC_RELEASE);
}
#endif // PLATFORM_3DS

CConsole *_pConsole = NULL;

extern INDEX con_iLastLines;
BOOL con_bCapture = FALSE;
CTString con_strCapture = "";


// Constructor.
CConsole::CConsole(void)
{
  con_strBuffer  = NULL;
  con_strLineBuffer = NULL;
  con_atmLines = NULL;
  con_fLog = NULL;
}
// Destructor.
CConsole::~CConsole(void)
{
  ASSERT(this!=NULL);
#ifdef PLATFORM_3DS
  Sam3DSLogStopAsync();   // B53: queued lines first
#endif
  if (con_fLog!=NULL) {
    fclose(con_fLog);
    con_fLog = NULL;
  }
#ifdef PLATFORM_3DS
  sam3ds_fLogFile = NULL;
#endif
  if (con_strBuffer!=NULL) {
    FreeMemory(con_strBuffer);
  }
  if (con_strLineBuffer!=NULL) {
    FreeMemory(con_strLineBuffer);
  }
  if (con_atmLines!=NULL) {
    FreeMemory(con_atmLines);
  }
}

// Initialize the console.
void CConsole::Initialize(const CTFileName &fnmLog, INDEX ctCharsPerLine, INDEX ctLines)
{
  con_csConsole.cs_iIndex = -1;
  // synchronize access to console
  CTSingleLock slConsole(&con_csConsole, TRUE);

  // allocate the buffer
  con_ctCharsPerLine = ctCharsPerLine;
  con_ctLines        = ctLines;
  con_ctLinesPrinted = 0;
  // note: we add +1 for '\n' perline and +1 '\0' at the end of buffer
  con_strBuffer = (char *)AllocMemory((ctCharsPerLine+1)*ctLines+1);
  con_strLineBuffer = (char *)AllocMemory(ctCharsPerLine+2); // includes '\n' and '\0'
  con_atmLines = (TIME*)AllocMemory((ctLines+1)*sizeof(TIME));
  // make it empty
  for(INDEX iLine=0; iLine<ctLines; iLine++) {
    ClearLine(iLine);
  }
  // add string terminator at the end
  con_strBuffer[(ctCharsPerLine+1)*ctLines] = 0;

  // start printing in last line
  con_strLastLine = con_strBuffer+(ctCharsPerLine+1)*(ctLines-1);
  con_strCurrent = con_strLastLine;

  // open console file
  con_fLog = fopen(fnmLog, "wt");

  if (con_fLog==NULL) {
    FatalError("%s", strerror(errno));
  }
#ifdef PLATFORM_3DS
  Sam3DSLogPrimInit();
  sam3ds_fLogFile = con_fLog;   // B53: the writer thread's FILE
#endif

#ifdef PLATFORM_3DS
  // print the build banner as line 1 of the log (house style).
  // SAM3DS B28 (patch 35): the number comes from Sam3DSBuild.h --
  // it froze at 22 for six builds because it was a hand edit here.
  CPrintF("%s\n", SAM3DS_BUILD_BANNER);
#else
  // print one dummy line on start
  CPrintF("\n");
#endif
}

// Get current console buffer.
const char *CConsole::GetBuffer(void)
{
  ASSERT(this!=NULL);
  return con_strBuffer+(con_ctLines-con_ctLinesPrinted)*(con_ctCharsPerLine+1);
}
INDEX CConsole::GetBufferSize(void)
{
  ASSERT(this!=NULL);
  return (con_ctCharsPerLine+1)*con_ctLines+1;
}

// Discard timing info for last lines
void CConsole::DiscardLastLineTimes(void)
{
  ASSERT(this!=NULL);
  for(INDEX i=0; i<con_ctLines; i++) {
    con_atmLines[i] = -10000.0f;
  }
}

// Get number of lines newer than given time
INDEX CConsole::NumberOfLinesAfter(TIME tmLast)
{
  ASSERT(this!=NULL);
  // clamp console variable
  con_iLastLines = Clamp( con_iLastLines, 0, (INDEX)CONSOLE_MAXLASTLINES);
  // find number of last console lines to be displayed on screen
  for(INDEX i=0; i<con_iLastLines; i++) {
    if (con_atmLines[con_ctLines-1-i]<tmLast) {
      return i;
    }
  }
  return con_iLastLines;
}

// Get one of last lines
CTString CConsole::GetLastLine(INDEX iLine)
{
  ASSERT(this!=NULL);
  if (iLine>=con_ctLinesPrinted) {
    return "";
  }
  ASSERT(iLine>=0 && iLine<con_ctLines);
  // get line number from the start of buffer
  iLine = con_ctLines-1-iLine;
  // copy line
  memcpy(con_strLineBuffer, con_strBuffer+iLine*(con_ctCharsPerLine+1), con_ctCharsPerLine);
  // put terminator at the end
  con_strLineBuffer[con_ctCharsPerLine] = 0;
  // return it
  return con_strLineBuffer;
}

// clear one given line in buffer
void CConsole::ClearLine(INDEX iLine)
{
  ASSERT(this!=NULL);
  // line must be valid
  ASSERT(iLine>=0 && iLine<con_ctLines);
  // get start of line
  char *pchLine = con_strBuffer+iLine*(con_ctCharsPerLine+1);
  // fill it with spaces
  memset(pchLine, ' ', con_ctCharsPerLine);
  // add return at the end of line
  pchLine[con_ctCharsPerLine] = '\n';
  con_atmLines[iLine] = _pTimer!=NULL?_pTimer->GetRealTimeTick():0.0f;
}

// scroll buffer up, discarding lines at the start
void CConsole::ScrollBufferUp(INDEX ctLines)
{
  ASSERT(this!=NULL);
  ASSERT(ctLines>0 && ctLines<con_ctLines);
  // move buffer up
  memmove(
    con_strBuffer, 
    con_strBuffer+ctLines*(con_ctCharsPerLine+1),
    (con_ctLines-ctLines)*(con_ctCharsPerLine+1));
  // move buffer up
  memmove(
    con_atmLines, 
    con_atmLines+ctLines,
    (con_ctLines-ctLines)*sizeof(TIME));
  con_ctLinesPrinted = ClampUp(con_ctLinesPrinted+1, con_ctLines);
  // clear lines at the end
  for(INDEX iLine=con_ctLines-ctLines; iLine<con_ctLines; iLine++) {
    ClearLine(iLine);
  }
}

// Add a line of text to console
void CConsole::PutString(const char *strString)
{
  ASSERT(this!=NULL);
  // synchronize access to console
  CTSingleLock slConsole(&con_csConsole, TRUE);

  // if in debug version, report it to output window
  _RPT1(_CRT_WARN, "%s", strString);
  // first append that string to the console output file
  if (con_fLog!=NULL) {
#ifdef PLATFORM_3DS
    // SAM3DS B53: queue for the writer thread once it runs; otherwise
    // (boot, synclog.txt, ring full) write and flush here as before.
    if (!Sam3DSLogEnqueue(strString, (u32)strlen(strString))) {
      Sam3DSLogWriteSync(con_fLog, strString);
    }
#else
    fprintf(con_fLog, "%s", strString);
    fflush(con_fLog);
#endif
  }
  // if needed, append to capture string
  if (con_bCapture) {
    con_strCapture+=strString;
  }

  // if dedicated server
  extern BOOL _bDedicatedServer;
  if (_bDedicatedServer) {
    // print to output
    printf("%s", strString);
  }

#if PLATFORM_PSVITA
  fprintf(stderr, "%s", strString);
#endif

  // start at the beginning of the string
  const char *pch=strString;
  // while not end of string
  while(*pch!=0) {
    // if line buffer full
    if (con_strCurrent==con_strLastLine+con_ctCharsPerLine) {
      // move buffer up
      ScrollBufferUp(1);
      // restart new line
      con_strCurrent=con_strLastLine;
    }
    // get char
    char c = *pch++;
    // skip cr
    if (c=='\r') {
      continue;
    }
    // if it is end of line
    if (c=='\n') {
      // move buffer up
      ScrollBufferUp(1);
      // restart new line
      con_strCurrent=con_strLastLine;
      continue;
    }
    // otherwise, add the char to buffer
    *con_strCurrent++ = c;
  }
}

// Close console log file buffers (call only when force-exiting!)
void CConsole::CloseLog(void)
{
  ASSERT(this!=NULL);
#ifdef PLATFORM_3DS
  Sam3DSLogStopAsync();   // B53: FatalError's last lines reach the card
#endif
  if (con_fLog!=NULL) {
    fclose(con_fLog);
  }
  con_fLog = NULL;
#ifdef PLATFORM_3DS
  sam3ds_fLogFile = NULL;
#endif
}

/* SAM3DS B36 (patch 43, M6): flushed-log-line counter. CPrintF is
 * the one funnel every engine log line passes through (PutString
 * writes the line to the log file), so counting calls here counts
 * flushed lines; the graphics heartbeat reads the counter and
 * prints the per-window / per-frame figures. Atomic add: prints
 * happen on every thread. */
static volatile INDEX sam3ds_ctLogLines = 0;
INDEX Sam3DSLogLineCount(void) { return sam3ds_ctLogLines; }

// Print formated text to the main console.
void CPrintF(const char *strFormat, ...)
{
  __sync_fetch_and_add( &sam3ds_ctLogLines, 1);
  if (_pConsole==NULL) {
    return;
  }
  // format the message in buffer
  va_list arg;
  va_start(arg, strFormat);
  CTString strBuffer;
  strBuffer.VPrintF(strFormat, arg);
  va_end(arg);

  // print it to the main console
  _pConsole->PutString(strBuffer);
}

// Add a string of text to console
void CPutString(const char *strString)
{
  if (_pConsole==NULL) {
    return;
  }
  _pConsole->PutString(strString);
}

// Get number of lines newer than given time
INDEX CON_NumberOfLinesAfter(TIME tmLast)
{
  if (_pConsole==NULL) {
    return 0;
  }
  return _pConsole->NumberOfLinesAfter(tmLast);
}
// Get one of last lines
CTString CON_GetLastLine(INDEX iLine)
{
  if (_pConsole==NULL) {
    return "";
  }
  return _pConsole->GetLastLine(iLine);
}
// Discard timing info for last lines
void CON_DiscardLastLineTimes(void)
{
  if (_pConsole==NULL) {
    return;
  }
  _pConsole->DiscardLastLineTimes();
}
// Get current console buffer.
const char *CON_GetBuffer(void)
{
  if (_pConsole==NULL) {
    return "";
  }
  return _pConsole->GetBuffer();
}
INDEX CON_GetBufferSize(void)
{
  if (_pConsole==NULL) {
    return 1;
  }
  return _pConsole->GetBufferSize();
}
