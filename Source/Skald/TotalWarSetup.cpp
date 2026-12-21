#include "Skald_GameMode.h"
#include "TotalWarRules.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "WorldMap.h"
#include "Algo/RandomShuffle.h"
#include "Engine/World.h"

namespace {
bool IsOpeningHuman(ASkaldPlayerController *PC) {
  auto *PS = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
  return PS && !PS->bIsAI;
}
FString AtlasKey(const FString &Name) {
  FString Key;
  for (TCHAR Ch : Name) if (FChar::IsAlnum(Ch)) Key.AppendChar(FChar::ToLower(Ch));
  if (Key == TEXT("hazelhallow")) return TEXT("hazelhollow");
  if (Key == TEXT("howlingviel")) return TEXT("howlingveil");
  if (Key == TEXT("timberrock")) return TEXT("timberock");
  if (Key == TEXT("sugiria")) return TEXT("sugira");
  if (Key == TEXT("vulkrum")) return TEXT("volkrum");
  if (Key == TEXT("omenwhick")) return TEXT("omenwick");
  if (Key == TEXT("volkridge")) return TEXT("volcridge");
  return Key;
}
}

bool ASkaldGameMode::DealTabletop() {
  using namespace SkaldTotalWar;
  const auto Players = TurnManager->GetControllers();
  if (Players.Num() != 2) return false;
  ASkaldPlayerState *Sides[2] = {Players[0]->GetPlayerState<ASkaldPlayerState>(),
                                Players[1]->GetPlayerState<ASkaldPlayerState>()};
  if (!Sides[0] || !Sides[1] || Sides[0] == Sides[1]) return false;

  // Validate all rows before changing ownership. Never use table order or
  // physical distance to guess a territory's identity or its neighbours.
  TMap<FString, ATerritory*> Lookup;
  TSet<int32> Ids;
  TArray<FString> Problems;
  for (ATerritory *T : WorldMap->Territories) {
    if (!IsValid(T)) { Problems.Add(TEXT("Invalid actor")); continue; }
    const FString *Alias = TabletopTerritoryAliases.Find(T->TerritoryName);
    const FString Key = AtlasKey(Alias ? *Alias : T->TerritoryName);
    if (Lookup.Contains(Key) || Ids.Contains(T->TerritoryID))
      Problems.Add(TEXT("Duplicate name or ID for ") + T->TerritoryName);
    Lookup.Add(Key, T);
    Ids.Add(T->TerritoryID);
  }
  TArray<ATerritory*> Board, CapitalsDeck, Others;
  for (const auto &Card : Cards) {
    const FString Name(UTF8_TO_TCHAR(Card.Name));
    const FString Key = AtlasKey(Name);
    ATerritory *T = Lookup.FindRef(Key);
    if (!T) Problems.Add(TEXT("Missing ") + Name);
    else {
      Board.Add(T);
      (Card.Capital ? CapitalsDeck : Others).Add(T);
      Lookup.Remove(Key);
    }
  }
  for (const auto &Pair : Lookup) Problems.Add(TEXT("Unexpected ") + Pair.Value->TerritoryName);
  if (!Problems.IsEmpty()) {
    Opening = EOpening::InvalidMap;
    UE_LOG(LogTemp, Error, TEXT("Total War atlas mismatch: %s"), *FString::Join(Problems,TEXT(", ")));
    for (auto *PC : Players) if (IsOpeningHuman(PC)) PC->ClientOpeningMessage(
        TEXT("Map setup stopped. Check the territory table and log. ") + Problems[0]);
    return false;
  }
  for (auto *Side : Sides) {
    Side->bTabletopSetup = true;
    Side->Campaign = FSkaldCampaignSeat{};
    Side->Campaign.Version = 1;
    Side->Resources = 0;
    Side->DeployableUnits = Reserve;
    Side->ResetArmyPlacementDeployments();
    Side->ForceNetUpdate();
    TurnManager->BroadcastResources(Side);
    for (auto &Data : PlayerDataArray) if (Data.PlayerID == Side->GetPlayerId()) {
      Data.Resources = Side->Resources;
      Data.Campaign = Side->Campaign;
      Data.CapitalTerritoryIDs.Reset();
      Data.TerritoriesOwned = Holdings;
      Data.TroopsCount = Holdings;
    }
  }
  UE_LOG(LogTemp, Display, TEXT("SKALD_OPEN deal %d %d %d"), Board.Num(),
         Sides[0]->GetStablePlayerId(), Sides[1]->GetStablePlayerId());
  Algo::RandomShuffle(CapitalsDeck);
  Algo::RandomShuffle(Others);
  CapitalsDeck.Append(Others);
  for (int32 I=0; I<CapitalsDeck.Num(); ++I) {
    ATerritory *T = CapitalsDeck[I];
    T->OwningPlayer = Sides[I%2];
    T->ArmyUnits = 1;
    T->bIsCapital = I < 2 * Capitals;
    T->bAtlasRules = true;
    T->AdjacentTerritories.Reset();
    if (T->bIsCapital)
      for (auto &Data : PlayerDataArray) if (Data.PlayerID == Sides[I%2]->GetPlayerId())
        Data.CapitalTerritoryIDs.Add(T->TerritoryID);
  }
  for (const auto &Link : Links) {
    // Ocean travel needs a delayed voyage. Do not expose it as an ordinary step.
    if (Link.Kind == ERoute::Ocean) continue;
    Board[Link.A]->AdjacentTerritories.Add(Board[Link.B]);
    Board[Link.B]->AdjacentTerritories.Add(Board[Link.A]);
  }
  for (int32 I=0; I<Board.Num(); ++I) {
    Board[I]->Unrest = FSkaldUnrest{};
    Board[I]->TerritoryName = UTF8_TO_TCHAR(Cards[I].Name);
    Board[I]->ContinentID = Cards[I].Realm;
    Board[I]->RefreshAppearance();
    Board[I]->ForceNetUpdate();
  }
  WorldMap->ApplyPrintedAtlas();
  return true;
}

