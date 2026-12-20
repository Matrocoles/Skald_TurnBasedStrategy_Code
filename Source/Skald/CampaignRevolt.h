#pragma once
#include "TotalWarRules.h"

namespace SkaldRevolt {
// Volume II §§3.5, 5, 7.2. Strength includes the capital garrison.
constexpr int Modifier(int Points, bool Enclosed, bool Capital, bool CompleteRealm, int Fate = 0) {
    return (Points <= 3 ? -1 : Points >= 6 ? 1 : 0) + int(Enclosed)
        - int(Capital) + int(CompleteRealm) + Fate;
}
constexpr bool Rises(int Die, int Adjustment) { return Die + Adjustment <= 2; }
constexpr int Strength(int Points) { return Points / 2 + Points % 2; }
constexpr bool Exempt(bool FromOpponent, int PriorOwner, int LastClear, int Captor, int Turn) {
    return FromOpponent && Turn > 1 && Captor > 0 && PriorOwner == Captor && LastClear == Turn - 1;
}
enum class Board { Wilderness, RuinedTown, Village, FortDefence, Town };
constexpr Board Battlefield(bool Capital, int Roll) {
    return Capital ? Board::Town : Roll <= 2 ? Board::Wilderness :
        Roll <= 4 ? Board::RuinedTown : Roll == 5 ? Board::Village : Board::FortDefence;
}
// Neither side's earlier withdrawals can claim the site after a mutual loss.
struct Outcome {
    bool Neutral;
    int Remaining;
};
constexpr Outcome Resolve(int Rebels, int Defenders) {
    return Defenders > 0 ? Outcome{false, Defenders} : Outcome{true, Rebels > 0 ? Rebels : 0};
}
template<class State>
void EndNeutralTurn(State& Local, int& Points, int Limit) {
    if (!Local.bNeutral) return;
    if (!Local.bNewNeutral && Points < Limit) ++Points;
    Local.bNewNeutral = false;
}
}

namespace SkaldRevolt {
// Build an exact-cost selection using available fighter definitions.
// Repeated picks have the same semantics as the existing selection widget.
template<class DefinitionsType, class ListType>
bool FullRoster(const DefinitionsType& Definitions, int Budget, ListType& Result) {
    if (Budget <= 0 || Definitions.Num() == 0) return false;
    ListType Trace;
    Trace.Init(-1, Budget);
    for (int Sum = 1; Sum <= Budget; ++Sum) {
        for (int I = 0; I < Definitions.Num(); ++I) {
            const int Cost = Definitions[I].Stats.ArmyCost;
            if (Cost > 0 && (Cost == Sum || (Cost < Sum && Trace[Sum-Cost-1] >= 0))) {
                Trace[Sum-1] = I;
                break;
            }
        }
    }
    if (Trace[Budget-1] < 0) return false;
    while (Budget > 0) {
        const int I = Trace[Budget-1];
        Result.Add(I);
        Budget -= Definitions[I].Stats.ArmyCost;
    }
    return true;
}

// Descending sums use each selected miniature at most once, including duplicate types.
// Keep the earliest valid selection so server and UI can reproduce the assignment.
template<class RosterType, class ListType>
bool AssignGarrison(const RosterType& Roster, int Points, ListType& Indices) {
    if (Points < 0 || Points > SkaldTotalWar::Garrison) return false;
    int Choice[SkaldTotalWar::Garrison + 1] = {};
    for (int I = 0; I < Roster.Num(); ++I) {
        const int Cost = Roster[I].Stats.ArmyCost;
        if (Cost <= 0) return false;
        for (int Sum = Points; Sum >= Cost; --Sum)
            if (!Choice[Sum] && (Sum == Cost || Choice[Sum-Cost])) Choice[Sum] = I+1;
    }
    if (Points && !Choice[Points]) return false;
    while (Points) {
        const int Index = Choice[Points]-1;
        Indices.Add(Index);
        Points -= Roster[Index].Stats.ArmyCost;
    }
    return true;
}

template<class DefinitionsType, class ListType>
bool FieldArmy(const DefinitionsType& Definitions, int Budget, int Guard, ListType& Picks) {
    if (Guard < 0 || Guard > SkaldTotalWar::Garrison || Guard > Budget || Budget <= 0) return false;
    ListType Selected;
    if (Guard && !FullRoster(Definitions, Guard, Selected)) return false;
    if (Budget > Guard && !FullRoster(Definitions, Budget-Guard, Selected)) return false;
    for (int Index : Selected) Picks.Add(Index);
    return true;
}
}
