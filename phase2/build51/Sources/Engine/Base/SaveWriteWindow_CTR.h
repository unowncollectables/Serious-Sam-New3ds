#pragma once
#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Tiny backward patches within the pending tail never touch storage.
// A patch that reaches a flushed page keeps the original file semantics.
template<class Sink, unsigned Capacity> class Sam3DSSaveTail {
  static_assert(Capacity>0);
  Sink &sink;
  uint8_t *bytes;
  const int overlap;
  int committed=0, end=0, pos=0, physical=0;
  unsigned seeks=0, writes=0;
  void Store(int at,const uint8_t *data,int count) {
    if (physical!=at) { sink.Seek(at); physical=at; ++seeks; }
    sink.Write(data,count);
    physical+=count;
    ++writes;
  }
  void FlushFront(int retain) {
    const int n=end-committed-retain;
    if (n<=0) return;
    Store(committed,bytes,n);
    if (retain) std::memmove(bytes,bytes+n,retain);
    committed+=n;
  }
public:
  Sam3DSSaveTail(Sink &s,uint8_t *storage,int retain=0)
      :sink(s),bytes(storage),overlap(std::max(0,std::min(retain,int(Capacity)-1))){}
  int Position() const {return pos;}
  int Size() const {return end;}
  unsigned Seeks() const {return seeks;}
  unsigned Writes() const {return writes;}
  bool Seek(int64_t at) {
    if (at<0 || at>end) return false;
    pos=static_cast<int>(at);
    return true;
  }
  void Flush() {FlushFront(0);}
  bool Write(const void *p,int64_t n) {
    if (n<0 || n>INT_MAX-pos) return false;
    auto *src=static_cast<const uint8_t*>(p);
    while(n>0) {
      if (pos<committed) {
        const int k=static_cast<int>(std::min<int64_t>(n,committed-pos));
        Store(pos,src,k);pos+=k;src+=k;n-=k;
        continue;
      }
      if (pos-committed==Capacity) FlushFront(overlap);
      const unsigned i=pos-committed;
      const int k=static_cast<int>(std::min<int64_t>(n,Capacity-i));
      std::memcpy(bytes+i,src,k);
      pos+=k;src+=k;n-=k;end=std::max(end,pos);
    }
    return true;
  }
};
