#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace SkaldFoundation {
// Exact IEEE-754 single precision samples; never round across a traversal boundary.
constexpr int Stride=5, MaxCells=8192;
enum Surface : unsigned char { Block=1, Opaque=2, Climb=4, Rough=8, Scenery=16, Ground=64 };
constexpr int Size(int w,int h) {
    return w>0 && h>0 && w<=MaxCells/h ? w*h*Stride : 0;
}
inline void Pack(unsigned char* dest,float z,unsigned char flags) {
    static_assert(sizeof(float)==4);
    std::memcpy(dest,&z,4);
    dest[4]=flags;
}
inline float Height(const unsigned char* src) {
    float z;
    std::memcpy(&z,src,4);
    return z;
}
inline bool Valid(const unsigned char* bytes,int n,int w,int h) {
    if (!bytes || n<=0 || n!=Size(w,h)) return false;
    for (int i=0;i<n;i+=Stride)
        if ((bytes[i+4] & ~(Block | Opaque | Climb | Rough | Scenery | Ground)) != 0 || !std::isfinite(Height(bytes+i))) return false;
    return true;
}

// Only reject when even the bounding circles in the horizontal plane
// cannot meet. Elevation, LoS, sidearms and actual oval gaps remain exact.
inline bool Candidate(double dxMM,double dyMM,double r1,double r2,double inches) {
    const double limit=r1+r2+(inches+.00001)*25.4;
    return dxMM*dxMM+dyMM*dyMM<=limit*limit;
}
}