void ASkaldGameMode::ResolveOpeningChoice() {
  const auto Players = TurnManager->GetControllers();
  if (Players.Num() != 2) return;
  auto *A = Players[0]->GetPlayerState<ASkaldPlayerState>();
  auto *B = Players[1]->GetPlayerState<ASkaldPlayerState>();
  if (!A || !B) return;
  const int32 WinnerIndex = SkaldTotalWar::WinnerIndex(A->InitiativeRoll, B->InitiativeRoll);
  if (WinnerIndex == INDEX_NONE) return;
  ChoosingPlayer = Players[WinnerIndex];
  Opening = Opening == EOpening::DeploymentRoll ? EOpening::DeploymentChoice : EOpening::CampaignChoice;
  bStrategicInitiativePromptIssued = false;
  for (auto *PC : Players) if (IsOpeningHuman(PC)) PC->ClientClearStrategicInitiativeOverlay();
  GetWorldTimerManager().SetTimer(OpeningTimer, this, &ASkaldGameMode::PromptOpeningChoice, 1.15f, false);
}

void ASkaldGameMode::PromptOpeningChoice() {
  auto *Winner = ChoosingPlayer.Get();
  auto *PS = Winner ? Winner->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (!PS) return;
  const bool bCampaign = Opening == EOpening::CampaignChoice;
  if (PS->bIsAI) {
    ChooseFirst(Winner, bCampaign, true);
    return;
  }
  for (auto *PC : TurnManager->GetControllers())
    if (IsOpeningHuman(PC)) PC->ClientOpeningChoice(bCampaign, PC == Winner, PS->GetResolvedPlayerName());
}

void ASkaldGameMode::ChooseFirst(ASkaldPlayerController *Caller, bool bCampaign, bool bSelf) {
  if (!HasAuthority() || !Caller || Caller != ChoosingPlayer.Get() ||
      Opening != (bCampaign ? EOpening::CampaignChoice : EOpening::DeploymentChoice)) return;
  const auto Players = TurnManager->GetControllers();
  if (Players.Num()!=2 || !Players.Contains(Caller)) return;
  for (auto *PC : Players) if (!PC->GetPlayerState<ASkaldPlayerState>()) return;
  auto *First = Players[SkaldTotalWar::FirstIndex(Players.IndexOfByKey(Caller), bSelf)];
  UE_LOG(LogTemp, Display, TEXT("SKALD_OPEN choice %d %d %d %d %d"), int32(bCampaign),
      Caller->GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId(),
      First->GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId(),
      Players[0]->GetPlayerState<ASkaldPlayerState>()->InitiativeRoll,
      Players[1]->GetPlayerState<ASkaldPlayerState>()->InitiativeRoll);
  ChoosingPlayer.Reset();
  if (!bCampaign) {
    Opening = EOpening::Placement;
    TurnManager->StartArmyPlacementPhase();
    BeginBatch(First);
    return;
  }

  Opening = EOpening::None;
  for (auto *PC : Players) {
    auto *PS = PC->GetPlayerState<ASkaldPlayerState>();
    PS->bTabletopSetup = false;
    PS->Campaign.bOpensRound = PC == First;
    PS->ForceNetUpdate();
    if (!PS->bIsAI) PC->ClientOpeningMessage(PC == First ? TEXT("You take the first campaign turn") : TEXT("Opponent goes first"));
  }
  if (auto *GI = GetGameInstance<USkaldGameInstance>()) GI->CacheWorldMapSnapshot(GetWorld());
  bTurnsStarted = true;
  TurnManager->StartTurns(First);
  if (auto *State = GetGameState<ASkaldGameState>()) {
    if (TurnManager->HasTurnsStarted() && TurnManager->GetCurrentPhase() == ETurnPhase::Reinforcement)
      UE_LOG(LogTemp,Display,TEXT("SKALD_OPEN start %d"), State->ActivePlayerId);
  }
  HandleWorldInitializationComplete();
}

