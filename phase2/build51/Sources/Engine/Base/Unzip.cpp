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

// unzip.cpp : Defines the entry point for the console application.
//

#include "Engine/StdH.h"
#ifdef PLATFORM_3DS
#include <algorithm>
#endif

#ifdef PLATFORM_3DS
#include <3ds.h>   // SAM3DS B36 (patch 43): LightLock for the per-handle zip lock (I3) + svcGetSystemTick for the I1 counter split; Memory.cpp/Stream.cpp include it at the same place
#endif

// SAM3DS B21 telemetry (defined in Memory.cpp): payload bytes read
// off the SD card, for the LOADTIMER family's IOTIMER lines.
extern void Sam3DSIONoteRead( SLONG slBytes );

#include <Engine/Base/Stream.h>
#include <Engine/Base/FileName.h>
#include <Engine/Base/Translation.h>
#include <Engine/Base/ErrorReporting.h>
#include <Engine/Base/Console.h>
#include <Engine/Base/Synchronization.h>
#include <Engine/Math/Functions.h>

#include <Engine/Templates/StaticArray.cpp>
#include <Engine/Templates/StaticStackArray.cpp>

#ifdef PLATFORM_MACOSX
typedef unsigned char Byte;  // !!! FIXME:  not sure why I suddenly needed this typedef here.
#endif

#include <Engine/zlib/zlib.h>
extern CTCriticalSection zip_csLock; // critical section for access to zlib functions

#pragma pack(1)

// before each file in the zip
#define SIGNATURE_LFH 0x04034b50
struct LocalFileHeader {
  SWORD lfh_swVersionToExtract;
  SWORD lfh_swGPBFlag;
  SWORD lfh_swCompressionMethod;
  SWORD lfh_swModFileTime;
  SWORD lfh_swModFileDate;
  SLONG lfh_slCRC32;
  SLONG lfh_slCompressedSize;
  SLONG lfh_slUncompressedSize;
  SWORD lfh_swFileNameLen;
  SWORD lfh_swExtraFieldLen;

// follows:
//	filename (variable size)
//  extra field (variable size)
};
  
// after file data, only if compressed from a non-seekable stream
// this exists only if bit 3 in GPB flag is set
#define SIGNATURE_DD 0x08074b50
struct DataDescriptor {
	SLONG dd_slCRC32;
	SLONG dd_slCompressedSize;
	SLONG dd_slUncompressedSize;
};

// one file in central dir
#define SIGNATURE_FH 0x02014b50
struct FileHeader {
  SWORD fh_swVersionMadeBy;
  SWORD fh_swVersionToExtract;
  SWORD fh_swGPBFlag;
  SWORD fh_swCompressionMethod;
  SWORD fh_swModFileTime;
  SWORD fh_swModFileDate;
  SLONG fh_slCRC32;
  SLONG fh_slCompressedSize;
  SLONG fh_slUncompressedSize;
  SWORD fh_swFileNameLen;
  SWORD fh_swExtraFieldLen;
  SWORD fh_swFileCommentLen;
  SWORD fh_swDiskNoStart;
  SWORD fh_swInternalFileAttributes;
  SLONG fh_swExternalFileAttributes;
  SLONG fh_slLocalHeaderOffset;

// follows:
//  filename (variable size)
//  extra field (variable size)
//  file comment (variable size)
};

// at the end of entire zip file
#define SIGNATURE_EOD 0x06054b50
struct EndOfDir {
  SWORD eod_swDiskNo;
  SWORD eod_swDirStartDiskNo;
  SWORD eod_swEntriesInDirOnThisDisk;
  SWORD eod_swEntriesInDir;
  SLONG eod_slSizeOfDir;
  SLONG eod_slDirOffsetInFile;
  SWORD eod_swCommentLength;
// follows: 
//  zipfile comment (variable size)
};

#pragma pack()

// one entry (a zipped file) in a zip archive
class CZipEntry {
public:
  CTFileName *ze_pfnmArchive;   // path of the archive
  CTFileName ze_fnm;            // file name with path inside archive
  SLONG ze_slCompressedSize;    // size of file in the archive
  SLONG ze_slUncompressedSize;  // size when uncompressed
  SLONG ze_slDataOffset;        // position of compressed data inside archive
  ULONG ze_ulCRC;               // checksum of the file
  BOOL ze_bStored;              // set if file is not compressed, but stored
  BOOL ze_bMod;                 // set if from a mod's archive

  void Clear(void)
  {
    ze_pfnmArchive = NULL;
    ze_fnm.Clear();
  }
};

// an open instance of a file inside a zip
class CZipHandle {
public:
  BOOL zh_bOpen;          // set if the handle is used
  CZipEntry zh_zeEntry;   // the entry itself
  z_stream zh_zstream;    // zlib filestream for decompression
  FILE *zh_fFile;         // open handle of the archive
  // SAM3DS B36 (patch 43, I3): per-handle lock replacing the one
  // global zip_csLock on the read path. The race audit
  // (phase2/build36/i3-race-audit.md) verdicts every former
  // zip_csLock site PER-HANDLE or PER-CALL: a handle's z_stream,
  // FILE* and input buffer are touched only through that handle,
  // so handles proceed in parallel and only same-handle access
  // serialises. LightLock is defined via Engine/StdAfx threading
  // headers already included in this TU.
  LightLock zh_lockSelf;
#define BUF_SIZE  (128*1024)   // SAM3DS B36 (patch 43, I1): 1 KB -> 128 KB refill (inflate-acceleration-research B0)
  UBYTE *zh_pubBufIn;     // input buffer

  CZipHandle(void);
  void Clear(void);
  void ThrowZLIBError_t(int ierr, const CTString &strDescription);
};

// get error string for a zlib error
CTString GetZlibError(int ierr)
{
  switch(ierr) {
  case Z_OK           : return TRANS("Z_OK           "); break;
  case Z_STREAM_END   : return TRANS("Z_STREAM_END   "); break;   
  case Z_NEED_DICT    : return TRANS("Z_NEED_DICT    "); break;
  case Z_STREAM_ERROR : return TRANS("Z_STREAM_ERROR "); break;
  case Z_DATA_ERROR   : return TRANS("Z_DATA_ERROR   "); break;
  case Z_MEM_ERROR    : return TRANS("Z_MEM_ERROR    "); break; 
  case Z_BUF_ERROR    : return TRANS("Z_BUF_ERROR    "); break;
  case Z_VERSION_ERROR: return TRANS("Z_VERSION_ERROR"); break;
  case Z_ERRNO        : {
    CTString strError;
    strError.PrintF(TRANSV("Z_ERRNO: %s"), strerror(errno));
    return strError; 
                        } break;
  default: {
    CTString strError;
    strError.PrintF(TRANSV("Unknown ZLIB error: %d"), ierr);
    return strError; 
           } break;
  }
}

CZipHandle::CZipHandle(void): zh_bOpen(FALSE), zh_fFile(NULL), zh_pubBufIn(NULL)
{
  memset(&zh_zstream, 0, sizeof(zh_zstream));
  LightLock_Init(&zh_lockSelf);   // SAM3DS B36 (patch 43, I3)
}
void CZipHandle::Clear(void) 
{
  zh_bOpen = FALSE;
  zh_zeEntry.Clear();

  // clear the zlib stream
  // SAM3DS B36 (patch 43, I3): per-handle lock (audit row 1).
  LightLock_Lock(&zh_lockSelf);
  inflateEnd(&zh_zstream);
  LightLock_Unlock(&zh_lockSelf);
  memset(&zh_zstream, 0, sizeof(zh_zstream));

  // free buffers
  if (zh_pubBufIn!=NULL) {
    FreeMemory(zh_pubBufIn);
    zh_pubBufIn = NULL;
  }
  // close the zip archive file
  if (zh_fFile!=NULL) {
    fclose(zh_fFile);
    zh_fFile = NULL;
  }
}
void CZipHandle::ThrowZLIBError_t(int ierr, const CTString &strDescription)
{
  ThrowF_t(TRANS("(%s/%s) %s - ZLIB error: %s - %s"), 
    (const char *) (const CTString&)*zh_zeEntry.ze_pfnmArchive,
    (const char *) (const CTString&)zh_zeEntry.ze_fnm,
    (const char *) strDescription,
    (const char *) GetZlibError(ierr),
    (const char *) zh_zstream.msg);
}

