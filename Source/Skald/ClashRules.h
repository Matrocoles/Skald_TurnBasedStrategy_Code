#pragma once
#include "LionIron.h"

namespace SkaldClash {
enum class Choice { None, Volley, Momentum, Discipline, Flow, Ward, OrderFirst, Trigger, Retry, Protect, Anchor, Reduce, Stone, Hedge, Aim, Song, Roots };
constexpr int Moved=8, NormalMove=16, DisciplineSpent=32;
constexpr Choice Declare(int id,int flags,bool melee) {
    if (flags & SkaldLion::Used) return Choice::None;
    if (id==3 && !melee && !(flags&Moved)) return Choice::Volley;
    if (id==17 && melee && (flags&NormalMove)) return Choice::Momentum;
    return Choice::None;
}
struct Pool {
    int Added=0, Examined=0, Rerolled=-1;
    int SecondReroll=-1;
    int FailureCursor=0, OfferedFailure=-1;
    template<class Dice>
    int Failure(const Dice& dice) const {
        int index=0;
        for (const auto& die:dice) {
            if (index>=FailureCursor && !die.bHit && index!=Rerolled && index!=SecondReroll) return index;
            ++index;
        }
        return -1;
    }
    template<class Dice>
    int NextFailure(const Dice& dice) {
        OfferedFailure=Failure(dice);
        if (OfferedFailure>=0) FailureCursor=OfferedFailure+1;
        return OfferedFailure;
    }
    template<class Dice>
    bool NextCritical(const Dice& dice) {
        if (Added>=2) return false;
        int index=0;
        for (const auto& die:dice) {
            if (++index<=Examined) continue;
            Examined=index;
            if (die.bCritical) return true;
        }
        return false;
    }
};
template<class Dice>
bool Ward(Dice& dice) {
    for (auto& die:dice) if (die.Damage>0) { --die.Damage; return true; }
    return false;
}
}
