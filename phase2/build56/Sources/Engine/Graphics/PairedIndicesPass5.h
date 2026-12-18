#ifndef SAM_PASS5_PAIRED_INDICES_H
#define SAM_PASS5_PAIRED_INDICES_H

#include <stdint.h>
#include <string.h>

struct SamIndexBounds { unsigned lo, hi; };

static inline void SamIndexRangeOne(SamIndexBounds &b,unsigned x) {
  if (x<b.lo) b.lo=x;
  if (x>b.hi) b.hi=x;
}

#if defined(__arm__) && defined(__ARM_FEATURE_SIMD32) && !defined(__thumb__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define SAM_PASS5_INDEX_PAIR_ARM 1

static inline uint32_t SamIndexPairRead(const uint16_t *p) {
    uint32_t v;
    // Both caller paths verify actual 4-byte alignment before reaching here.
    __builtin_memcpy(&v,__builtin_assume_aligned(p,4),sizeof(v));
    return v;
}
static inline void SamIndexPairWrite(uint16_t *p,uint32_t x) {
    __builtin_memcpy(__builtin_assume_aligned(p,4),&x,sizeof(x));
}
static inline void SamIndexPairRange(uint32_t x,uint32_t &lo,uint32_t &hi) {
    uint32_t ignored;
    // USUB16 sets GE per halfword when the unsigned left lane is >= right.
    // SEL uses those GE bits, duplicated for both bytes of each lane.
    __asm__("usub16 %[t], %[x], %[lo]\n\t"
            "sel %[lo], %[lo], %[x]\n\t"
            "usub16 %[t], %[x], %[hi]\n\t"
            "sel %[hi], %[x], %[hi]"
        : [lo]"+&r"(lo), [hi]"+&r"(hi), [t]"=&r"(ignored)
        : [x]"r"(x)
        : "cc");
}
static inline uint32_t SamIndexPairSub(uint32_t x,uint32_t bias) {
    uint32_t result;
    __asm__("usub16 %0, %1, %2" : "=r"(result) : "r"(x),"r"(bias) : "cc");
    return result;
}
#else
#define SAM_PASS5_INDEX_PAIR_ARM 0
#endif

static inline SamIndexBounds SamIndexRangeFast(const uint16_t *p,unsigned n) {
    SamIndexBounds b{65535u,0u};
    unsigned i=0;
#if SAM_PASS5_INDEX_PAIR_ARM
    if(n>=32) {
        // Legal index sources are 16-bit aligned; peel one if necessary.
        if(reinterpret_cast<uintptr_t>(p)&2u) SamIndexRangeOne(b,p[i++]);
        uint32_t lo=0xffffffffu,hi=0;
        for(;i+1<n;i+=2) SamIndexPairRange(SamIndexPairRead(p+i),lo,hi);
        const unsigned lo0=lo&65535u,lo1=lo>>16;
        const unsigned hi0=hi&65535u,hi1=hi>>16;
        const unsigned m=lo0<lo1 ? lo0 : lo1;
        const unsigned M=hi0>hi1 ? hi0 : hi1;
        if(m<b.lo)b.lo=m;
        if(M>b.hi)b.hi=M;
    }
#endif
    for(;i<n;++i) SamIndexRangeOne(b,p[i]);
    return b;
}

static inline void SamIndexRebaseFast(uint16_t *dst,const uint16_t *src,unsigned n,unsigned min) {
    unsigned i=0;
#if SAM_PASS5_INDEX_PAIR_ARM
    if(n>=32 && (((reinterpret_cast<uintptr_t>(src)^reinterpret_cast<uintptr_t>(dst))&3u)==0)) {
        if(reinterpret_cast<uintptr_t>(src)&2u) {dst[0]=(uint16_t)(src[0]-min);i=1;}
        const uint32_t bias=min|(min<<16);
        for(;i+1<n;i+=2) SamIndexPairWrite(dst+i,SamIndexPairSub(SamIndexPairRead(src+i),bias));
    }
#endif
    for(;i<n;++i) dst[i]=(uint16_t)(src[i]-min);
}
#endif