// all files in all active zip archives
static CStaticStackArray<CZipEntry>  _azeFiles;
// handles for currently open files
static CStaticStackArray<CZipHandle> _azhHandles;

#ifdef PLATFORM_3DS
// SAM3DS B21 (patch 28): the handle table is shared by the preload
// threads. _azeFiles is read-only once the archive directories are
// loaded, and UNZIPReadBlock_t works on a handle its caller owns,
// so neither needs a lock; but slot allocation in UNZIPOpen_t
// (scan + Push) and UNZIPClose race, and a slot only reads as taken
// once zh_bOpen is set at the very END of the open -- so the lock
// spans the open's slot scan through its completion. Opens are
// short (fopen + header + inflateInit); the expensive inflate in
// UNZIPReadBlock_t stays fully parallel.
#include <3ds.h>
static LightLock _lockSam3DSZipHandles;
static BOOL _bSam3DSZipLockInit = FALSE;
static void Sam3DSZipLock(void)
{
  if (!_bSam3DSZipLockInit) {
    LightLock_Init(&_lockSam3DSZipHandles);
    _bSam3DSZipLockInit = TRUE;
  }
  LightLock_Lock(&_lockSam3DSZipHandles);
}
static void Sam3DSZipUnlock(void) { LightLock_Unlock(&_lockSam3DSZipHandles); }
#define SAM3DS_ZIP_LOCK()   Sam3DSZipLock()
#define SAM3DS_ZIP_UNLOCK() Sam3DSZipUnlock()
#else
#define SAM3DS_ZIP_LOCK()
#define SAM3DS_ZIP_UNLOCK()
#endif

// RAII form: UNZIPOpen_t throws, and a manual unlock would be
// skipped on the throw paths, wedging every later open.
struct Sam3DSZipGuard {
  Sam3DSZipGuard()  { SAM3DS_ZIP_LOCK(); }
  ~Sam3DSZipGuard() { SAM3DS_ZIP_UNLOCK(); }
};

#ifdef PLATFORM_3DS
// One mounted-archive load lane. An idle stream is distinct from
// every active handle. Files are retained only during this scope
// and only under the same lock used by open/close.
static struct { const CTFileName *archive; FILE *file; } sam3ds_filePool[4];
static unsigned sam3ds_filePoolDepth=0;
void Sam3DSZipFilePoolBegin()
{
  Sam3DSZipGuard lock;
  ++sam3ds_filePoolDepth;
}
void Sam3DSZipFilePoolEnd()
{
  Sam3DSZipGuard lock;
  if (!sam3ds_filePoolDepth || --sam3ds_filePoolDepth) return;
  for(auto &slot:sam3ds_filePool) {
    if(slot.file) fclose(slot.file);
    slot={};
  }
}
static FILE *Sam3DSZipTakeFile(const CTFileName *archive)
{
  if(sam3ds_filePoolDepth && archive) {
    for(auto &slot:sam3ds_filePool) if(slot.file && slot.archive==archive) {
      FILE *p=slot.file;
      slot={};
      clearerr(p);
      return p;
    }
  }
  return fopen(*archive,"rb");
}
static void Sam3DSZipOfferFile(CZipHandle &zh)
{
  FILE *p=zh.zh_fFile;
  const auto *archive=zh.zh_zeEntry.ze_pfnmArchive;
  if(!sam3ds_filePoolDepth || !archive || !p || ferror(p)) return;
  for(auto &slot:sam3ds_filePool) if(!slot.file) {
    slot.archive=archive;
    slot.file=p;
    zh.zh_fFile=nullptr;
    return;
  }
}
#endif

#ifdef PLATFORM_3DS
/* SAM3DS B23 (patch 30): readahead cache for the parallel preload.
 *
 * Build 22's hardware numbers convicted the preload's cost shape:
 * preload-textures is bound by inflate, and inflate is serialised
 * by zip_csLock -- UNZIPReadBlock_t holds that one critical section
 * across the whole block read, so the preload workers (and the
 * consumer's own slurps) queue behind each other's inflates. The
 * cache breaks the queue without touching consume or upload order:
 * a producer (any preload thread, ahead of the claim cursor)
 * inflates upcoming dictionary entries ONCE into buffers and
 * publishes them here; when the loader later opens the same entry,
 * UNZIPReadBlock_t serves the read by memcpy from the published
 * buffer -- no zip lock, no inflate. The producer's own fill still
 * takes zip_csLock, but it runs back-to-back pure inflate AHEAD of
 * the loaders, while the loaders parse/upload from cache.
 *
 * Discipline: a buffer is immutable once published; reads retain a
 * refcount under the table lock (held only for lookup/retain, never
 * across the copy), so a drop can never free a buffer mid-copy --
 * the memory is released when the last reader lets go. The consumer
 * drops a buffer when its item is consumed; the bracket (max
 * buffers / max bytes, set at window begin) bounds the memory the
 * cache may hold. Outside a preload window every entry point here
 * is inert and reads always miss. Keys are the open handle's entry
 * identity (archive path + in-archive name), so the cache can never
 * serve bytes for a different entry than the handle names. */
/* SAM3DS B25 (patch 32): 32 -> 64 slots, so the table never binds
 * before the B25 readahead depth (PAR_RA_MAXBUFFERS 48 in
 * ParallelPreload.cpp). Each slot carries two 256-byte key strings;
 * 64 slots cost ~33 KB of static memory. */
#define SAM3DS_RA_MAXSLOTS 64
struct Sam3DSRASlot {
  BOOL  bUsed;
  BOOL  bDropped;     // dropped: freed when the refcount reaches 0
  INDEX iGeneration;
  INDEX iRef;
  UBYTE *pubData;
  SLONG slLen;
  char  strArchive[256];
  char  strEntry[256];
};
static Sam3DSRASlot _aRASlots[SAM3DS_RA_MAXSLOTS];
static LightLock _lockRA;
static BOOL _bRALockInit = FALSE;
static volatile BOOL _bRAActive = FALSE;
static INDEX _iRAGeneration = 0;
static INDEX _ctRAMaxBuffers = 0;
static SLONG _slRAMaxBytes = 0;
static INDEX _ctRACurBuffers = 0;
static SLONG _slRACurBytes = 0;
static INDEX _ctRAFills = 0;
static INDEX _ctRAFillDups = 0;
static INDEX _ctRARefused = 0;
static SLONG _slRAFillBytes = 0;
static INDEX _ctRAHits = 0;
static INDEX _ctRABorrows = 0;
static INDEX _ctRAMisses = 0;
static SLONG _slRAHitBytes = 0;
static INDEX _ctRAPeakBuffers = 0;
static SLONG _slRAPeakBytes = 0;

struct Sam3DSRAGuard {
  Sam3DSRAGuard() {
    if (!_bRALockInit) { LightLock_Init(&_lockRA); _bRALockInit = TRUE; }
    LightLock_Lock(&_lockRA);
  }
  ~Sam3DSRAGuard() { LightLock_Unlock(&_lockRA); }
};

static void Sam3DSRAKeyOf(INDEX iHandle, char *strArchive, char *strEntry)
{
  CZipHandle &zh = _azhHandles[iHandle];
  const char *strA = (zh.zh_zeEntry.ze_pfnmArchive!=NULL)
    ? (const char *)(const CTString&)*zh.zh_zeEntry.ze_pfnmArchive : "";
  const char *strE = (const char *)(const CTString&)zh.zh_zeEntry.ze_fnm;
  strncpy(strArchive, strA, 255); strArchive[255] = 0;
  strncpy(strEntry, strE, 255); strEntry[255] = 0;
}

static INDEX Sam3DSRAFindLocked(const char *strArchive, const char *strEntry)
{
  for (INDEX i=0; i<SAM3DS_RA_MAXSLOTS; i++) {
    Sam3DSRASlot &s = _aRASlots[i];
    if (s.bUsed && !s.bDropped && s.iGeneration==_iRAGeneration
        && strcmp(s.strArchive, strArchive)==0
        && strcmp(s.strEntry, strEntry)==0) {
      return i;
    }
  }
  return -1;
}

