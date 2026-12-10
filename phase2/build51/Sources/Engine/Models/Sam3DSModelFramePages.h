#ifndef SE_SAM3DS_MODELPAGES14_H
#define SE_SAM3DS_MODELPAGES14_H
#include <new>
#include <climits>
#include <Engine/Templates/StaticArray.h>

// Fall back to smaller, whole-frame blocks only after a large contiguous
// allocation is unavailable. A pointer to frame N still denotes every
// vertex in that frame, with the usual prefetch-sized extra element.
template<class V> class CSam3DSModelFrameArray : public CStaticArray<V> {
  V **pages = nullptr;
  INDEX pageElements = 0;
  INDEX pageCount = 0;
  INDEX total = 0;
public:
  CSam3DSModelFrameArray() = default;
  CSam3DSModelFrameArray(const CSam3DSModelFrameArray &) = delete;
  CSam3DSModelFrameArray &operator=(const CSam3DSModelFrameArray &) = delete;
  ~CSam3DSModelFrameArray() { Clear(); }
  void Clear() {
    if (pages) {
      for (INDEX i=0;i<pageCount;++i) delete[] pages[i];
      delete[] pages;
    }
    pages=nullptr;
    total=pageElements=pageCount=0;
    CStaticArray<V>::Clear();
  }
  INDEX Count() const { return pages ? total : CStaticArray<V>::Count(); }
  bool IsPaged() const { return pages!=nullptr; }
  INDEX PageElements() const { return pageElements; }
  INDEX PageCount() const { return pageCount; }
  V &operator[](INDEX i) {
    return const_cast<V&>(static_cast<const CSam3DSModelFrameArray *>(this)->operator[](i));
  }
  const V &operator[](INDEX i) const {
    if (!pages) return CStaticArray<V>::operator[](i);
    ASSERT(i>=0 && i<total);
    return pages[i/pageElements][i%pageElements];
  }
  bool NewFromFrames(INDEX frames, INDEX stride, bool forcePages=false) {
    if (frames<=0 || stride<=0) return false;
    constexpr INDEX maxElements=INT_MAX/sizeof(V)-1;
    if (frames>maxElements/stride) return false;
    Clear();
    const INDEX count=frames*stride;
    if (!forcePages) {
      V *p=new(std::nothrow) V[count+1];
      if (p) {
        this->sa_Array=p;
        this->sa_Count=count;
        return true;
      }
    }
    const INDEX budget=256*1024/sizeof(V)-1;
    INDEX framesInPage=budget/stride;
    if (framesInPage<1) framesInPage=1;
    if (framesInPage>frames) framesInPage=frames;
    const INDEX ct=1+(frames-1)/framesInPage;
    V **v=new(std::nothrow) V*[ct]();
    if (!v) return false;
    pages=v;
    pageCount=ct;
    total=count;
    pageElements=framesInPage*stride;
    for (INDEX i=0;i<ct;++i) {
      INDEX remain=count-i*pageElements;
      INDEX n=remain<pageElements ? remain : pageElements;
      pages[i]=new(std::nothrow) V[n+1];
      if (!pages[i]) { Clear(); return false; }
    }
    return true;
  }
};
#endif
