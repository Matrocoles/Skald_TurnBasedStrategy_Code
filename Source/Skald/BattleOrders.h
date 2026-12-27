#pragma once
#include "Omenwood.h"

namespace SkaldOrders {
enum class Kind { None, Mend, Inspire, Fury };
enum Bits : int {
    SupportSpent=64, Mended=128, Inspired=256, ExtraDie=512,
    Courage=1024, Rhythm=2048, FuryReady=4096, FurySpent=8192, Pursuit=16384
};
constexpr int Activation=FuryReady|FurySpent|Pursuit;
constexpr int EarnPursuit(int flags,int id,bool killed,bool active) {
    return id==20 && killed && active && !(flags&SkaldLion::Used) ? flags|Pursuit|SkaldLion::Used : flags;
}
constexpr Kind Role(std::string_view key) {
    if (key.size()!=6 || (key.substr(0,3)!="KIN" && key.substr(0,3)!="IRN" &&
        key.substr(0,3)!="RUN" && key.substr(0,3)!="OME")) return Kind::None;
    return key.substr(3)=="-10" ? Kind::Mend : key.substr(3)=="-11" ? Kind::Inspire : Kind::None;
}
constexpr bool CanReceive(Kind kind, Kind target,int flags,double gap,bool clear) {
    if (!clear || !(gap>=0. && gap<=3.+1.e-6)) return false;
    if (kind==Kind::Mend) return !(flags&Mended);
    return kind==Kind::Inspire && target!=Kind::Inspire && !(flags&Inspired);
}
constexpr int Enhancement(int id, int hp) {
    return id==47 ? int(SkaldWood::Song) : id==35 ? int(SkaldRune::Call) : id==11 ? Courage : id==23 ? Rhythm : id==22 && hp>=3 ? Mended : 0;
}
constexpr int Heal(int id,bool enhanced,int die,int hp,int maximum) {
    if (die<1 || die>6 || hp<=0 || maximum<=hp) return 0;
    const int amount=die+(id==10 && hp<=maximum/2 ? 2 : id==22 && enhanced ? 3 : 0);
    return amount<maximum-hp ? amount : maximum-hp;
}
constexpr int Commit(int flags,bool melee) {
    return flags & (ExtraDie | (melee ? Courage|Rhythm : 0));
}
constexpr int EarnFury(int flags,bool iron,bool personalEnemyKill,bool active) {
    return iron && personalEnemyKill && active && !(flags&FurySpent) ? flags|FuryReady : flags;
}
template<class Pool> void EnhanceHits(Pool& dice,bool momentum,bool rhythm) {
    int beats=rhythm?2:0;
    for(auto& d:dice) {
        if (!d.bHit || d.bCritical || d.RollValue==6) continue;
        if (momentum) { ++d.Damage; momentum=false; }
        if (beats>0) { ++d.Damage; --beats; }
    }
}
}