// caller holds the RA lock; slot must be unreferenced
static void Sam3DSRAFreeLocked(INDEX iSlot)
{
  Sam3DSRASlot &s = _aRASlots[iSlot];
  if (s.pubData!=NULL) {
    // SAM3DS B24 (patch 31): published buffers are malloc-owned
    // (ParRAFillOne allocates with plain malloc -- the engine
    // allocator fatals on OOM), so they are released with free().
    free(s.pubData);
    s.pubData = NULL;
  }
  _ctRACurBuffers--;
  _slRACurBytes -= s.slLen;
  s.slLen = 0;
  s.bUsed = FALSE;
  s.bDropped = FALSE;
  s.iRef = 0;
}

// SAM3DS B24 (patch 31): adaptive RA cap. ParRAFillOne allocates
// its fill buffer with plain malloc (the engine allocator fatals
// on OOM instead of returning NULL); on a malloc failure it calls
// Sam3DSRANoteOOM, which counts the miss and halves the live
// window byte cap (floor 2 MB) so the rest of the window -- and,
// through the caller's smaller working set, the load itself --
// runs inside what the heap can actually serve. Counters are
// cumulative across windows; the window-end stats line reports
// them (ParallelPreload.cpp).
static INDEX _ctRAOOMShrinks = 0;
static INDEX _ctRAOOMSkips = 0;

void Sam3DSRANoteOOM(void)
{
  Sam3DSRAGuard g;
  _ctRAOOMSkips++;
  if (_bRAActive && _slRAMaxBytes > 2*1024*1024) {
    _slRAMaxBytes /= 2;
    if (_slRAMaxBytes < 2*1024*1024) _slRAMaxBytes = 2*1024*1024;
    _ctRAOOMShrinks++;
  }
}

INDEX Sam3DSRAShrinkCount(void) { return _ctRAOOMShrinks; }
INDEX Sam3DSRAOOMSkips(void) { return _ctRAOOMSkips; }

void Sam3DSRAWindowBegin(INDEX ctMaxBuffers, SLONG slMaxBytes)
{
  Sam3DSRAGuard g;
  _iRAGeneration++;
  _ctRAMaxBuffers = ctMaxBuffers;
  _slRAMaxBytes = slMaxBytes;
  // Outstanding streams own references even across driver windows.
  // Charge their still-live buffers against this window's memory cap.
  _ctRAFills = 0; _ctRAFillDups = 0; _ctRARefused = 0; _slRAFillBytes = 0;
  _ctRAHits = 0; _ctRABorrows = 0; _ctRAMisses = 0; _slRAHitBytes = 0;
  _ctRAPeakBuffers = _ctRACurBuffers; _slRAPeakBytes = _slRACurBytes;
  _bRAActive = TRUE;
}

void Sam3DSRAWindowEnd(void)
{
  Sam3DSRAGuard g;
  _bRAActive = FALSE;
  for (INDEX i=0; i<SAM3DS_RA_MAXSLOTS; i++) {
    Sam3DSRASlot &s=_aRASlots[i];
    if (!s.bUsed) continue;
    s.bDropped=TRUE;
    if (!s.iRef) Sam3DSRAFreeLocked(i);
  }
}

BOOL Sam3DSRAHandleCached(INDEX iHandle)
{
  if (!_bRAActive) return FALSE;
  Sam3DSRAGuard g;
  char strA[256], strE[256];
  Sam3DSRAKeyOf(iHandle, strA, strE);
  return Sam3DSRAFindLocked(strA, strE) >= 0;
}

BOOL Sam3DSRAHasRoom(SLONG slLen)
{
  if (!_bRAActive) return FALSE;
  Sam3DSRAGuard g;
  return _ctRACurBuffers < _ctRAMaxBuffers
      && _slRACurBytes + slLen <= _slRAMaxBytes;
}

INDEX Sam3DSRAPublish(INDEX iHandle, UBYTE *pubData, SLONG slLen)
{
  INDEX iToken = -1;
  BOOL bFirstPublish = FALSE;
  char strA[256], strE[256];
  {
    Sam3DSRAGuard g;
    if (!_bRAActive) return -1;
    Sam3DSRAKeyOf(iHandle, strA, strE);
    if (Sam3DSRAFindLocked(strA, strE) >= 0) {
      _ctRAFillDups++;
      return -1;
    }
    if (_ctRACurBuffers >= _ctRAMaxBuffers
        || _slRACurBytes + slLen > _slRAMaxBytes) {
      _ctRARefused++;
      return -1;
    }
    INDEX iSlot = -1;
    for (INDEX i=0; i<SAM3DS_RA_MAXSLOTS; i++) {
      if (!_aRASlots[i].bUsed) { iSlot = i; break; }
    }
    if (iSlot < 0) {
      _ctRARefused++;
      return -1;
    }
    Sam3DSRASlot &s = _aRASlots[iSlot];
    s.bUsed = TRUE;
    s.bDropped = FALSE;
    s.iGeneration = _iRAGeneration;
    s.iRef = 0;
    s.pubData = pubData;
    s.slLen = slLen;
    strcpy(s.strArchive, strA);
    strcpy(s.strEntry, strE);
    bFirstPublish = (_ctRAFills == 0);
    _ctRACurBuffers++;
    _slRACurBytes += slLen;
    _ctRAFills++;
    _slRAFillBytes += slLen;
    if (_ctRACurBuffers > _ctRAPeakBuffers) _ctRAPeakBuffers = _ctRACurBuffers;
    if (_slRACurBytes > _slRAPeakBytes) _slRAPeakBytes = _slRACurBytes;
    iToken = (_iRAGeneration<<8) | iSlot;
  }
  if (bFirstPublish) {
    // one-shot per window, printed outside the lock: the first
    // published key, so a zero-hit window can be checked against
    // the first hit's key by eye
    CPrintF("SAM3DS B23 RA first-publish entry=%s archive=%s len=%d\n",
            strE, strA, (int)slLen);
  }
  return iToken;
}

void Sam3DSRADrop(INDEX iToken)
{
  if (iToken < 0) return;
  Sam3DSRAGuard g;
  const INDEX iSlot = iToken & 0xFF;
  const INDEX iGen = iToken >> 8;
  if (iSlot < 0 || iSlot >= SAM3DS_RA_MAXSLOTS) return;
  Sam3DSRASlot &s = _aRASlots[iSlot];
  if (!s.bUsed || s.iGeneration != iGen || s.bDropped) return;
  s.bDropped = TRUE;
  if (s.iRef == 0) {
    Sam3DSRAFreeLocked(iSlot);
  }
}

// A read-only file stream can hold the published allocation directly.
// Token ownership is separate from the producer's drop token: this
// reader takes one reference and gives it back on Close.
UBYTE *Sam3DSRABorrow(INDEX iHandle, SLONG bytes, INDEX &token)
{
  token=-1;
  if (!_bRAActive || bytes<=0) return NULL;
  Sam3DSRAGuard g;
  if (!_bRAActive) return NULL;
  char strA[256],strE[256];
  Sam3DSRAKeyOf(iHandle,strA,strE);
  const INDEX iSlot=Sam3DSRAFindLocked(strA,strE);
  if (iSlot<0) return NULL;
  Sam3DSRASlot &s=_aRASlots[iSlot];
  if (s.slLen!=bytes || s.pubData==NULL) return NULL;
  ++s.iRef;
  ++_ctRAHits;
  ++_ctRABorrows;
  _slRAHitBytes+=bytes;
  token=(s.iGeneration<<8)|iSlot;
  return s.pubData;
}

void Sam3DSRARelease(INDEX token)
{
  if (token<0) return;
  Sam3DSRAGuard g;
  const INDEX iSlot=token&0xFF;
  const INDEX gen=token>>8;
  if (iSlot>=SAM3DS_RA_MAXSLOTS) return;
  Sam3DSRASlot &s=_aRASlots[iSlot];
  if (!s.bUsed || s.iGeneration!=gen || s.iRef<=0) return;
  if (--s.iRef==0 && s.bDropped) Sam3DSRAFreeLocked(iSlot);
}

void Sam3DSRAPrintStats(void)
{
  CPrintF("SAM3DS B23 PARLOAD readahead fills=%d fillbytes=%d dups=%d refused=%d hits=%d hitbytes=%d misses=%d peakbuffers=%d peakbytes=%d borrow=%d\n",
          (int)_ctRAFills, (int)_slRAFillBytes, (int)_ctRAFillDups,
          (int)_ctRARefused, (int)_ctRAHits, (int)_slRAHitBytes,
          (int)_ctRAMisses, (int)_ctRAPeakBuffers, (int)_slRAPeakBytes, (int)_ctRABorrows);
}

