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

#include <Engine/Base/Stream.h>

#include <Engine/Templates/DynamicContainer.cpp>

#ifdef PLATFORM_3DS
// SAM3DS B21 (patch 28): parallel-preload stock synchronisation.
#include <Engine/Base/ParallelPreload.h>
// SAM3DS B36 (patch 43, L2): the pass-2 obtain split. The kind
// resolves by overload on this TU's TYPE (see ObtainSplit.h).
#include <Engine/Base/ObtainSplit.h>
#endif

/*
 * Default constructor.
 */

CStock_TYPE::CStock_TYPE(void)
{
  st_ntObjects.SetAllocationParameters(50, 2, 2);
}

/*
 * Destructor.
 */

CStock_TYPE::~CStock_TYPE(void)
{
  // free all unused elements of the stock
  FreeUnused();
}

/*
 * Obtain an object from stock - loads if not loaded.
 */

TYPE *CStock_TYPE::Obtain_t(const CTFileName &fnmFileName)
{
#ifdef PLATFORM_3DS
  // SAM3DS B36 (patch 43, L2): one obtain-split event per call.
  // The guard credits on EVERY exit path (returns and the
  // exception unwind alike); route notes below refine the
  // classification as the call resolves. Inert outside the
  // instrumented window.
  Sam3DSObtainGuard obGuard(Sam3DSObtainKind((const TYPE *)NULL),
                            fnmFileName);
  // SAM3DS B21 (patch 28): thread-safe obtain for the parallel
  // preload window. The stock lock is never held across Load_t or
  // across Sam3DSParEnsureLoaded (which may wait on another
  // thread's load), so no lock ordering exists that could
  // deadlock. With no window open this reduces to the serial
  // behaviour in the #else branch, step for step.
  for (;;) {
    Sam3DSStockLock();
    // find stocked object with same name
    TYPE *pExisting = st_ntObjects.Find(fnmFileName);
    if (pExisting != NULL) {
      if (!Sam3DSParNeedsLoad(pExisting)) {
        // mark that it is used once again
        pExisting->MarkUsed();
        Sam3DSStockUnlock();
        // return its pointer
        return pExisting;
      }
      // registered but not loaded yet (preload window): ensure
      // it outside the lock, then look again -- it may have
      // completed, failed (the ensure throws), or been replaced.
      Sam3DSStockUnlock();
      INDEX iEns = Sam3DSParEnsureLoaded(pExisting);  // throw char *
      { unsigned long long ullWaitTicks = 0;
        obGuard.NoteEnsure(Sam3DSParEnsureLastDetail(&ullWaitTicks)); }
      if (iEns == SAM3DS_ENSURE_CYCLE) {
        // reference cycle through this thread: the serial
        // find-hit returns the in-flight object here.
        Sam3DSStockLock();
        TYPE *pAgain = st_ntObjects.Find(fnmFileName);
        if (pAgain == pExisting) {
          pAgain->MarkUsed();
          Sam3DSStockUnlock();
          return pAgain;
        }
        Sam3DSStockUnlock();
      }
      continue;
    }

    /* if not found: create and register under the lock (so a
     * concurrent obtain finds the object, exactly as serial),
     * then load with the lock released. */
    TYPE *ptNew = new TYPE;
    obGuard.NoteCreate();
    ptNew->ser_FileName = fnmFileName;
    st_ctObjects.Add(ptNew);
    st_ntObjects.Add(ptNew);
    BOOL bWindow = Sam3DSParActive();
    if (bWindow) Sam3DSParNoteCreateBegin(ptNew);
    Sam3DSStockUnlock();

    // load it
    try {
      ptNew->Load_t(fnmFileName);
    } catch(char *) {
      if (bWindow) Sam3DSParNoteCreateEnd(ptNew);
      Sam3DSStockLock();
      st_ctObjects.Remove(ptNew);
      st_ntObjects.Remove(ptNew);
      Sam3DSStockUnlock();
      delete ptNew;
      throw;
    }
    if (bWindow) Sam3DSParNoteCreateEnd(ptNew);

    // mark that it is used for the first time
    Sam3DSStockLock();
    ptNew->MarkUsed();
    Sam3DSStockUnlock();

    // return the pointer to the new one
    return ptNew;
  }
#else
  // find stocked object with same name
  TYPE *pExisting = st_ntObjects.Find(fnmFileName);

  // if found
  if (pExisting!=NULL) {
    // mark that it is used once again
    pExisting->MarkUsed();
    // return its pointer
    return pExisting;
  }

  /* if not found, */

  // create new stock object
  TYPE *ptNew = new TYPE;
  ptNew->ser_FileName = fnmFileName;
  st_ctObjects.Add(ptNew);
  st_ntObjects.Add(ptNew);

  // load it
  try {
    ptNew->Load_t(fnmFileName);
  } catch(char *) {
    st_ctObjects.Remove(ptNew);
    st_ntObjects.Remove(ptNew);
    delete ptNew;
    throw;
  }

  // mark that it is used for the first time
  //ASSERT(!ptNew->IsUsed());
  ptNew->MarkUsed();

  // return the pointer to the new one
  return ptNew;
#endif
}

