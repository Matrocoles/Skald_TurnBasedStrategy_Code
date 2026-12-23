#pragma once

#include <vector>
#include <unordered_map>

// Volume II §§7.4, 11. Use integers even for fractional recovery.
namespace SkaldMarch {
constexpr int Recover(int HP, int Maximum, int Face) {
    if (HP<=0 || HP>=Maximum || Face<1 || Face>10) return HP;
    const int Gain=int((static_cast<long long>(Maximum)*Face)/10);
    return Gain>=Maximum-HP ? Maximum : HP+Gain;
}
constexpr bool Eligible(int HP,int Maximum,bool Hurt) {
    return Hurt && HP>0 && HP<Maximum;
}

// Count existing reserves at the origin, without allowing them to join
// a returning, roster-locked company. Conquests have no such spare pool.
template<class List>
int ReserveFor(const List& Army,int Site,int Stationed,int Required) {
    long long Outside=Stationed;
    for (const auto& Row : Army)
        if (Row.Site==Site && Row.HP>0 && Row.Cost>0) Outside-=Row.Cost;
    return Outside<=0 ? Required : Outside>=Required ? 0 : Required-int(Outside);
}

// Subset sum with a predecessor per reachable amount. Snapshot iteration
// prevents a fighter being used twice. A negative budget requests no order.
template<class List>
int Select(const List& Army,int Site,int Budget,int Reserve,std::vector<int>& Out,bool Exact=true) {
    Out.clear();
    if (Budget<=0 || Reserve<0) return 0;
    long long Total=0;
    int Size=0;
    for (const auto& Row:Army) {
        ++Size;
        if (Row.Site==Site && Row.HP>0 && Row.Cost>0) Total+=Row.Cost;
    }
    if (Total<=Reserve || (Exact && Total-Reserve<Budget)) return 0;
    if (Total-Reserve<Budget) Budget=int(Total-Reserve);
    // Store reachable totals only. Never allocate from an RPC budget.
    std::unordered_map<int,int> Prev;
    std::vector<int> Sums{0};
    Prev.emplace(0,Size);
    int Best=0;
    for (int I=0; I<Size && Best<Budget; ++I) {
        const auto& Row=Army[I];
        if (Row.Site!=Site || Row.HP<=0 || Row.Cost<=0 || Row.bHold) continue;
        // Only extend sums known before this fighter.
        for (auto J=Sums.size(); J>0; --J) {
            const int Prior=Sums[J-1];
            if (Row.Cost>Budget-Prior) continue;
            const int Next=Prior+Row.Cost;
            if (!Prev.emplace(Next,I).second) continue;
            Sums.push_back(Next);
            if (Next>Best) Best=Next;
        }
    }
    if (Exact && Best!=Budget) return 0;
    for (int N=Best; N>0; N-=Army[Prev[N]].Cost) Out.push_back(Prev[N]);
    return Best;
}
}