// serve a read from a published buffer; FALSE = miss (stock path)
static BOOL Sam3DSRATryRead(INDEX iHandle, UBYTE *pub,
                            SLONG slStart, SLONG slLen)
{
  if (!_bRAActive) return FALSE;
  INDEX iSlot;
  UBYTE *pubData;
  SLONG slDataLen;
  BOOL bFirstHit = FALSE;
  char strHitEntry[256], strHitArchive[256];
  strHitEntry[0] = 0;
  strHitArchive[0] = 0;
  {
    Sam3DSRAGuard g;
    char strA[256], strE[256];
    Sam3DSRAKeyOf(iHandle, strA, strE);
    iSlot = Sam3DSRAFindLocked(strA, strE);
    if (iSlot < 0) {
      _ctRAMisses++;
      return FALSE;
    }
    Sam3DSRASlot &s = _aRASlots[iSlot];
    s.iRef++;
    pubData = s.pubData;
    slDataLen = s.slLen;
    bFirstHit = (_ctRAHits == 0);
    if (bFirstHit) {
      strcpy(strHitEntry, s.strEntry);
      strcpy(strHitArchive, s.strArchive);
    }
    _ctRAHits++;
    if (slStart < slDataLen) {
      _slRAHitBytes += Min(slLen, slDataLen - slStart);
    }
  }
  if (bFirstHit) {
    CPrintF("SAM3DS B23 RA first-hit entry=%s archive=%s\n",
            strHitEntry, strHitArchive);
  }
  // the copy runs outside the lock; the refcount pins the buffer
  if (slStart < slDataLen) {
    const SLONG slCopy = Min(slLen, slDataLen - slStart);
    if (slCopy > 0) {
      memcpy(pub, pubData + slStart, slCopy);
    }
  }
  {
    Sam3DSRAGuard g;
    Sam3DSRASlot &s = _aRASlots[iSlot];
    if (s.iRef > 0) s.iRef--;
    if (s.bDropped && s.iRef == 0 && s.bUsed) {
      Sam3DSRAFreeLocked(iSlot);
    }
  }
  return TRUE;
}
#endif // PLATFORM_3DS
// filenames of all archives
static CStaticStackArray<CTFileName> _afnmArchives;

// convert slashes to backslashes in a file path
void ConvertSlashes(char *p)
{
  while (*p!=0) {
    if (*p=='/') {
      *p = '\\';
    }
    p++;
  }
}

#define READ_ZIPFIELD(f, x) { fread(&x, sizeof(x), 1, f); BYTESWAP(x); }

// read directory of a zip archive and add all files in it to active set
void ReadZIPDirectory_t(CTFileName *pfnmZip)
{

  FILE *f = fopen(*pfnmZip, "rb");
  if (f==NULL) {
    ThrowF_t(TRANS("%s: Cannot open file (%s)"), (const char *) (CTString&)*pfnmZip, strerror(errno));
  }
  // start at the end of file, minus expected minimum overhead
  fseek(f, 0, SEEK_END);
  int iPos = ftell(f)-sizeof(SLONG)-sizeof(EndOfDir)+2;
  // do not search more than 128k (should be around 65k at most)
  int iMinPos = iPos-128*1024;
  if (iMinPos<0) {
    iMinPos = 0;
  }

  EndOfDir eod;
  BOOL bEODFound = FALSE;
  // while not at beginning
  for(; iPos>iMinPos; iPos--) {
    // read signature
    fseek(f, iPos, SEEK_SET);
    SLONG slSig;
    fread(&slSig, sizeof(slSig), 1, f);
    BYTESWAP(slSig);
    // if this is the sig
    if (slSig==SIGNATURE_EOD) {
      // read directory end
      READ_ZIPFIELD(f, eod.eod_swDiskNo);
      READ_ZIPFIELD(f, eod.eod_swDirStartDiskNo);
      READ_ZIPFIELD(f, eod.eod_swEntriesInDirOnThisDisk);
      READ_ZIPFIELD(f, eod.eod_swEntriesInDir);
      READ_ZIPFIELD(f, eod.eod_slSizeOfDir);
      READ_ZIPFIELD(f, eod.eod_slDirOffsetInFile);
      READ_ZIPFIELD(f, eod.eod_swCommentLength);

      // if multi-volume zip
      if (eod.eod_swDiskNo!=0||eod.eod_swDirStartDiskNo!=0
        ||eod.eod_swEntriesInDirOnThisDisk!=eod.eod_swEntriesInDir) {
        // fail
        ThrowF_t(TRANS("%s: Multi-volume zips are not supported"), (const char *) (CTString&)*pfnmZip);
      }                                                     
      // check against empty zips
      if (eod.eod_swEntriesInDir<=0) {
        // fail
        ThrowF_t(TRANS("%s: Empty zip"), (const char *) (CTString&)*pfnmZip);
      }                                                     
      // all ok
      bEODFound = TRUE;
      break;
    }
  }
  // if eod not found
  if (!bEODFound) {
    // fail
    ThrowF_t(TRANS("%s: Cannot find 'end of central directory'"), (const char *) (CTString&)*pfnmZip);
  }

  // check if the zip is from a mod
  BOOL bMod = 
    pfnmZip->HasPrefix(_fnmApplicationPath+"Mods\\") || 
    pfnmZip->HasPrefix(_fnmCDPath+"Mods\\");

  // go to the beginning of the central dir
  fseek(f, eod.eod_slDirOffsetInFile, SEEK_SET);
  INDEX ctFiles = 0;
  // for each file
  for (INDEX iFile=0; iFile<eod.eod_swEntriesInDir; iFile++) {
    // read the sig
    SLONG slSig;
    fread(&slSig, sizeof(slSig), 1, f);
    BYTESWAP(slSig);

    // if this is not the expected sig
    if (slSig!=SIGNATURE_FH) {
      // fail
      ThrowF_t(TRANS("%s: Wrong signature for 'file header' number %d'"), 
        (const char *) (CTString&)*pfnmZip, iFile);
    }
    // read its header
    FileHeader fh;
    READ_ZIPFIELD(f, fh.fh_swVersionMadeBy);
    READ_ZIPFIELD(f, fh.fh_swVersionToExtract);
    READ_ZIPFIELD(f, fh.fh_swGPBFlag);
    READ_ZIPFIELD(f, fh.fh_swCompressionMethod);
    READ_ZIPFIELD(f, fh.fh_swModFileTime);
    READ_ZIPFIELD(f, fh.fh_swModFileDate);
    READ_ZIPFIELD(f, fh.fh_slCRC32);
    READ_ZIPFIELD(f, fh.fh_slCompressedSize);
    READ_ZIPFIELD(f, fh.fh_slUncompressedSize);
    READ_ZIPFIELD(f, fh.fh_swFileNameLen);
    READ_ZIPFIELD(f, fh.fh_swExtraFieldLen);
    READ_ZIPFIELD(f, fh.fh_swFileCommentLen);
    READ_ZIPFIELD(f, fh.fh_swDiskNoStart);
    READ_ZIPFIELD(f, fh.fh_swInternalFileAttributes);
    READ_ZIPFIELD(f, fh.fh_swExternalFileAttributes);
    READ_ZIPFIELD(f, fh.fh_slLocalHeaderOffset);

    // read the filename
    const SLONG slMaxFileName = 512;
    char strBuffer[slMaxFileName+1];
    memset(strBuffer, 0, sizeof(strBuffer));
    if (fh.fh_swFileNameLen>slMaxFileName) {
      ThrowF_t(TRANS("%s: Too long filepath in zip"), (const char *) (CTString&)*pfnmZip);
    }
    if (fh.fh_swFileNameLen<=0) {
      ThrowF_t(TRANS("%s: Invalid filepath length in zip"), (const char *) (CTString&)*pfnmZip);
    }
    fread(strBuffer, fh.fh_swFileNameLen, 1, f);

    // skip eventual comment and extra fields
    if (fh.fh_swFileCommentLen+fh.fh_swExtraFieldLen>0) {
      fseek(f, fh.fh_swFileCommentLen+fh.fh_swExtraFieldLen, SEEK_CUR);
    }

    // if the file is directory
    if (strBuffer[strlen(strBuffer)-1]=='/') {
      // check size
      if (fh.fh_slUncompressedSize!=0
        ||fh.fh_slCompressedSize!=0) {
        ThrowF_t(TRANS("%s/%s: Invalid directory"), 
          (const char *) (CTString&)*pfnmZip, strBuffer);
      }

    // if the file is real file
    } else {
      ctFiles++;
      // convert filename
      ConvertSlashes(strBuffer);
      // create a new entry
      CZipEntry &ze = _azeFiles.Push();
      // remember the file's data
      ze.ze_fnm = CTString(strBuffer);
      ze.ze_pfnmArchive = pfnmZip;
      ze.ze_slCompressedSize = fh.fh_slCompressedSize;
      ze.ze_slUncompressedSize = fh.fh_slUncompressedSize;
      ze.ze_slDataOffset = fh.fh_slLocalHeaderOffset;
      ze.ze_ulCRC = fh.fh_slCRC32;
      ze.ze_bMod = bMod;
      // check for compressopn
      if (fh.fh_swCompressionMethod==0) {
        ze.ze_bStored = TRUE;
      } else if (fh.fh_swCompressionMethod==8) {
        ze.ze_bStored = FALSE;
      } else {
        ThrowF_t(TRANS("%s/%s: Only 'deflate' compression is supported"),
          (const char *) (CTString&)*ze.ze_pfnmArchive,
          (const char *) ze.ze_fnm);
      }
    }
  }

  // if error reading
  if (ferror(f)) {
    // fail
    ThrowF_t(TRANS("%s: Error reading central directory"), (const char *) (CTString&)*pfnmZip);
  }

  // report that file was read
  CPrintF(TRANSV("  %s: %d files\n"), (const char *) (CTString&)*pfnmZip, ctFiles++);
}

