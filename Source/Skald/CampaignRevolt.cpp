#include "CampaignRevolt.h"
#include "CampaignIncome.h"
#include "Skald_TurnManager.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_GameInstance.h"
#include "Skald_GameMode.h"
#include "Territory.h"
#include "WorldMap.h"
#include "Engine/World.h"
#include "FighterDataLibrary.h"

void ATerritory::RecordConquest(ASkaldPlayerState *Captor) {
  if (!Captor || Captor->Campaign.Version != 1) return;
  Relics.ChangeOwner();
  const bool Cleared = SkaldRevolt::Exempt(OwningPlayer && OwningPlayer != Captor,
      Unrest.ClearedOwner, Unrest.ClearedTurn, Captor->GetStablePlayerId(), Captor->Campaign.Turn);
  Unrest = FSkaldUnrest{};
  Unrest.bCleared = Cleared;
  if (!Cleared) Unrest.DueTurn = Captor->Campaign.Turn + 1;
  ForceNetUpdate();
}

void ATerritory::BecomeNeutral(int32 Points, ESkaldFaction ForceFaction) {
  Relics.ChangeOwner();
  OwningPlayer = nullptr;
  ArmyUnits = FMath::Max(0, Points);
  Unrest = FSkaldUnrest{};
  Unrest.bNeutral = Unrest.bNewNeutral = true;
  Unrest.NeutralFaction = ForceFaction;
  ForceNetUpdate();
}

namespace {
bool RevoltDue(const ATerritory *Site, const ASkaldPlayerState *Seat) {
  return Site && Seat && Site->OwningPlayer == Seat && Site->Unrest.DueTurn > 0 &&
         Site->Unrest.DueTurn <= Seat->Campaign.Turn;
}
int32 RevoltAdjustment(const ATerritory *Site, const AWorldMap *Map) {
  int32 Owned = 0;
  for (const ATerritory *T : Map->Territories)
    if (T && T->ContinentID == Site->ContinentID && T->OwningPlayer == Site->OwningPlayer) ++Owned;
  const bool Complete = Site->ContinentID >= 1 && Site->ContinentID <= 6 &&
      Owned == SkaldCampaign::RealmSize[Site->ContinentID];
  bool Enclosed = true;
  for (const ATerritory *T : Site->AdjacentTerritories) {
    if (!T) continue;
    if ((Site->TerritoryName == TEXT("Frayton") && T->TerritoryName == TEXT("Killbrooke")) ||
        (Site->TerritoryName == TEXT("Killbrooke") && T->TerritoryName == TEXT("Frayton"))) continue;
    if (T->OwningPlayer != Site->OwningPlayer) Enclosed = false;
  }
  return SkaldRevolt::Modifier(Site->ArmyUnits, Enclosed, Site->bIsCapital, Complete);
}
}

void ASkaldPlayerController::ServerResolveRevolt_Implementation(int32 Site, int32 Turn, ESkaldFaction Choice) {
  if (EnsureTurnManager(TEXT("Revolt"))) TurnManager->ChooseRevolt(this, Site, Turn, Choice);
}

void ATurnManager::ScheduleRevolts() {
  if (HasAuthority() && CurrentPhase == ETurnPhase::Revolt)
    GetWorldTimerManager().SetTimer(RevoltTimer, this, &ATurnManager::ProcessRevolts, .65f, false);
}