/*
 * Release an object when not needed any more.
 */

void CStock_TYPE::Release(TYPE *ptObject)
{
#ifdef PLATFORM_3DS
  // SAM3DS B21 (patch 28): see Obtain_t. The lock is recursive --
  // the delete below can run destructors that Release into other
  // stocks.
  Sam3DSStockLock();
#endif
  // mark that it is used one less time
  ptObject->MarkUnused();
  // if it is not used at all any more and should be freed automatically
  if (!ptObject->IsUsed() && ptObject->IsAutoFreed()) {
    // remove it from stock
    st_ctObjects.Remove(ptObject);
    st_ntObjects.Remove(ptObject);
    delete ptObject;
  }
#ifdef PLATFORM_3DS
  Sam3DSStockUnlock();
#endif
}

// free all unused elements of the stock

void CStock_TYPE::FreeUnused(void)
{
#ifdef PLATFORM_3DS
  // SAM3DS B21 (patch 28): see Obtain_t.
  Sam3DSStockLock();
#endif
  BOOL bAnyRemoved;
  // repeat
  do {
    // create container of objects that should be freed
    CDynamicContainer<TYPE> ctToFree;
    {FOREACHINDYNAMICCONTAINER(st_ctObjects, TYPE, itt) {
      if (!itt->IsUsed()) {
        ctToFree.Add(itt);
      }
    }}
    bAnyRemoved = ctToFree.Count()>0;
    // for each object that should be freed
    {FOREACHINDYNAMICCONTAINER(ctToFree, TYPE, itt) {
      st_ctObjects.Remove(itt);
      st_ntObjects.Remove(itt);
      delete (&*itt);
    }}

  // as long as there is something to remove
  } while (bAnyRemoved);

#ifdef PLATFORM_3DS
  Sam3DSStockUnlock();
#endif
}
// calculate amount of memory used by all objects in the stock

SLONG CStock_TYPE::CalculateUsedMemory(void)
{
  SLONG slUsedTotal = 0;
  {FOREACHINDYNAMICCONTAINER(st_ctObjects, TYPE, itt) {
    SLONG slUsedByObject = itt->GetUsedMemory();
    if (slUsedByObject<0) {
      return -1;
    }
    slUsedTotal+=slUsedByObject;
  }}

  return slUsedTotal;
}

// dump memory usage report to a file
void CStock_TYPE::DumpMemoryUsage_t(CTStream &strm) // throw char *
{
  CTString strLine;
  //SLONG slUsedTotal = 0;
  {FOREACHINDYNAMICCONTAINER(st_ctObjects, TYPE, itt) {
    SLONG slUsedByObject = itt->GetUsedMemory();
    if (slUsedByObject<0) {
      strm.PutLine_t("Error!");
      return;
    }
    strLine.PrintF("%7.1fk %s(%d) %s", 
      slUsedByObject/1024.0f, (const char*)(itt->GetName()), itt->GetUsedCount(), (const char *) itt->GetDescription());
    strm.PutLine_t(strLine);
  }}
}

// get number of total elements in stock
INDEX CStock_TYPE::GetTotalCount(void)
{
  return st_ctObjects.Count();
}

// get number of used elements in stock

INDEX CStock_TYPE::GetUsedCount(void)
{
  INDEX ctUsed = 0;
  {FOREACHINDYNAMICCONTAINER(st_ctObjects, TYPE, itt) {
    if (itt->IsUsed()) {
      ctUsed++;
    }
  }}
  return ctUsed;
}