// add one zip archive to current active set
void UNZIPAddArchive(const CTFileName &fnm)
{
  // remember its filename
  CTFileName &fnmNew = _afnmArchives.Push();
  fnmNew = fnm;
} 

// read directory of an archive
void ReadOneArchiveDir_t(CTFileName &fnm)
{
  // remember current number of files
  INDEX ctOrgFiles = _azeFiles.Count();

  // try to
  try {
    // read the directory and add all files
    ReadZIPDirectory_t(&fnm);
  // if failed
  } catch (char *) {
    // if some files were added
    if (ctOrgFiles<_azeFiles.Count()) {
      // remove them
      if (ctOrgFiles==0) {
        _azeFiles.PopAll();
      } else {
        _azeFiles.PopUntil(ctOrgFiles-1);
      }
    }
    // cascade the error
    throw;
  }
}

int qsort_ArchiveCTFileName_reverse(const void *elem1, const void *elem2 )
{                   
  // get the filenames
  const CTFileName &fnm1 = *(CTFileName *)elem1;
  const CTFileName &fnm2 = *(CTFileName *)elem2;
  // find if any is in a mod or on CD
  BOOL bMod1 = fnm1.HasPrefix(_fnmApplicationPath+"Mods\\");
  BOOL bCD1 = fnm1.HasPrefix(_fnmCDPath);
  BOOL bModCD1 = fnm1.HasPrefix(_fnmCDPath+"Mods\\");
  BOOL bMod2 = fnm2.HasPrefix(_fnmApplicationPath+"Mods\\");
  BOOL bCD2 = fnm2.HasPrefix(_fnmCDPath);
  BOOL bModCD2 = fnm2.HasPrefix(_fnmCDPath+"Mods\\");

  // calculate priorities based on location of gro file
  INDEX iPriority1 = 0;
  if (bMod1) {
    iPriority1 = 3;
  } else if (bModCD1) {
    iPriority1 = 2;
  } else if (bCD1) {
    iPriority1 = 0;
  } else {
    iPriority1 = 1;
  }

  INDEX iPriority2 = 0;
  if (bMod2) {
    iPriority2 = 3;
  } else if (bModCD2) {
    iPriority2 = 2;
  } else if (bCD2) {
    iPriority2 = 0;
  } else {
    iPriority2 = 1;
  }

  // find sorting order
  if (iPriority1<iPriority2) {
    return +1;
  } else if (iPriority1>iPriority2) {
    return -1;
  } else {
    return -stricmp(fnm1, fnm2);
  }
}
#ifdef PLATFORM_3DS
// The original archive array is kept in mount/override order. Build
// a small sorted index beside it, and break equal-name ties by that
// original order so case variants, patches and mods resolve exactly
// as in the original linear scan.
static INDEX *azNameOrder=nullptr;
static INDEX azIndexedCount=0;
static void BuildZipNameOrder()
{
  const INDEX count=_azeFiles.Count();
  if (count<=0 || count>65536) return;
  INDEX *keys=(INDEX*)malloc((size_t)count*sizeof(*keys));
  if (!keys) return;
  for(INDEX i=0;i<count;++i) keys[i]=i;
  std::sort(keys,keys+count,[](INDEX a,INDEX b) {
    const int rel=stricmp(_azeFiles[a].ze_fnm,_azeFiles[b].ze_fnm);
    return rel!=0 ? rel<0 : a<b;
  });
  azNameOrder=keys;
  azIndexedCount=count;
  CPrintF("SAM3DS ZIPINDEX entries=%d bytes=%u\n",(int)count,
          (unsigned)(count*sizeof(*keys)));
}
#endif
// read directories of all currently added archives, in reverse alphabetical order
void UNZIPReadDirectoriesReverse_t(void)
{
  // if no archives
  if (_afnmArchives.Count()==0) {
    // do nothing
    return;
  }

#ifdef PLATFORM_3DS
  // The directories are initialized before workers may open streams.
  free(azNameOrder);
  azNameOrder=nullptr;
  azIndexedCount=0;
#endif
  // sort the archive filenames reversely
  qsort(&_afnmArchives[0], _afnmArchives.Count(), sizeof(CTFileName), 
    qsort_ArchiveCTFileName_reverse);

  CTString strAllErrors = "";
  // for each archive
  for (INDEX iArchive=0; iArchive<_afnmArchives.Count(); iArchive++) {
    //try to
    try {
      // read its directory
      ReadOneArchiveDir_t(_afnmArchives[iArchive]);
    // if failed
    } catch (char *strError) {
      // remember the error
      strAllErrors += strError;
      strAllErrors += "\n";
    }
  }

#ifdef PLATFORM_3DS
  BuildZipNameOrder();
#endif
  // if there were errors
  if (strAllErrors!="") {
    // report them
    ThrowF_t("%s", (const char *) strAllErrors);
  }
}

INDEX UNZIPGetFileIndex(const CTFileName &fnm);

// check if a zip file entry exists
BOOL UNZIPFileExists(const CTFileName &fnm)
{
  return UNZIPGetFileIndex(fnm)>=0;
}

// enumeration for all files in all zips
INDEX UNZIPGetFileCount(void)
{
  return _azeFiles.Count();
}
const CTFileName &UNZIPGetFileAtIndex(INDEX i)
{
  return _azeFiles[i].ze_fnm;
}

BOOL UNZIPIsFileAtIndexMod(INDEX i)
{
  return _azeFiles[i].ze_bMod;
}

// get index of a file (-1 for no file)
INDEX UNZIPGetFileIndex(const CTFileName &fnm)
{
#ifdef PLATFORM_3DS
  if (azNameOrder && azIndexedCount==_azeFiles.Count()) {
    auto *const end=azNameOrder+azIndexedCount;
    auto *const it=std::lower_bound(azNameOrder,end,fnm,
      [](INDEX idx,const CTFileName &want) { return stricmp(_azeFiles[idx].ze_fnm,want)<0; });
    return it!=end && _azeFiles[*it].ze_fnm==fnm ? *it : -1;
  }
#endif
  // for each file
  for(INDEX iFile=0; iFile<_azeFiles.Count(); iFile++) {
    // if it is that one
    if (_azeFiles[iFile].ze_fnm == fnm) {
      return iFile;
    }
  }
  return -1;
}

