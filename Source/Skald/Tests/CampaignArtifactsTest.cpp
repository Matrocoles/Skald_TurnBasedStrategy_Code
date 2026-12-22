#include "SkaldSaveGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "SkaldSaveGameLibrary.h"
#include "Skald_GameInstance.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "WorldMap.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"
#include "Tests/TurnManagerTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldArtifactSaveTest,
    "Skald.Campaign.Artifact.RestoreOrders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldArtifactSaveTest::RunTest(const FString&) {
  auto* Save = NewObject<USkaldSaveGame>();
  Save->GameFlow.bTurnsStarted = true;
  Save->GameFlow.CurrentPhase = ETurnPhase::EndActions;
  Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = 42;
  auto& Player = Save->Players.AddDefaulted_GetRef();
  Player.PlayerID = 42;
  Player.Resources = 0;
  Player.DeployableUnits = 0;
  Player.Campaign.Version = Player.Campaign.Turn = 1;
  for (int32 Id : {1, 2}) {
    auto& Site = Save->Territories.AddDefaulted_GetRef();
    Site.TerritoryID = Id;
    Site.OwnerPlayerID = 42;
    Site.IsCapital = Id == 1;
    Site.bAtlasRules = true;
    Site.ArmyUnits = 12;
  }
  FText Error;
  Save->SaveSchemaVersion = 3;
  TestTrue(TEXT("Pre-artifact snapshot"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Save->SaveSchemaVersion = USkaldSaveGame::CurrentSchemaVersion;
  auto& SiteRelics = Save->Territories[1].Relics;
  SiteRelics.Held = 8;
  SiteRelics.Attempts = 1;
  SiteRelics.bDiscovered = true;
  Save->Territories[0].Relics.Retired = 1;
  auto& Search = Player.Campaign.EndActions.AddDefaulted_GetRef();
  Search.TerritoryID = 2;
  Search.SearchDie = 4;
  Search.RarityDie = 7;
  Search.TableDie = 1;
  Search.Discovery = 8;
  TArray<uint8> Bytes;
  if (!TestTrue(TEXT("Save"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
  auto* Loaded = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
  if (!Loaded || !TestTrue(TEXT("Reload"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Loaded, Error)) ||
      Loaded->Players.Num()!=1 || Loaded->Territories.Num()!=2) return false;
  TestEqual(TEXT("Travel lock"), SkaldRelics::Locked(Loaded->Players[0].Campaign.EndActions), 8);
  TestEqual(TEXT("Closed"), Loaded->Territories[1].Relics.Used(), 2);
  TestEqual(TEXT("Permanent retirement"), Loaded->Territories[0].Relics.Retired, 1);
  SiteRelics.Held |= 1;
  TestFalse(TEXT("Duplicate retired item"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  SiteRelics.Held = 8;
  Search.TableDie = 8;
  TestFalse(TEXT("Invalid final table die"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Player.Campaign.EndActions.Reset();
  Player.Campaign.bChoosingRelics = true;
  Player.Campaign.EligibleRelics = 8;
  Save->GameFlow.CurrentPhase = ETurnPhase::Revolt;
  TestFalse(TEXT("Cannot surrender from a field"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  SiteRelics.Held = 0;
  Save->Territories[0].Relics.Held = 8;
  TestTrue(TEXT("Offer after arrival"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldArtifactAuthorityTest,
    "Skald.Campaign.Artifact.AuthoritativeOrders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldArtifactAuthorityTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  UWorld* World = Fixture.Get();
  if (!TestNotNull(TEXT("World"), World)) return false;
  auto* Mode = World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World, Mode);
  auto* Turns = World->SpawnActor<ATurnManager>();
  auto* State = Mode->GetGameState<ASkaldGameState>();
  auto* Active = World->SpawnActor<ASkaldPlayerController>();
  auto* Rival = World->SpawnActor<ASkaldPlayerController>();
  for (auto* Controller : {Active, Rival}) {
    auto* Player = World->SpawnActor<ASkaldPlayerState>();
    Controller->PlayerState = Player;
    Player->SetOwner(Controller);
    Player->SetPlayerId(Controller == Active ? 101 : 202);
    Player->Faction = Controller == Active ? ESkaldFaction::Human : ESkaldFaction::Orc;
    Player->Campaign.Version = 1;
    Player->Campaign.Turn = 2;
    State->AddPlayerState(Player);
    Turns->RegisterController(Controller);
  }
  auto* Owner = Active->GetPlayerState<ASkaldPlayerState>();
  auto* Opponent = Rival->GetPlayerState<ASkaldPlayerState>();
  auto* Map = World->SpawnActor<AWorldMap>();
  for (int32 Id=1; Id<=6; ++Id) {
    auto* Site = World->SpawnActor<ATerritory>();
    Site->TerritoryID = Id;
    Site->OwningPlayer = Id == 5 ? Opponent : Owner;
    Site->ArmyUnits = 35;
    Site->bIsCapital = Id != 4;
    Site->bAtlasRules = true;
    Map->Territories.Add(Site);
  }
  FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode, Map, Turns);
  auto* Game = World->GetGameInstance<USkaldGameInstance>();
  Game->SavedTurnIndex = 0;
  Game->SavedTurnPlayerId = Owner->GetStablePlayerId();
  Game->SavedTurnPhase = ETurnPhase::EndActions;
  Game->bResumeTurns = true;
  if (!TestTrue(TEXT("Restore end phase"), Turns->AttemptResumeSavedTurnState())) return false;
  auto* Field = Map->GetTerritoryById(4);
  auto* Castle = Map->GetTerritoryById(1);
  Field->AdjacentTerritories = {Castle};
  Castle->AdjacentTerritories = {Field};
  Turns->ArtifactTestRolls = {2,4,3,1};
  TestFalse(TEXT("Other seat"), Turns->SearchArtifact(Rival,4,2,0));
  TestFalse(TEXT("Capital"), Turns->SearchArtifact(Active,1,2,0));
  TestFalse(TEXT("Stale turn"), Turns->SearchArtifact(Active,4,1,0));
  TestTrue(TEXT("First miss"), Turns->SearchArtifact(Active,4,2,0));
  TestFalse(TEXT("Replay"), Turns->SearchArtifact(Active,4,2,0));
  TestTrue(TEXT("Second finds Crown"), Turns->SearchArtifact(Active,4,2,1));
  TestEqual(TEXT("Crown held"), Field->Relics.Held, 1);
  TestFalse(TEXT("Closed"), Turns->SearchArtifact(Active,4,2,2));
  FSkaldStores Load;
  Load.Artifacts = 1;
  TestFalse(TEXT("Cannot move discovery"), Map->FortifyWithEquipment(Field,Castle,1,Load));
  auto* SecondField = Map->GetTerritoryById(6);
  SecondField->bIsCapital=false;
  Owner->Campaign.EndActions.Reset();
  Owner->Campaign.FateRound=Owner->Campaign.Turn;
  Owner->Campaign.FateHistory={22};
  Turns->ArtifactTestRolls={3,7,1};
  TestTrue(TEXT("Discovery Fate succeeds on three"),Turns->SearchArtifact(Active,6,2,0));
  TestEqual(TEXT("Three produces lesser relic"),SecondField->Relics.Held,8);
  Owner->Campaign.FateHistory={26};
  Owner->Campaign.EndActions.Reset();
  for (int32 I=0; I<3; ++I) Owner->Campaign.RecordOrder(SkaldFate::Order::Move).Points=1;
  Field->Relics.Attempts=0;
  Field->Relics.bDiscovered=false;
  Turns->ArtifactTestRolls={2};
  TestTrue(TEXT("Hidden Hoard grants fourth search"),Turns->SearchArtifact(Active,4,2,3));
  TestTrue(TEXT("Search recorded as bonus"),Owner->Campaign.EndActions.Last().bFateBonus);
  TestFalse(TEXT("No fifth search"),Turns->SearchArtifact(Active,4,2,4));
  SecondField->Relics = FSkaldRelics{};
  Field->Relics.Attempts=2;
  Field->Relics.bDiscovered=true;
  Owner->Campaign.FateHistory.Reset();
  Owner->Campaign.FateRound=0;
  Owner->Campaign.EndActions.Reset();
  ++Owner->Campaign.Turn;
  TestTrue(TEXT("Next turn delivery"), Map->FortifyWithEquipment(Field,Castle,1,Load));
  TestFalse(TEXT("Cannot relay"), Map->FortifyWithEquipment(Castle,Field,1,Load));
  TestEqual(TEXT("No immediate payout"), Castle->ArmyUnits, 36);
  Castle->Relics.Held |= 8;
  Owner->Campaign.EndActions.Reset();
  ++Owner->Campaign.Turn;
  Owner->Campaign.EligibleRelics = 9;
  Game->SavedTurnPhase = ETurnPhase::Revolt;
  Game->SavedTurnPlayerId = Owner->GetStablePlayerId();
  Game->bResumeTurns = true;
  if (!TestTrue(TEXT("Resume opening"), Turns->AttemptResumeSavedTurnState())) return false;
  Turns->ProcessRevolts();
  TestTrue(TEXT("Wait before grant"), Owner->Campaign.bChoosingRelics);
  Turns->OfferArtifacts(Rival,4,1);
  Turns->OfferArtifacts(Active,4,2);
  TestEqual(TEXT("Invalid claims ignored"), Castle->ArmyUnits, 36);
  Turns->OfferArtifacts(Active,4,1);
  Turns->OfferArtifacts(Active,4,1);
  TestEqual(TEXT("One local grant"), Castle->ArmyUnits, 41);
  TestEqual(TEXT("Keep lesser"), Castle->Relics.Held, 8);
  TestEqual(TEXT("Retire major"), Castle->Relics.Retired, 1);
  TestTrue(TEXT("Continue"), Turns->GetCurrentPhase() == ETurnPhase::Reinforcement);
  Owner->Campaign.FateRound=Owner->Campaign.Turn;
  Owner->Campaign.FateHistory={27};
  Owner->Campaign.EligibleRelics=8;
  Game->SavedTurnPhase=ETurnPhase::Revolt;
  Game->SavedTurnPlayerId=Owner->GetStablePlayerId();
  Game->bResumeTurns=true;
  if (!TestTrue(TEXT("Resume King's Ransom opening"),Turns->AttemptResumeSavedTurnState())) return false;
  Turns->ProcessRevolts();
  Turns->OfferArtifacts(Active,Owner->Campaign.Turn,8);
  TestEqual(TEXT("Ransom lesser is worth four"),Castle->ArmyUnits,45);
  TestEqual(TEXT("Ransom retirement"),Castle->Relics.Retired,9);
  Field->Relics.Held = 16;
  Field->Relics.Retired = 32;
  Field->Relics.Attempts = 2;
  Field->Relics.bDiscovered = true;
  Field->RecordConquest(Opponent);
  TestTrue(TEXT("Conquest preserves custody and retirement, resets allowance"),
      Field->Relics.Held == 16 && Field->Relics.Retired == 32 && !Field->Relics.Used());
  Field->OwningPlayer = Opponent;
  Field->Relics.Attempts = 2;
  Field->Relics.bDiscovered = true;
  Field->BecomeNeutral(4,ESkaldFaction::Dwarf);
  TestTrue(TEXT("Rebels retain item and retirement and reset allowance"),
      Field->Relics.Held == 16 && Field->Relics.Retired == 32 && !Field->Relics.Used());
  return true;
}
#endif
#endif
