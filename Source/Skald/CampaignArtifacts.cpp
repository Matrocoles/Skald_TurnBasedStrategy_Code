#include "CampaignArtifacts.h"
#include "ArtifactCatalogue.h"
#include "Skald_TurnManager.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "WorldMap.h"
#include "Territory.h"

void ASkaldPlayerController::ServerSearchArtifact_Implementation(int32 SiteId, int32 Turn, int32 ExpectedActions) {
  if (!EnsureTurnManager(TEXT("ArtifactSearch")) ||
      !TurnManager->SearchArtifact(this, SiteId, Turn, ExpectedActions))
    ClientEngineeringMessage(TEXT("Search unavailable. Check the holding and remaining actions."));
}

void ASkaldPlayerController::ServerOfferArtifacts_Implementation(int32 Turn, int32 Mask) {
  if (EnsureTurnManager(TEXT("ArtifactOffer"))) TurnManager->OfferArtifacts(this, Turn, Mask);
}

bool ATurnManager::SearchArtifact(ASkaldPlayerController* Caller, int32 SiteId, int32 Turn, int32 ExpectedActions) {
  if (!Caller || !CanAcceptStrategicCommand() || CurrentPhase != ETurnPhase::EndActions ||
      GetActiveController() != Caller) return false;
  auto* Seat = Caller->GetPlayerState<ASkaldPlayerState>();
  if (!Seat || Seat->IsEliminated || Seat->Campaign.Version != 1 || Turn <= 0 ||
      Seat->Campaign.Turn != Turn || ExpectedActions != Seat->Campaign.EndActions.Num()) return false;
  auto* Map = ResolveWorldMap();
  auto* Site = Map ? Map->GetTerritoryById(SiteId) : nullptr;
  if (!Site || Site->OwningPlayer != Seat || !Site->bAtlasRules || Site->Unrest.bNeutral) return false;
  int32 Seen = 0;
  for (const ATerritory* T : Map->Territories)
    if (T) Seen |= T->Relics.Held | T->Relics.Retired;
  for (auto *PC : GetControllers())
    if (auto *Side = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr)
      Seen |= Side->Campaign.Fleet.Cargo.Artifacts;
  auto& History = Seat->Campaign.EndActions;
  if (!SkaldRelics::Valid(Seen) || SkaldRelics::Check(History, SiteId, Site->ArmyUnits,
      Site->bIsCapital, Site->Relics.Used(), Seen, Seat->Campaign.LeftFor(SkaldFate::Order::Search)) != SkaldRelics::Reason::Ready) return false;

  auto DrawFace = [this](int Sides) {
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
    if (!ArtifactTestRolls.IsEmpty()) {
      const int32 Face = ArtifactTestRolls[0];
      ArtifactTestRolls.RemoveAt(0);
      if (Face >= 1 && Face <= Sides) return Face;
    }
#else
    (void)this;
#endif
    return FMath::RandRange(1, Sides);
  };
  TArray<int32> Rolls;
  const auto Draw=SkaldRelics::Search(Seen,[&](int Sides){
    const int32 Value=DrawFace(Sides);
    Rolls.Add(Sides);
    Rolls.Add(Value);
    return Value;
  },Seat->Campaign.Fate()==22);
  auto& Order = Seat->Campaign.RecordOrder(SkaldFate::Order::Search);
  Order.TerritoryID = SiteId;
  Order.SearchDie = Draw.Die;
  Order.RarityDie = Draw.Rarity;
  Order.TableDie = Draw.Table;
  Order.Rerolls = Draw.Rerolls;
  Order.Discovery = SkaldRelics::Bit(Draw.Index);
  ++Site->Relics.Attempts;
  Site->Relics.bDiscovered = Order.Discovery != 0;
  Site->Relics.Held |= Order.Discovery;
  Site->ForceNetUpdate();
  Seat->ForceNetUpdate();
  const FString Notice = Site->TerritoryName + TEXT("    /    ") + SkaldRelics::Recap(Order);
  UE_LOG(LogTemp, Display, TEXT("[ArtifactSearch] %s"), *Notice);
  if (!Seat->bIsAI) {
    Caller->ClientCouncilRoll(FString(TEXT("Artifact search   /   "))+Site->TerritoryName,
        SkaldRelics::Recap(Order),Rolls,Order.Discovery);
  }
  return true;
}

void ATurnManager::OfferArtifacts(ASkaldPlayerController* Caller, int32 Turn, int32 Mask) {
  if (!Caller || !CanAcceptStrategicCommand() || CurrentPhase != ETurnPhase::Revolt ||
      GetActiveController() != Caller || !SkaldRelics::Valid(Mask)) return;
  auto* Seat = Caller->GetPlayerState<ASkaldPlayerState>();
  if (!Seat || Seat->IsEliminated || Seat->Campaign.Version != 1 || Turn <= 0 ||
      Seat->Campaign.Turn != Turn || !Seat->Campaign.bChoosingRelics ||
      (Mask & ~Seat->Campaign.EligibleRelics)) return;
  auto* Map = ResolveWorldMap();
  if (!Map || Map->Territories.IsEmpty()) return;
  int32 Remaining = Mask;
  TArray<ATerritory*> Recipients;
  for (ATerritory* Site : Map->Territories) {
    if (!Site || Site->OwningPlayer != Seat) continue;
    if (Site->Unrest.DueTurn > 0 && Site->Unrest.DueTurn <= Turn) return;
    const int32 Here = Site->Relics.Held & Mask;
    if (!Site->bIsCapital || !Here) continue;
    if ((Remaining & Here) != Here || Site->ArmyUnits > MAX_int32 - SkaldRelics::Value(Here, Seat->Campaign.Fate()==27)) return;
    Recipients.Add(Site);
    Remaining &= ~Here;
  }
  if (Remaining) return;
  Seat->Campaign.bChoosingRelics = false;
  Seat->Campaign.EligibleRelics = 0;
  for (ATerritory* Site : Recipients) {
    const int32 Here = Site->Relics.Held & Mask;
    Site->Relics.Held &= ~Here;
    Site->Relics.Retired |= Here;
    // GarrisonPoints() reserves the first points of the capital stack.
    Site->ArmyUnits += SkaldRelics::Value(Here, Seat->Campaign.Fate()==27);
    Site->RefreshAppearance();
    Site->ForceNetUpdate();
  }
  Seat->ForceNetUpdate();
  ProcessRevolts();
}