// get info on a zip file entry
void UNZIPGetFileInfo(INDEX iHandle, CTFileName &fnmZip, 
  SLONG &slOffset, SLONG &slSizeCompressed, SLONG &slSizeUncompressed, 
  BOOL &bCompressed)
{
  // check handle number
  if(iHandle<0 || iHandle>=_azhHandles.Count()) {
    ASSERT(FALSE);
    return;
  }
  // get the handle
  CZipHandle &zh = _azhHandles[iHandle];
  // check the handle
  if (!zh.zh_bOpen) {
    ASSERT(FALSE);
    return;
  }

  // get parameters
  fnmZip = *zh.zh_zeEntry.ze_pfnmArchive;
  bCompressed = !zh.zh_zeEntry.ze_bStored;
  slOffset = zh.zh_zeEntry.ze_slDataOffset;
  slSizeCompressed = zh.zh_zeEntry.ze_slCompressedSize;
  slSizeUncompressed = zh.zh_zeEntry.ze_slUncompressedSize;
}

// open a zip file entry for reading
INDEX UNZIPOpen_t(const CTFileName &fnm)
{
  const INDEX zipIndex=UNZIPGetFileIndex(fnm);
  CZipEntry *pze=zipIndex>=0 ? &_azeFiles[zipIndex] : NULL;

  // if not found
  if (pze==NULL) {
    // fail
    ThrowF_t(TRANS("File not found: %s"), (const char *) (const CTString&)fnm);
  }

  // SAM3DS B21 (patch 28): slot allocation through open completion
  // is one critical section (see the lock's comment above).
  Sam3DSZipGuard sam3ds_zipGuard;

  // for each existing handle
  BOOL bHandleFound = FALSE;
  INDEX iHandle;
  for (iHandle=1; iHandle<_azhHandles.Count(); iHandle++) {
    // if unused
    if (!_azhHandles[iHandle].zh_bOpen) {
      // use that one
      bHandleFound = TRUE;
      break;
    }
  }
  // if no free handle found
  if (!bHandleFound) {
    // create a new one
    iHandle = _azhHandles.Count();
    _azhHandles.Push(1);
  }
  
  // get the handle
  CZipHandle &zh = _azhHandles[iHandle];
  ASSERT(!zh.zh_bOpen);
  zh.zh_zeEntry = *pze;

  // open zip archive for reading
#ifdef PLATFORM_3DS
  zh.zh_fFile=Sam3DSZipTakeFile(pze->ze_pfnmArchive);
#else
  zh.zh_fFile=fopen(*pze->ze_pfnmArchive,"rb");
#endif
  // if failed to open it
  if (zh.zh_fFile==NULL) {
    // clear the handle
    zh.Clear();
    // fail
    ThrowF_t(TRANS("Cannot open '%s': %s"), (const char *) (const CTString&)*pze->ze_pfnmArchive,
      strerror(errno));
  }
  // seek to the local header of the entry
  fseek(zh.zh_fFile, zh.zh_zeEntry.ze_slDataOffset, SEEK_SET);
  // read the sig
  SLONG slSig;
  fread(&slSig, sizeof(slSig), 1, zh.zh_fFile);
  BYTESWAP(slSig);
  // if this is not the expected sig
  if (slSig!=SIGNATURE_LFH) {
    // fail
    ThrowF_t(TRANS("%s/%s: Wrong signature for 'local file header'"), 
      (const char *) (CTString&)*zh.zh_zeEntry.ze_pfnmArchive, (const char *) zh.zh_zeEntry.ze_fnm);
  }
  // read the header
  LocalFileHeader lfh;
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_swVersionToExtract);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_swGPBFlag);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_swCompressionMethod);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_swModFileTime);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_swModFileDate);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_slCRC32);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_slCompressedSize);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_slUncompressedSize);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_swFileNameLen);
  READ_ZIPFIELD(zh.zh_fFile, lfh.lfh_swExtraFieldLen);

  // determine exact compressed data position
  zh.zh_zeEntry.ze_slDataOffset = 
    ftell(zh.zh_fFile)+lfh.lfh_swFileNameLen+lfh.lfh_swExtraFieldLen;
  // seek there
  fseek(zh.zh_fFile, zh.zh_zeEntry.ze_slDataOffset, SEEK_SET);

  // allocate buffers
  zh.zh_pubBufIn  = (UBYTE*)AllocMemory(BUF_SIZE);

  // initialize zlib stream
  // SAM3DS B36 (patch 43, I3): per-handle lock (audit row 2). Held
  // only across the field setup + inflateInit2 below; the error
  // path unlocks explicitly before the throw.
  LightLock_Lock(&zh.zh_lockSelf);
  zh.zh_zstream.next_out  = NULL;
  zh.zh_zstream.avail_out = 0;
  zh.zh_zstream.next_in   = NULL;
  zh.zh_zstream.avail_in  = 0;
  zh.zh_zstream.zalloc = (alloc_func)Z_NULL;
  zh.zh_zstream.zfree = (free_func)Z_NULL;
  int err = inflateInit2(&zh.zh_zstream, -15);  // 32k windows
  LightLock_Unlock(&zh.zh_lockSelf);   // SAM3DS B36 (patch 43, I3)
  // if failed
  if (err!=Z_OK) {
    // clean up what is possible
    FreeMemory(zh.zh_pubBufIn );
    zh.zh_pubBufIn  = NULL;
    fclose(zh.zh_fFile);
    zh.zh_fFile = NULL;
    // throw error
    zh.ThrowZLIBError_t(err, TRANS("Cannot init inflation"));
  }

  // return the handle successfully
  zh.zh_bOpen = TRUE;
  return iHandle;
}

// get uncompressed size of a file
SLONG UNZIPGetSize(INDEX iHandle)
{
  // check handle number
  if(iHandle<0 || iHandle>=_azhHandles.Count()) {
    ASSERT(FALSE);
    return 0;
  }
  // get the handle
  CZipHandle &zh = _azhHandles[iHandle];
  // check the handle
  if (!zh.zh_bOpen) {
    ASSERT(FALSE);
    return 0;
  }

  return zh.zh_zeEntry.ze_slUncompressedSize;
}

// get CRC of a file
ULONG UNZIPGetCRC(INDEX iHandle)
{
  // check handle number
  if(iHandle<0 || iHandle>=_azhHandles.Count()) {
    ASSERT(FALSE);
    return 0;
  }
  // get the handle
  CZipHandle &zh = _azhHandles[iHandle];
  // check the handle
  if (!zh.zh_bOpen) {
    ASSERT(FALSE);
    return 0;
  }

  return zh.zh_zeEntry.ze_ulCRC;
}

/* SAM3DS B36 (patch 43, I1 section 5.1 + I3): the inflate counter
 * split and the per-handle lock guard. Three accumulators price
 * UNZIPReadBlock_t's compressed path as decode (inside inflate()),
 * refill (inside fread of compressed input) and lockwait (waiting
 * for the per-handle lock) -- printed by Sam3DSPrintInflateSplit.
 * The thread-local pair feeds the obtain-split instrumentation
 * (load-obtain-split-spec hook 2): the calling thread's last-call
 * inflate/read tick split, read and reset by ObtainSplit. */
#ifdef PLATFORM_3DS
static unsigned long long sam3ds_ullInflDecodeTicks = 0;
static unsigned long long sam3ds_ullInflRefillTicks = 0;
static unsigned long long sam3ds_ullInflLockWaitTicks = 0;
/* SAM3DS B36 (patch 43, L2 correction): THREADLOCAL is a plain
 * global on this platform (ThreadLocalStorage.h), so a single
 * shared pair would smear the three load threads' splits into
 * each other and the obtain-split's per-thread deltas could
 * wrap. The pair is keyed by libctru thread handle instead --
 * a fixed table of 8 slots, claimed on first use. The timed
 * wrappers below add through the same lookup. */
