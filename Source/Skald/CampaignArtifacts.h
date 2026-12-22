#pragma once
#include "CampaignTurn.h"

// Volume II §10. Bit 0..2 follows the major table. Bits 3..9 follow the
// lesser table. Retired bits survive conquest and are never drawn again.
namespace SkaldRelics {
constexpr int All = 1023, Major = 7, Lesser = All ^ Major;
constexpr bool Valid(int Mask) { return Mask >= 0 && Mask <= All; }
constexpr int Bit(int Index) { return Index>=0 && Index<10 ? 1<<Index : 0; }
constexpr int Value(int Mask, bool Ransom=false) {
    int Points=0;
    for (int I=0; I<10; ++I) if (Mask & Bit(I)) Points += (I<3 ? 5 : 3) + int(Ransom);
    return Points;
}
constexpr bool CanCarry(int Held, int Locked, int Chosen) {
    return Valid(Chosen) && !(Chosen & (~Held | Locked));
}
enum class Reason { Ready, NoActions, Exhausted, Capital, Spent, Weak, Reinforced };

template<class History>
Reason Check(const History& Actions, int Site, int Army, bool IsCapital, int Used, int Seen, int Left=-1) {
    if (IsCapital) return Reason::Capital;
    if (!Valid(Seen) || Seen==All) return Reason::Exhausted;
    if (Used>=2) return Reason::Spent;
    if (!(Left<0 ? SkaldCampaign::Remaining(Actions.Num()) : Left)) return Reason::NoActions;
    if (Army<5) return Reason::Weak;
    int Before=Army;
    for (const auto& A : Actions) {
        if (A.TerritoryID!=Site || A.Points<=0) continue;
        // A schema-3 save has no pre-transfer count. Reconstruct conservatively.
        if (A.BeforeArrival>=0) Before=A.BeforeArrival;
        else if (A.Points>=Before) Before=0;
        else Before-=A.Points;
        if (Before<4) return Reason::Reinforced;
    }
    return Reason::Ready;
}
template<class History>
int Outgoing(const History& Actions, int Site, int Mobile) {
    const int Free=SkaldCampaign::Available(Actions,Site,Mobile);
    // Non-capital Mobile already reserves one point.
    for (const auto& A : Actions)
        if (A.TerritoryID==Site && A.SearchDie)
            return Mobile<=3 ? 0 : Free<Mobile-3 ? Free : Mobile-3;
    return Free;
}
template<class History>
int Locked(const History& Actions) {
    int Mask=0;
    for (const auto& A : Actions) Mask |= A.Discovery | A.Cargo.Artifacts;
    return Mask;
}
struct Result {
    int Die=0, Rarity=0, Table=0, Index=-1, Rerolls=0;
};
template<class Roller>
Result Search(int Seen, Roller Roll, bool Discovery=false) {
    Result R;
    if (!Valid(Seen) || Seen==All) return R;
    R.Die=Roll(4);
    if (R.Die!=4 && !(Discovery && R.Die==3)) return R;
    int Pool;
    do {
        R.Rarity=Roll(10);
        Pool=R.Rarity<=3 ? Major : Lesser;
        if (!(Pool & ~Seen)) ++R.Rerolls;
    } while (!(Pool & ~Seen));
    for (;;) {
        R.Table=Roll(Pool==Major ? 6 : 10);
        R.Index=Pool==Major ? (R.Table-1)/2 : R.Table+2;
        if (Bit(R.Index) & ~Seen) return R;
        ++R.Rerolls;
    }
}
}