void ATurnManager::ProcessRevolts() {
  if (!HasAuthority() || CurrentPhase != ETurnPhase::Revolt || IsMatchComplete()) return;
  auto *Leader = GetActiveController();
  auto *Seat = Leader ? Leader->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (!Seat || Seat->Campaign.Version != 1) return;
  auto *Map = ResolveWorldMap();
  if (!CanAcceptStrategicCommand() || !Map || Map->Territories.IsEmpty()) {
    ScheduleRevolts();
    return;
  }
  ATerritory *Next = nullptr;
  for (ATerritory *Site : Map->Territories) {
    if (!RevoltDue(Site, Seat)) continue;
    if (Site->Unrest.Die) { Next = Site; break; }
    if (!Next || Site->TerritoryID < Next->TerritoryID) Next = Site;
  }
  if (!Next) {
    int32 Present = 0;
    for (ATerritory* Site : Map->Territories)
      if (Site && Site->bIsCapital && Site->OwningPlayer == Seat)
        Present |= Site->Relics.Held;
    Seat->Campaign.EligibleRelics &= Present;
    Seat->Campaign.bChoosingRelics = Seat->Campaign.EligibleRelics != 0;
    Seat->ForceNetUpdate();
    if (Seat->Campaign.bChoosingRelics) {
      if (Seat->bIsAI) OfferArtifacts(Leader, Seat->Campaign.Turn, Seat->Campaign.EligibleRelics);
      return;
    }
    CurrentPhase = ETurnPhase::Reinforcement;
    ApplyReinforcementsAndResources(Seat, TEXT("AfterRevolts"));
    BroadcastCurrentPhase();
    Leader->StartTurn();
    return;
  }
  if (!Next->Unrest.Die) {
    if (Seat->bIsAI) ChooseRevolt(Leader, Next->TerritoryID, Seat->Campaign.Turn, ESkaldFaction::None);
    else Leader->ClientOpeningMessage(TEXT("Revolts   /   Select a marked territory to check loyalty"));
    return;
  }
  if (Seat->Campaign.AmnestySite) {
    if (Seat->bIsAI) ResolveAmnesty(Leader, Seat->Campaign.AmnestySite, Seat->Campaign.Turn, true);
    return;
  }
  for (auto *Other : GetControllers()) {
    auto *Rival = Other ? Other->GetPlayerState<ASkaldPlayerState>() : nullptr;
    if (!Rival || Rival == Seat || Rival->IsEliminated) continue;
    const int32 Points = SkaldRevolt::Strength(Next->ArmyUnits) + int32(Seat->Campaign.Fate()==9);
    TArray<ESkaldFaction> Options;
    for (int32 Index = 1; Index <= int32(ESkaldFaction::Ravpack); ++Index) {
      const auto Pick = ESkaldFaction(Index);
      if (Pick == Seat->Faction || Pick == Rival->Faction) continue;
      TArray<int32> Selection;
      if (SkaldRevolt::FullRoster(UFighterDataLibrary::GetFightersForFaction(Other, Pick), Points, Selection))
        Options.Add(Pick);
    }
    if (Options.IsEmpty()) {
      UE_LOG(LogTemp, Error, TEXT("[Revolt] No unused faction can field %d points."), Points);
      for (auto *PC : GetControllers())
        if (PC && PC->GetPlayerState<ASkaldPlayerState>() && !PC->GetPlayerState<ASkaldPlayerState>()->bIsAI) PC->ClientOpeningMessage(TEXT("Revolt paused. No eligible roster in faction data."));
      return;
    }
    if (Rival->bIsAI)
      ChooseRevolt(Other, Next->TerritoryID, Seat->Campaign.Turn, Options[0]);
    else
      Other->ClientRevolutionaries(Next->TerritoryID, Seat->Campaign.Turn,
          Next->TerritoryName, Points, Options);
    return;
  }
  ScheduleRevolts();
}

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
void ATurnManager::SetRevoltTestRoll(int32 SiteId, int32 Die, int32 BoardDie) {
  if (HasAuthority() && SiteId > 0 && Die >= 1 && Die <= 6 && BoardDie >= 1 && BoardDie <= 6)
    RevoltTestRolls.Add(SiteId, FIntPoint(Die, BoardDie));
}
#endif