struct Sam3DSZipTlsSlot {
  Thread thr;
  unsigned long long ullInflate;
  unsigned long long ullRead;
};
static Sam3DSZipTlsSlot sam3ds_aZipTls[8];
static Sam3DSZipTlsSlot *Sam3DSZipTlsForCurrent( void )
{
  const Thread thrMe = threadGetCurrent();
  INDEX i;
  for( i=0; i<8; i++) {
    if( sam3ds_aZipTls[i].thr == thrMe) return &sam3ds_aZipTls[i];
  }
  for( i=0; i<8; i++) {
    if( sam3ds_aZipTls[i].thr == NULL) {
      sam3ds_aZipTls[i].thr = thrMe;
      return &sam3ds_aZipTls[i];
    }
  }
  return NULL;
}
void Sam3DSTlsUnzipSplit( unsigned long long *pullInflate,
                          unsigned long long *pullRead, BOOL bReset )
{
  Sam3DSZipTlsSlot *pSlot = Sam3DSZipTlsForCurrent();
  if( pullInflate != NULL) *pullInflate = (pSlot!=NULL) ? pSlot->ullInflate : 0;
  if( pullRead != NULL) *pullRead = (pSlot!=NULL) ? pSlot->ullRead : 0;
  if( bReset && pSlot!=NULL) { pSlot->ullInflate = 0; pSlot->ullRead = 0; }
}
void Sam3DSPrintInflateSplit( const char *strTag )
{
  CPrintF( "SAM3DS B36 INFLATESPLIT tag=%s decode_ms=%d refill_ms=%d lockwait_ms=%d\n",
           (strTag != NULL) ? strTag : "?",
           (int)((sam3ds_ullInflDecodeTicks * 1000ULL) / (unsigned long long)SYSCLOCK_ARM11),
           (int)((sam3ds_ullInflRefillTicks * 1000ULL) / (unsigned long long)SYSCLOCK_ARM11),
           (int)((sam3ds_ullInflLockWaitTicks * 1000ULL) / (unsigned long long)SYSCLOCK_ARM11));
}
/* SAM3DS B49 (patch 56, item 5): LOAD TIME. Every refill read a full
 * BUF_SIZE (128 KB) from the GRO, whatever the entry's size. A level
 * opens ~1,500 entries, most far smaller than 128 KB compressed, so
 * level 1 read roughly 190 MB off the SD card to use about a quarter
 * of it (B47: refill_ms=45513 of the load, decode only 4827). Read
 * only what is left of THIS entry's compressed data: total_in counts
 * the bytes zlib has consumed since the entry start (inflateReset on
 * every rewind), and a refill only happens with avail_in==0. */
static SLONG Sam3DSRefillLen( const CZipHandle &zh)
{
  const SLONG slLeft = zh.zh_zeEntry.ze_slCompressedSize - (SLONG)zh.zh_zstream.total_in;
  if( slLeft<=0) return 1024;          // defensive: let zlib see the stream end
  return (slLeft < BUF_SIZE) ? slLeft : BUF_SIZE;
}
struct Sam3DSHandleGuard {
  CZipHandle &zh;
  Sam3DSHandleGuard( CZipHandle &_zh ) : zh(_zh) {
    const unsigned long long ullT0 = (unsigned long long)svcGetSystemTick();
    LightLock_Lock(&zh.zh_lockSelf);
    __sync_fetch_and_add( &sam3ds_ullInflLockWaitTicks,
                          (unsigned long long)svcGetSystemTick() - ullT0);
  }
  ~Sam3DSHandleGuard() { LightLock_Unlock(&zh.zh_lockSelf); }
};
#define SAM3DS_ZIP_TIMED_FREAD( dest, len, f ) \
  Sam3DSZipFreadTimed( (dest), (len), (f) )
static SLONG Sam3DSZipFreadTimed( UBYTE *pubDest, SLONG slLen, FILE *fFile )
{
  const unsigned long long ullT0 = (unsigned long long)svcGetSystemTick();
  const SLONG slRead = (SLONG)fread( pubDest, 1, (size_t)slLen, fFile);
  const unsigned long long ullDt = (unsigned long long)svcGetSystemTick() - ullT0;
  __sync_fetch_and_add( &sam3ds_ullInflRefillTicks, ullDt);
  Sam3DSZipTlsSlot *pSlot = Sam3DSZipTlsForCurrent();
  if( pSlot!=NULL) pSlot->ullRead += ullDt;
  return slRead;
}
static int Sam3DSZipInflateTimed( z_stream *pzs, int iFlush, CZipHandle &zh )
{
  const unsigned long long ullT0 = (unsigned long long)svcGetSystemTick();
  const int ierr = inflate( pzs, iFlush);
  const unsigned long long ullDt = (unsigned long long)svcGetSystemTick() - ullT0;
  __sync_fetch_and_add( &sam3ds_ullInflDecodeTicks, ullDt);
  Sam3DSZipTlsSlot *pSlot = Sam3DSZipTlsForCurrent();
  if( pSlot!=NULL) pSlot->ullInflate += ullDt;
  (void)zh;
  return ierr;
}
#else
void Sam3DSPrintInflateSplit( const char *strTag ) { (void)strTag; }
#endif

#ifdef PLATFORM_3DS
BOOL Sam3DSZipIsStored(INDEX handle)
{
  return handle>=0 && handle<_azhHandles.Count()
    && _azhHandles[handle].zh_bOpen && _azhHandles[handle].zh_zeEntry.ze_bStored;
}

void Sam3DSZipReadStoredExact_t(INDEX handle, UBYTE *dst, SLONG at, SLONG count)
{
  if (!Sam3DSZipIsStored(handle)) {
    ThrowF_t(TRANS("Invalid stored archive entry"));
  }
  CZipHandle &zh=_azhHandles[handle];
  const auto &entry=zh.zh_zeEntry;
  const long long pos=(long long)entry.ze_slDataOffset+at;
  if (at<0 || count<0 || at>entry.ze_slUncompressedSize
      || count>entry.ze_slUncompressedSize-at || pos<0
      || pos+count>0x7fffffffLL) {
    ThrowF_t(TRANS("Invalid stored archive offset"));
  }
  // A CTFileStream has exclusive use of its handle and stdio cursor.
  if (ftell(zh.zh_fFile)!=(long)pos && fseek(zh.zh_fFile,(long)pos,SEEK_SET)!=0) {
    ThrowF_t(TRANS("Cannot seek in stored archive entry"));
  }
  const SLONG read=Sam3DSZipFreadTimed(dst,count,zh.zh_fFile);
  if (read!=count) {
    ThrowF_t(TRANS("Cannot read full stored archive entry"));
  }
  Sam3DSIONoteRead(read);
}
#endif

