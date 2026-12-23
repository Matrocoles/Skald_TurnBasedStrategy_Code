#pragma once
#include "TotalWarRules.h"
#include "CampaignEngineering.h"
#include <string_view>

// Volume II sections 7 and 9.4. Non-maritime links still require Atlas adjacency.
namespace SkaldSea {
enum class Route { Inland, Passage, Ocean };
constexpr Route Classify(std::string_view A, std::string_view B) {
    using namespace SkaldTotalWar;
    for (auto Edge : Links) {
        if (Edge.Kind != ERoute::Ocean && Edge.Kind != ERoute::Sea) continue;
        const auto *Left = Cards[Edge.A].Name;
        const auto *Right = Cards[Edge.B].Name;
        if ((A == Left && B == Right) || (A == Right && B == Left))
            return Edge.Kind == ERoute::Ocean ? Route::Ocean : Route::Passage;
    }
    return Route::Inland;
}
constexpr int Required(int Points) { return Points > 0 ? 1 + (Points-1)/20 : 0; }
constexpr bool Immediate(Route Edge, int Points, long long Boats) {
    return Points > 0 && (Edge == Route::Inland ||
        (Edge == Route::Passage && Boats >= Required(Points)));
}
constexpr int Loss(int Die, int Points, bool Tempest = false, bool Safe = false) {
    if (Safe || Points <= 0 || Die < 1 || Die > 10) return 0;
    const int Cost = (10-Die)/2 + int(Tempest);
    return Cost < Points ? Cost : Points;
}
// Preserve capacity first, then a siege ladder and the remaining escorted cargo.
inline SkaldWorks::Stock Salvage(SkaldWorks::Stock Hold, int Points) {
    using namespace SkaldWorks;
    Stock Kept;
    if (Points <= 0 || !Hold.Valid(false) || Hold.Qty[Boat] < Required(Points)) return Kept;
    Kept.Qty[Boat] = Required(Points);
    int Spare = Points - Kept.Qty[Boat];
    const int Ladder = Hold.LadderToken();
    if (Spare && Ladder >= 0) { ++Kept.Qty[Ladder]; --Spare; }
    for (int I=0; I<FixedTrebuchet; ++I) {
        int Extra = Hold.Qty[I] - Kept.Qty[I];
        if (Extra > Spare) Extra = Spare;
        Kept.Qty[I] += Extra;
        Spare -= Extra;
    }
    return Kept;
}
inline bool CanReturn(const SkaldWorks::Stock& Cargo, int Points) {
    return Points>0 && Cargo.Valid(false) && Cargo.Qty[SkaldWorks::Boat]>=Required(Points);
}
// Split only the escorted manifest. Excess equipment remains at the landing.
inline SkaldWorks::Stock ReturnCargo(SkaldWorks::Stock& Landing, int Points) {
    if (!CanReturn(Landing,Points)) return {};
    const auto Returning=Salvage(Landing,Points);
    for (int I=0; I<SkaldWorks::Count; ++I) Landing.Qty[I]-=Returning.Qty[I];
    return Returning;
}
}
