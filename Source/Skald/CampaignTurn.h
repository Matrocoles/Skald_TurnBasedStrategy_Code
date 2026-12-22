#pragma once

namespace SkaldCampaign {
// OT §4. Each seat takes exactly one turn per round, regardless of which
// initiative winner chose to go second. Restore never calls this function.
enum class OpeningStep { Fate, Crossing, Revolts, CashIn, Reinforcement };

template<class SeatType, class Visitor>
void BeginTurn(SeatType& Seat, Visitor Resolve) {
    ++Seat.Turn;
    Seat.AttackTargets.Reset();
    Seat.EndActions.Reset();
    if (Seat.bOpensRound && Seat.Turn > 1) Resolve(OpeningStep::Fate);
    Resolve(OpeningStep::Crossing);
    Resolve(OpeningStep::Revolts);
    Resolve(OpeningStep::CashIn);
    Resolve(OpeningStep::Reinforcement);
}

constexpr int BaseActions = 3;
constexpr int Remaining(int Used) {
    return Used >= 0 && Used < BaseActions ? BaseActions - Used : 0;
}

// Incoming points are locked in place. A destination's pre-existing
// mobile points remain eligible even after several groups merge.
template<class History>
int Available(const History& Actions, int Territory, int Mobile) {
    for (const auto& Entry : Actions) {
        if (Entry.TerritoryID == Territory && Entry.Points > 0) {
            if (Entry.Points >= Mobile) return 0;
            Mobile -= Entry.Points;
        }
    }
    return Mobile > 0 ? Mobile : 0;
}

template<class History>
bool CanEngineer(const History& Actions, int Capital, bool OwnedCapital, int Left = -1) {
    if (!OwnedCapital || Capital <= 0 || !(Left<0 ? Remaining(Actions.Num()) : Left)) return false;
    for (const auto& Entry : Actions)
        if (Entry.TerritoryID == Capital && Entry.bEngineering) return false;
    return true;
}
}