// Read a block from ZIP; the checked variant serves evictable
// archive pages and must not publish a partial read as usable data.
#ifdef PLATFORM_3DS
template<bool checked>
static void Sam3DSUnzipReadBlock_t(INDEX iHandle, UBYTE *pub, SLONG slStart, SLONG slLen)
#else
void UNZIPReadBlock_t(INDEX iHandle, UBYTE *pub, SLONG slStart, SLONG slLen)
#endif
{
  // check handle number
  if(iHandle<0 || iHandle>=_azhHandles.Count()) {
    ASSERT(FALSE);
    return;
  }
  // get the handle
  CZipHandle &zh = _azhHandles[iHandle];
  // check the handle
  if (!zh.zh_bOpen) {
    ASSERT(FALSE);
    return;
  }

#ifdef PLATFORM_3DS
  if constexpr (checked) {
    const SLONG size=zh.zh_zeEntry.ze_slUncompressedSize;
    if (zh.zh_zeEntry.ze_bStored || !pub || slStart<0 || slLen<0
        || slStart>size || slLen>size-slStart)
      ThrowF_t(TRANS("Invalid compressed archive window request"));
    if (!slLen) return;
  }
#endif
  // if behind the end of file
  if (slStart>=zh.zh_zeEntry.ze_slUncompressedSize) {
    // do nothing
    return;
  }

  // clamp length to end of the entry data
  slLen = Min(slLen, zh.zh_zeEntry.ze_slUncompressedSize-slStart);

#ifdef PLATFORM_3DS
  // SAM3DS B23 (patch 30): readahead cache -- a published buffer
  // serves this read by memcpy, with no zip lock and no inflate.
  // A miss falls through to the stock paths below, byte-for-byte.
  if (Sam3DSRATryRead(iHandle, pub, slStart, slLen)) {
    return;
  }
#endif

  // if not compressed
  if (zh.zh_zeEntry.ze_bStored) {
    // just read from file
    fseek(zh.zh_fFile, zh.zh_zeEntry.ze_slDataOffset+slStart, SEEK_SET);
    fread(pub, 1, slLen, zh.zh_fFile);
    return;
  }

  // SAM3DS B36 (patch 43, I3): the global zip_csLock is gone from
  // this path; the guard takes only THIS handle's lock (audit
  // row 3). RAII so the throw/return paths below cannot leak it.
#ifdef PLATFORM_3DS
  Sam3DSHandleGuard sam3ds_handleGuard(zh);
#else
  CTSingleLock slZip(&zip_csLock, TRUE);
#endif

  // if behind the current pointer
  if (slStart<zh.zh_zstream.total_out) {
    // reset the zlib stream to beginning
#ifdef PLATFORM_3DS
    const int resetResult=inflateReset(&zh.zh_zstream);
    if constexpr (checked) {
      if (resetResult!=Z_OK) zh.ThrowZLIBError_t(resetResult,TRANS("Cannot reset compressed archive window"));
    }
#else
    inflateReset(&zh.zh_zstream);
#endif
    zh.zh_zstream.avail_in = 0;
    zh.zh_zstream.next_in = NULL;
    // seek to start of zip entry data inside archive
    const int seekResult=fseek(zh.zh_fFile, zh.zh_zeEntry.ze_slDataOffset, SEEK_SET);
#ifdef PLATFORM_3DS
    if constexpr (checked) {
      if (seekResult!=0) ThrowF_t(TRANS("Cannot seek in compressed archive entry"));
    }
#else
    (void)seekResult;
#endif
  }

  // while ahead of the current pointer
  while (slStart>zh.zh_zstream.total_out) {
    // if zlib has no more input
    while(zh.zh_zstream.avail_in==0) {
      // read more to it
#ifdef PLATFORM_3DS
      if constexpr (checked) {
        if (zh.zh_zstream.total_in >= (unsigned long)zh.zh_zeEntry.ze_slCompressedSize)
          break; // Allow zlib to drain buffered output without new input.
      }
      SLONG slRead = Sam3DSZipFreadTimed( zh.zh_pubBufIn, Sam3DSRefillLen(zh), zh.zh_fFile);
#else
      SLONG slRead = fread(zh.zh_pubBufIn, 1, BUF_SIZE, zh.zh_fFile);
#endif
      Sam3DSIONoteRead(slRead);  // SAM3DS B21 telemetry (Memory.cpp)
      if (slRead<=0) {
#ifdef PLATFORM_3DS
        if constexpr (checked) ThrowF_t(TRANS("Short read in compressed archive entry"));
#endif
        return;
      }
      // tell zlib that there is more to read
      zh.zh_zstream.next_in = zh.zh_pubBufIn;
      zh.zh_zstream.avail_in  = slRead;
    }
    // read dummy data from the output
    #define DUMMY_SIZE 256
    UBYTE aubDummy[DUMMY_SIZE];
    // decode to output (SAM3DS B36, I1: Z_NO_FLUSH in the block-read loop)
    zh.zh_zstream.avail_out = Min(SLONG(slStart-zh.zh_zstream.total_out), SLONG(DUMMY_SIZE));
    zh.zh_zstream.next_out = aubDummy;
#ifdef PLATFORM_3DS
    const unsigned long ulInBefore = zh.zh_zstream.total_in;
    const unsigned long ulOutBefore = zh.zh_zstream.total_out;
    int ierr = Sam3DSZipInflateTimed(&zh.zh_zstream, Z_NO_FLUSH, zh);
    // Z_NO_FLUSH may report Z_BUF_ERROR for a call that consumed
    // input into the window without emitting yet; that is progress,
    // not an error. No progress + BUF_ERROR stays an error.
    if (ierr==Z_BUF_ERROR
        && (zh.zh_zstream.total_in!=ulInBefore
            || zh.zh_zstream.total_out!=ulOutBefore)) {
      ierr = Z_OK;
    }
#else
    int ierr = inflate(&zh.zh_zstream, Z_NO_FLUSH);
#endif
#ifdef PLATFORM_3DS
    if constexpr (checked) {
      if ((ierr==Z_STREAM_END && slStart>zh.zh_zstream.total_out)
          || (zh.zh_zstream.total_in==ulInBefore && zh.zh_zstream.total_out==ulOutBefore))
        ThrowF_t(TRANS("Compressed archive seek ended before requested position"));
    }
#endif
    if (ierr!=Z_OK && ierr!=Z_STREAM_END) {
      zh.ThrowZLIBError_t(ierr, TRANS("Error seeking in zip"));
    }
  }

  // if not streaming continuously
  if (slStart!=zh.zh_zstream.total_out) {
    // this should not happen
#ifdef PLATFORM_3DS
    if constexpr (checked) ThrowF_t(TRANS("Compressed archive seek produced the wrong position"));
#endif
    ASSERT(FALSE);
    // read empty
    memset(pub, 0, slLen);
    return;
  }

  // set zlib for writing to the block
  zh.zh_zstream.avail_out = slLen;
  zh.zh_zstream.next_out = pub;

  // while there is something to write to given block
  while (zh.zh_zstream.avail_out>0) {
    // if zlib has no more input
    while(zh.zh_zstream.avail_in==0) {
      // read more to it
#ifdef PLATFORM_3DS
      if constexpr (checked) {
        if (zh.zh_zstream.total_in >= (unsigned long)zh.zh_zeEntry.ze_slCompressedSize)
          break; // Allow zlib to drain buffered output without new input.
      }
      SLONG slRead = Sam3DSZipFreadTimed( zh.zh_pubBufIn, Sam3DSRefillLen(zh), zh.zh_fFile);
#else
      SLONG slRead = fread(zh.zh_pubBufIn, 1, BUF_SIZE, zh.zh_fFile);
#endif
      Sam3DSIONoteRead(slRead);  // SAM3DS B21 telemetry (Memory.cpp)
      if (slRead<=0) {
#ifdef PLATFORM_3DS
        if constexpr (checked) ThrowF_t(TRANS("Short read in compressed archive entry"));
#endif
        return;
      }
      // tell zlib that there is more to read
      zh.zh_zstream.next_in = zh.zh_pubBufIn;
      zh.zh_zstream.avail_in  = slRead;
    }
    // decode to output (SAM3DS B36, I1: Z_NO_FLUSH)
#ifdef PLATFORM_3DS
    const unsigned long ulInBefore = zh.zh_zstream.total_in;
    const unsigned long ulOutBefore = zh.zh_zstream.total_out;
    int ierr = Sam3DSZipInflateTimed(&zh.zh_zstream, Z_NO_FLUSH, zh);
    // Z_NO_FLUSH may report Z_BUF_ERROR for a call that consumed
    // input into the window without emitting yet; that is progress,
    // not an error. No progress + BUF_ERROR stays an error.
    if (ierr==Z_BUF_ERROR
        && (zh.zh_zstream.total_in!=ulInBefore
            || zh.zh_zstream.total_out!=ulOutBefore)) {
      ierr = Z_OK;
    }
#else
    int ierr = inflate(&zh.zh_zstream, Z_NO_FLUSH);
#endif
#ifdef PLATFORM_3DS
    if constexpr (checked) {
      if (zh.zh_zstream.avail_out>0 &&
          (ierr==Z_STREAM_END ||
           (zh.zh_zstream.total_in==ulInBefore && zh.zh_zstream.total_out==ulOutBefore))) {
        ThrowF_t(TRANS("Compressed archive window could not fill the requested block"));
      }
    }
#endif
    if (ierr!=Z_OK && ierr!=Z_STREAM_END) {
      zh.ThrowZLIBError_t(ierr, TRANS("Error reading from zip"));
    }
  }
}

#ifdef PLATFORM_3DS
void UNZIPReadBlock_t(INDEX handle,UBYTE *dst,SLONG at,SLONG count)
{
  Sam3DSUnzipReadBlock_t<false>(handle,dst,at,count);
}
void Sam3DSZipReadDeflateExact_t(INDEX handle,UBYTE *dst,SLONG at,SLONG count)
{
  if (handle<0 || handle>=_azhHandles.Count() || !_azhHandles[handle].zh_bOpen)
    ThrowF_t(TRANS("Invalid compressed archive handle"));
  Sam3DSUnzipReadBlock_t<true>(handle,dst,at,count);
}
#endif

// close a zip file entry
void UNZIPClose(INDEX iHandle)
{
  // SAM3DS B21 (patch 28): handle-table lock (see UNZIPOpen_t).
  Sam3DSZipGuard sam3ds_zipGuard;
  // check handle number
  if(iHandle<0 || iHandle>=_azhHandles.Count()) {
    ASSERT(FALSE);
    return;
  }
  // get the handle
  CZipHandle &zh = _azhHandles[iHandle];
  // check the handle
  if (!zh.zh_bOpen) {
    ASSERT(FALSE);
    return;
  }
  // clear it
#ifdef PLATFORM_3DS
  Sam3DSZipOfferFile(zh);
#endif
  zh.Clear();
}