void ASkaldGameMode::BeginBatch(ASkaldPlayerController *Player) {
  auto *PS = Player->GetPlayerState<ASkaldPlayerState>();
  if (!PS) return;
  PlacingPlayer = Player;
  TurnManager->SelectBatchPlayer(Player);
  TurnManager->BroadcastDeployableUnits(PS);
  for (auto *PC : TurnManager->GetControllers()) {
    if (!IsOpeningHuman(PC)) continue;
    PC->ClientOpeningMessage(PC == Player ?
        FString::Printf(TEXT("Your deployment    /    Place 1 to %d    /    %d left"),
            SkaldTotalWar::BatchLimit(PS->DeployableUnits), PS->DeployableUnits) :
        FString::Printf(TEXT("%s is deploying"), *PS->GetResolvedPlayerName()));
  }
  if (PS->bIsAI || AutoPlacing.Contains(Player))
    GetWorldTimerManager().SetTimer(OpeningTimer, this, &ASkaldGameMode::PlaceComputerBatch, .45f, false);
  else Player->StartTurn();
}

void ASkaldGameMode::AutoPlace(ASkaldPlayerController *Caller) {
  if (!HasAuthority() || !Caller || Opening != EOpening::Placement ||
      Caller != PlacingPlayer.Get() || AutoPlacing.Contains(Caller)) return;
  AutoPlacing.Add(Caller);
  if (auto *Side = Caller->GetPlayerState<ASkaldPlayerState>())
    UE_LOG(LogTemp, Display, TEXT("SKALD_AUTO setup %d reserve %d"), Side->GetStablePlayerId(), Side->DeployableUnits);
  PlaceComputerBatch();
}

void ASkaldGameMode::PlaceComputerBatch() {
  auto *PC = PlacingPlayer.Get();
  auto *PS = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (!PS || (!PS->bIsAI && !AutoPlacing.Contains(PC)) || Opening != EOpening::Placement) return;
  ATerritory *Best = nullptr;
  int32 High = MIN_int32;
  for (ATerritory *T : WorldMap->Territories) {
    if (!T || T->OwningPlayer != PS) continue;
    int32 Score = -T->ArmyUnits;
    for (auto *Other : T->AdjacentTerritories)
      if (Other && Other->OwningPlayer != PS) Score += 2;
    if (Score > High) { High = Score; Best = T; }
  }
  PlaceBatch(PC, Best, SkaldTotalWar::BatchLimit(PS->DeployableUnits));
}

bool ASkaldGameMode::PlaceBatch(ASkaldPlayerController *Caller, ATerritory *T, int32 Amount) {
  if (!HasAuthority() || Opening != EOpening::Placement || !Caller || Caller != PlacingPlayer.Get() ||
      !IsValid(T) || !WorldMap->Territories.Contains(T)) return false;
  auto *PS = Caller->GetPlayerState<ASkaldPlayerState>();
  if (!PS || T->OwningPlayer != PS || !SkaldTotalWar::LegalBatch(Amount, PS->DeployableUnits)) return false;
  PlacingPlayer.Reset();
  T->ArmyUnits += Amount;
  PS->DeployableUnits -= Amount;
  UE_LOG(LogTemp, Display, TEXT("SKALD_OPEN batch %d %d %d %d"),
         PS->GetStablePlayerId(),T->TerritoryID,Amount,PS->DeployableUnits);
  T->RefreshAppearance();
  T->MulticastShowDeploymentFloat(Amount);
  T->ForceNetUpdate();
  PS->ForceNetUpdate();
  TurnManager->BroadcastDeployableUnits(PS);
  for (auto *Other : TurnManager->GetControllers()) {
    auto *OtherPS = Other->GetPlayerState<ASkaldPlayerState>();
    if (Other != Caller && OtherPS && OtherPS->DeployableUnits > 0) {
      BeginBatch(Other);
      return true;
    }
  }
  if (PS->DeployableUnits > 0) BeginBatch(Caller);
  else FinishBatches();
  return true;
}

void ASkaldGameMode::FinishBatches() {
  AutoPlacing.Reset();
  Opening = EOpening::CampaignRoll;
  for (ATerritory *T : WorldMap->Territories) {
    if (!T->bIsCapital) continue;
    T->ArmyUnits += SkaldTotalWar::Garrison;
    T->RefreshAppearance();
    T->MulticastShowDeploymentFloat(SkaldTotalWar::Garrison);
    T->ForceNetUpdate();
  }
  for (auto &Data : PlayerDataArray) Data.TroopsCount = SkaldTotalWar::Regular +
      SkaldTotalWar::Capitals * SkaldTotalWar::Garrison;
  for (auto *PC : TurnManager->GetControllers()) {
    auto *Side = PC->GetPlayerState<ASkaldPlayerState>();
    if (!Side) continue;
    int32 Owned = 0, CapitalsHeld = 0, Total = 0, Guards = 0;
    for (ATerritory *Site : WorldMap->Territories) {
      if (!Site || Site->OwningPlayer != Side) continue;
      ++Owned;
      CapitalsHeld += Site->bIsCapital ? 1 : 0;
      Total += Site->ArmyUnits;
      Guards += Site->GarrisonPoints();
    }
    UE_LOG(LogTemp,Display,TEXT("SKALD_OPEN totals %d %d %d %d %d"),
           Side->GetStablePlayerId(),Owned,CapitalsHeld,Total,Guards);
  }
  BeginStrategicInitiativePhase();
}
