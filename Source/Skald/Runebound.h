#pragma once
#include "LionIron.h"
#include "ClashRules.h"

// Bits 0..14 already belong to Lion, Clash and Orders. Only three wards cross rounds.
namespace SkaldRune {
enum Flags : int {
    Stance=1<<15, Aegis=1<<16, Stone=1<<17, Call=1<<18, Hammer=1<<19,
    Tusk=1<<20, Fortitude=1<<21, Stationary=1<<22
};
constexpr int Persistent=Stance|Aegis|Stone;
constexpr int Id(std::string_view key) {
    if (key.size()!=6 || key.substr(0,4)!="RUN-") return -1;
    if (key[4]<'0'||key[4]>'1'||key[5]<'0'||key[5]>'9') return -1;
    const int index=(key[4]-'0')*10+key[5]-'0';
    return index>=1 && index<=11 ? 24+index : -1;
}
constexpr int Profile(std::string_view key) {
    return Id(key)>0 ? Id(key) : SkaldLion::Tile(key);
}
constexpr bool Enter(double from,double to) {
    return from>3.000001 && to>=0 && to<=3.000001;
}
constexpr int Defence(int flags,bool enemy) {
    return int(bool(flags&Stance))+int(bool(flags&Aegis))+int(enemy && (flags&Call));
}
constexpr int Spend(int flags,bool enemy) {
    return flags & ~(Stance|Aegis|(enemy?Call:0));
}
constexpr bool CanReduce(int id,int flags,bool enemy,int wounds) {
    return id>=25 && id<=35 && enemy && !(flags&Fortitude) && wounds>1;
}
constexpr bool Anchor(int id,int flags,bool melee) {
    return id==27 && !melee && !(flags&(SkaldLion::Used|SkaldClash::Moved));
}
constexpr int Debuff(int id,int flags,int hits,bool melee,bool enemy,bool survived) {
    if (!enemy || !survived || !melee) return 0;
    if (id==30 && hits>=2) return Hammer;
    return id==32 && hits>0 && (flags&SkaldLion::TravelReady) && !(flags&SkaldLion::Used) ? Tusk : 0;
}
template<class Pool> void Improve(Pool& dice,int id,bool enemy,int bonus) {
    int hits=0;
    for (const auto& d:dice) hits+=int(d.bHit);
    if (id==26 && enemy && hits>=2) ++bonus;
    if (bonus) for (auto& d:dice) if (d.bHit && !d.bCritical) { d.Damage+=bonus; break; }
}
template<class Pool> bool Wardstone(Pool& dice) {
    for (int i=0;i<2;++i) for (auto& d:dice)
        if (d.bHit && int(d.bCritical)==i) {
            if (d.Damage>1) --d.Damage;
            return true;
        }
    return false;
}
}
