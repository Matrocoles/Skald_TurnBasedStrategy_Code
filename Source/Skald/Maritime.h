#pragma once
#include "CampaignArtifacts.h"
#include "CampaignSea.h"
#include "Territory.h"
#include "Skald_PlayerState.h"

namespace SkaldSea {
inline Route Between(const ATerritory *A, const ATerritory *B) {
    return A && B ? Classify(TCHAR_TO_UTF8(*A->TerritoryName), TCHAR_TO_UTF8(*B->TerritoryName)) : Route::Inland;
}
inline int Boats(const ATerritory *A) { return A ? A->Equipment.Read().Qty[SkaldWorks::Boat] : 0; }
inline bool CanSail(const ATerritory *A, const ATerritory *B, int Points) {
    return A && B && Immediate(Between(A,B), Points, Boats(A));
}
inline bool Embark(ASkaldPlayerState *Side, ATerritory *From, ATerritory *To, int Points,
                   FSkaldStores Cargo, bool Friendly) {
    auto& Seat = Side->Campaign;
    if ((Friendly && !Seat.LeftFor(SkaldFate::Order::Move)) || Seat.Fleet.Points || Points <= 0 || Points > From->MobilePoints() ||
        From->OwningPlayer != Side || Between(From,To) != Route::Ocean) return false;
    auto Stock = From->Equipment.Read();
    auto Load = Cargo.Read();
    if (!Load.Valid(false) || !SkaldRelics::Valid(Cargo.Artifacts) ||
        (Cargo.Artifacts & ~From->Relics.Held)) return false;
    Load.Qty[SkaldWorks::Boat] = FMath::Max(Required(Points), Load.Qty[SkaldWorks::Boat]);
    auto Free = Friendly ? SkaldWorks::Available(Stock, Seat.EndActions, From->TerritoryID) : Stock;
    SkaldWorks::Stock Hold;
    if (!SkaldWorks::Transfer(Stock,Hold,Free,Load,Points)) return false;
    Cargo.Write(Hold);
    Seat.Fleet.From = From->TerritoryID;
    Seat.Fleet.To = To->TerritoryID;
    Seat.Fleet.Points = Points;
    Seat.Fleet.Cargo = Cargo;
    if (Friendly) {
        auto &Order = Seat.RecordOrder(SkaldFate::Order::Move);
        Order.TerritoryID = To->TerritoryID;
        Order.bOcean = true;
    } else if (Seat.Turn == 1) Seat.AttackTargets.AddUnique(To->TerritoryID);
    From->Equipment.Write(Stock);
    From->ArmyUnits -= Points;
    From->Relics.Held &= ~Cargo.Artifacts;
    Side->ForceNetUpdate();
    From->ForceNetUpdate();
    From->RefreshAppearance();
    return true;
}
inline void Unload(ASkaldPlayerState *Side, ATerritory *Site) {
    auto& Fleet = Side->Campaign.Fleet;
    const auto Hold = Fleet.Cargo.Read();
    auto Stock = Site->Equipment.Read();
    for (int I=0; I<SkaldWorks::FixedTrebuchet; ++I)
        Stock.Qty[I] += FMath::Min(Hold.Qty[I], MAX_int32 - Stock.Qty[I]);
    Site->Equipment.Write(Stock);
    Site->Relics.Held |= Fleet.Cargo.Artifacts;
    Fleet = FSkaldFleet{};
    Site->ForceNetUpdate();
    Side->ForceNetUpdate();
}
}
