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

#ifndef SE_INCL_UNZIP_H
#define SE_INCL_UNZIP_H
#ifdef PRAGMA_ONCE
  #pragma once
#endif

// add one zip archive to current active set
void UNZIPAddArchive(const CTFileName &fnm);
// read directories of all currently added archives, in reverse alphabetical order
void UNZIPReadDirectoriesReverse_t(void);
// check if a zip file entry exists
BOOL UNZIPFileExists(const CTFileName &fnm);
// open a zip file entry for reading
INDEX UNZIPOpen_t(const CTFileName &fnm);
// get uncompressed size of a file
SLONG UNZIPGetSize(INDEX iHandle);
// get CRC of a file
ULONG UNZIPGetCRC(INDEX iHandle);
// read a block from zip file
void UNZIPReadBlock_t(INDEX iHandle, UBYTE *pub, SLONG slStart, SLONG slLen);
// close a zip file entry
void UNZIPClose(INDEX iHandle);
// get info on a zip file entry
void UNZIPGetFileInfo(INDEX iHandle, CTFileName &fnmZip,
  SLONG &slOffset, SLONG &slSizeCompressed, SLONG &slSizeUncompressed, 
  BOOL &bCompressed);
// enumeration for all files in all zips
INDEX UNZIPGetFileCount(void);
const CTFileName &UNZIPGetFileAtIndex(INDEX i);

// get index of a file (-1 for no file)
INDEX UNZIPGetFileIndex(const CTFileName &fnm);
// check if a file is from a mod's zip
BOOL UNZIPIsFileAtIndexMod(INDEX i);

#ifdef PLATFORM_3DS
/* SAM3DS B23 (patch 30): readahead cache for the parallel preload.
 * ParallelPreload's producer fills fully-inflated entry contents
 * ahead of the ordered consume; UNZIPReadBlock_t serves a read from
 * a published buffer instead of re-taking the global zip lock and
 * re-inflating. Buffers are immutable once published and refcounted,
 * so a drop never frees a buffer mid-copy. All functions are no-ops
 * (reads always miss) outside a preload window. See Unzip.cpp. */
// open a window: bracket = max published buffers / max published bytes
void Sam3DSRAWindowBegin(INDEX ctMaxBuffers, SLONG slMaxBytes);
// SAM3DS B24 (patch 31): a fill's malloc failed -- count it and
// halve the live window byte cap (floor 2 MB). Published buffers
// are malloc-owned (ParRAFillOne allocates with malloc, not the
// fatal-on-OOM engine allocator) and are freed with free().
void Sam3DSRANoteOOM(void);
INDEX Sam3DSRAShrinkCount(void);
INDEX Sam3DSRAOOMSkips(void);
// close the window: drop every remaining buffer, deactivate
void Sam3DSRAWindowEnd(void);
// is this handle's entry already published?
BOOL Sam3DSRAHandleCached(INDEX iHandle);
// would a buffer of slLen fit the bracket right now?
BOOL Sam3DSRAHasRoom(SLONG slLen);
// publish pubData (takes ownership) as iHandle's entry content;
// returns a drop token, or -1 if refused (bracket full / duplicate)
INDEX Sam3DSRAPublish(INDEX iHandle, UBYTE *pubData, SLONG slLen);
// release a published buffer by token (frees once unreferenced)
void Sam3DSRADrop(INDEX iToken);
// Borrow the immutable complete entry without a second allocation.
UBYTE *Sam3DSRABorrow(INDEX iHandle, SLONG bytes, INDEX &token);
void Sam3DSRARelease(INDEX token);
// print the window statistics line (SAM3DS B23 PARLOAD readahead ...)
void Sam3DSRAPrintStats(void);
#endif


#endif  /* include-once check. */