void ATurnManager::ChooseRevolt(ASkaldPlayerController *Caller, int32 SiteId, int32 Turn, ESkaldFaction Choice) {
  if (!Caller || !CanAcceptStrategicCommand() || CurrentPhase != ETurnPhase::Revolt) return;
  auto *Leader = GetActiveController();
  auto *Seat = Leader ? Leader->GetPlayerState<ASkaldPlayerState>() : nullptr;
  auto *Map = ResolveWorldMap();
  auto *Site = Map ? Map->GetTerritoryById(SiteId) : nullptr;
  if (!RevoltDue(Site, Seat) || Seat->Campaign.Version != 1 || Seat->Campaign.Turn != Turn) return;
  auto &Local = Site->Unrest;
  if (Seat->Campaign.AmnestySite) return;
  if (Choice == ESkaldFaction::None) {
    if (Caller != Leader) return;
    for (ATerritory *T : Map->Territories)
      if (RevoltDue(T, Seat) && T->Unrest.Die) return;
    int32 BoardRoll = 0;
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
    if (FIntPoint* Input = RevoltTestRolls.Find(SiteId)) {
      Local.Die = Input->X;
      BoardRoll = Input->Y;
      RevoltTestRolls.Remove(SiteId);
      UE_LOG(LogTemp, Display, TEXT("[RevoltFixture] supplied Site=%d Die=%d Board=%d"), SiteId, Local.Die, BoardRoll);
    }
#endif
    if (!Local.Die) Local.Die = FMath::RandRange(1,6);
    Local.Adjustment = RevoltAdjustment(Site, Map) + SkaldFate::Loyalty(Seat->Campaign.Fate());
    const bool Rising = SkaldRevolt::Rises(Local.Die, Local.Adjustment);
    const FString Message = FString::Printf(TEXT("%s   /   D6 %d  %+d  =  %d    %s"),
        *Site->TerritoryName, Local.Die, Local.Adjustment, Local.Die + Local.Adjustment,
        Rising ? TEXT("REVOLT") : TEXT("LOYAL"));
    for (auto *PC : GetControllers()) {
      auto *PS = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
      if (PS && !PS->bIsAI) PC->ClientCouncilRoll(TEXT("Loyalty test"),Message,{6,Local.Die},0);
    }
    UE_LOG(LogTemp, Display, TEXT("[Revolt] %s"), *Message);
    if (Rising && Seat->Campaign.Fate()==10 && !Seat->Campaign.bUsedAmnesty) {
      Seat->Campaign.AmnestySite = SiteId;
      Seat->ForceNetUpdate();
      Site->ForceNetUpdate();
      if (Seat->bIsAI) ResolveAmnesty(Leader, SiteId, Turn, true);
      return;
    }
    if (!Rising) { Local = FSkaldUnrest{}; Local.bCleared = true; }
    else Local.BoardDie = Site->bIsCapital ? 0 : (BoardRoll ? BoardRoll : FMath::RandRange(1,6));
    if (Local.BoardDie) for (auto* Viewer : GetControllers())
      if (Viewer) Viewer->ClientCouncilRoll(TEXT("Revolt battlefield"),Site->TerritoryName,{6,Local.BoardDie},0);
    Site->ForceNetUpdate();
    GetWorldTimerManager().SetTimer(RevoltTimer, this, &ATurnManager::ProcessRevolts, 1.6f, false);
    return;
  }
  auto *Rival = Caller->GetPlayerState<ASkaldPlayerState>();
  if (!Local.Die || !Rival || Rival == Seat || Rival->IsEliminated || !GetControllers().Contains(Caller) ||
      Choice > ESkaldFaction::Ravpack || Choice == Rival->Faction || Choice == Seat->Faction) return;
  const int32 Points = SkaldRevolt::Strength(Site->ArmyUnits) + int32(Seat->Campaign.Fate()==9);
  const auto Roster = UFighterDataLibrary::GetFightersForFaction(Caller, Choice);
  TArray<int32> Selection;
  if (!SkaldRevolt::FullRoster(Roster, Points, Selection)) return;
  FS_BattlePayload Battle;
  Battle.bRevolt = true;
  Battle.RevoltGarrison = Site->GarrisonPoints();
  Battle.RevoltBoardDie = Local.BoardDie;
  Battle.FromTerritoryID = Battle.TargetTerritoryID = SiteId;
  Battle.AttackerPlayerID = Rival->GetStablePlayerId();
  Battle.DefenderPlayerID = Seat->GetStablePlayerId();
  Battle.AttackerFaction = Choice;
  Battle.DefenderFaction = Seat->Faction;
  Battle.bAttackerIsAI = Rival->bIsAI;
  Battle.bDefenderIsAI = Seat->bIsAI;
  Battle.AttackerTerritoryName = Battle.DefenderTerritoryName = Site->TerritoryName;
  Battle.CampaignFaction = Rival->Faction;
  Battle.AttackerDisplayName = Rival->GetResolvedPlayerName();
  Battle.DefenderDisplayName = Seat->GetResolvedPlayerName();
  Battle.ArmyCountSent = Points;
  Battle.DefenderArmyCount = Site->ArmyUnits;
  if (!Rival->bIsAI) Caller->ClientRevolutionaries(0,0,FString(),0,TArray<ESkaldFaction>());
  GetWorldTimerManager().ClearTimer(RevoltTimer);
  HandleAttackConfirmed(Battle);
}

void ASkaldPlayerController::ServerAmnesty_Implementation(int32 SiteId,int32 Turn,bool bReroll) {
  if (EnsureTurnManager(TEXT("RoyalAmnesty"))) TurnManager->ResolveAmnesty(this,SiteId,Turn,bReroll);
}

void ATurnManager::ResolveAmnesty(ASkaldPlayerController* Caller,int32 SiteId,int32 Turn,bool bReroll) {
  if (!HasAuthority() || !Caller || Caller!=GetActiveController() || !CanAcceptStrategicCommand() ||
      CurrentPhase!=ETurnPhase::Revolt || SiteId<=0) return;
  auto* Side = Caller->GetPlayerState<ASkaldPlayerState>();
  auto* Board = ResolveWorldMap();
  auto* Site = Board ? Board->GetTerritoryById(SiteId) : nullptr;
  if (!Side || !RevoltDue(Site,Side) || !Site->Unrest.Die || Side->Campaign.Turn!=Turn ||
      Side->Campaign.Fate()!=10 || Side->Campaign.AmnestySite!=SiteId || Side->Campaign.bUsedAmnesty) return;
  Side->Campaign.AmnestySite=0;
  auto& Check = Site->Unrest;
  if (bReroll) {
    Side->Campaign.bUsedAmnesty=true;
    Check.Die=FMath::RandRange(1,6);
    const bool Rising=SkaldRevolt::Rises(Check.Die,Check.Adjustment);
    for (auto* PC : GetControllers())
      if (PC) PC->ClientCouncilRoll(TEXT("Royal Amnesty"),FString::Printf(TEXT("Royal Amnesty   /   %s   /   %d %+d   /   %s"),
         *Site->TerritoryName,Check.Die,Check.Adjustment,Rising ? TEXT("Revolt") : TEXT("Loyal")),{6,Check.Die},0);
    if (!Rising) { Check=FSkaldUnrest{}; Check.bCleared=true; }
  }
  if (Check.Die && !Site->bIsCapital) Check.BoardDie=FMath::RandRange(1,6);
  if (Check.BoardDie) for (auto* Viewer : GetControllers())
    if (Viewer) Viewer->ClientCouncilRoll(TEXT("Revolt battlefield"),Site->TerritoryName,{6,Check.BoardDie},0);
  Site->ForceNetUpdate();
  Side->ForceNetUpdate();
  ScheduleRevolts();
}
