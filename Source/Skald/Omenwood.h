#pragma once
#include <limits>
#include "Runebound.h"

namespace SkaldWood {
enum Flags : int {
    Guard=1<<23, Veil=1<<24, Roots=1<<25, Wind=1<<26, Song=1<<27,
    ExpireRoots=1<<28, ExpireWind=1<<29, Momentum=1<<30,
    MomentumSpent=std::numeric_limits<int>::min()
};
constexpr int Persistent=Guard|Veil|Roots|Wind;
constexpr int Id(std::string_view key) {
    if (key.size()!=6 || key.substr(0,4)!="OME-" || key[4]<'0' || key[4]>'1' ||
        key[5]<'0' || key[5]>'9') return -1;
    const int n=(key[4]-'0')*10+key[5]-'0';
    return n>0 && n<=11 ? 36+n : -1;
}
constexpr int Profile(std::string_view key) { return Id(key)>0 ? Id(key) : SkaldRune::Profile(key); }
constexpr bool Agile(int id) { return id>=37 && id<=47 && id!=45; }
constexpr int Allowance(int base,int flags,bool normal) {
    if (base<=0) return 0;
    const int total=base+((normal && (flags&Wind))?2:0)-((flags&Roots)?2:0);
    return total>0 ? total : 1;
}
constexpr int Start(int flags) {
    return (flags&~(Guard|ExpireRoots|ExpireWind))|((flags&Roots)?ExpireRoots:0)|((flags&Wind)?ExpireWind:0);
}
constexpr int Finish(int flags) {
    if (flags&ExpireRoots) flags&=~Roots;
    if (flags&ExpireWind) flags&=~Wind;
    return flags&~(ExpireRoots|ExpireWind|Momentum);
}
constexpr int Travel(int id,int flags,bool normal,double path,double cumulative,bool cavalry) {
    if (path<=0) return flags;
    flags&=~(Roots|ExpireRoots);
    if (normal) flags&=~(Wind|ExpireWind);
    if (normal && cavalry && path>=3.-1.e-6 && !(flags&MomentumSpent)) flags|=Momentum;
    if (flags&SkaldLion::Used) return flags;
    if (id==37 && normal) flags|=Guard|int(SkaldLion::Used);
    if (id==38 || id==41 || (id==44 && cumulative>=4.-1.e-6)) flags|=SkaldLion::TravelReady;
    return flags;
}
constexpr bool Ready(int id,int flags) {
    return (id==38 || id==41 || id==44) && (flags&SkaldLion::TravelReady) && !(flags&SkaldLion::Used);
}
constexpr int Dice(int id,int flags) {
    return int(bool(flags&Momentum))+int(id!=41 && Ready(id,flags));
}
constexpr int SpendMomentum(int flags) {
    return flags&Momentum ? (flags&~Momentum)|MomentumSpent : flags;
}
constexpr bool Counter(int id,int flags,bool melee,int dice,int hits,bool standing) {
    return id==40 && !(flags&SkaldLion::Used) && melee && dice>0 && hits==0 && standing;
}
constexpr bool Aim(int id,int flags,bool melee) {
    return id==39 && !(flags&(int(SkaldLion::Used)|SkaldClash::Moved)) && !melee;
}
}
