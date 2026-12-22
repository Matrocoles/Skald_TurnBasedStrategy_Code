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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldEngineeringSaveTest,
    "Skald.Campaign.Engineering.RestoreOrders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldEngineeringSaveTest::RunTest(const FString&) {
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
  Save->SaveSchemaVersion = 2;
  TestTrue(TEXT("Pre-equipment snapshot"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Save->SaveSchemaVersion = USkaldSaveGame::CurrentSchemaVersion;
  SkaldWorks::Stock Stock;
  Stock.Qty[SkaldWorks::Pair] = 1;
  Stock.Qty[SkaldWorks::Ballista] = 2;
  Save->Territories[0].Equipment.Write(Stock);
  auto& Order = Player.Campaign.EndActions.AddDefaulted_GetRef();
  Order.TerritoryID = 1;
  Order.bEngineering = true;
  auto& Move = Player.Campaign.EndActions.AddDefaulted_GetRef();
  Move.TerritoryID = 2;
  Move.Points = 1;
  SkaldWorks::Stock Shipment;
  Shipment.Qty[SkaldWorks::Ladders] = 1;
  Move.Cargo.Write(Shipment);
  Save->Territories[1].Equipment = Move.Cargo;
  if (!TestTrue(TEXT("Legal mixed actions"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error))) return false;
  TArray<uint8> Bytes;
  if (!TestTrue(TEXT("Save"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
  auto* Loaded = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
  if (!Loaded || !TestTrue(TEXT("Reload"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Loaded, Error)) ||
      Loaded->Players.Num()!=1 || Loaded->Territories.Num()!=2) return false;
  const auto& History = Loaded->Players[0].Campaign.EndActions;
  TestEqual(TEXT("One action left"), SkaldCampaign::Remaining(History.Num()), 1);
  TestFalse(TEXT("No second order"), SkaldCampaign::CanEngineer(History, 1, true));
  TestEqual(TEXT("Recovered pair preserved"), Loaded->Territories[0].Equipment.Read().LadderToken(), int32(SkaldWorks::Pair));
  const auto Delivered = Loaded->Territories[1].Equipment.Read();
  TestEqual(TEXT("Delivered"), Delivered.Qty[SkaldWorks::Ladders], 1);
  TestTrue(TEXT("Arrival locked"), SkaldWorks::Available(Delivered, History, 2).Fits(0));
  Move.Cargo.Counts.Reset();
  Move.Cargo.Counts.Add(1);
  TestFalse(TEXT("Truncated inventory"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Shipment.Qty[SkaldWorks::Boat] = 1;
  Move.Cargo.Write(Shipment);
  TestFalse(TEXT("Not enough escorts"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Move.Cargo = Save->Territories[1].Equipment;
  auto Repeat = Player.Campaign.EndActions[0];
  Player.Campaign.EndActions.Add(Repeat);
  TestFalse(TEXT("Repeated capital"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  Player.Campaign.EndActions.Pop();
  Stock.Qty[SkaldWorks::Gate] = 2;
  Save->Territories[0].Equipment.Write(Stock);
  TestFalse(TEXT("Stacked gates"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldEngineeringAssaultTest,
    "Skald.Campaign.Engineering.CapitalAssaultAndReturn",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldEngineeringAssaultTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  UWorld* World = Fixture.Get();
  if (!TestNotNull(TEXT("World"), World)) return false;
  auto* Mode = World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World, Mode);
  auto* Turns = World->SpawnActor<ATestTurnManagerNoTravel>();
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
  for (int32 Id=1; Id<=4; ++Id) {
    auto* Site = World->SpawnActor<ATerritory>();
    Site->TerritoryID = Id;
    Site->OwningPlayer = Id == 1 ? Owner : Opponent;
    Site->ArmyUnits = Id == 1 ? 55 : 10;
    Site->bIsCapital = Site->bAtlasRules = true;
    Map->Territories.Add(Site);
  }
  auto* Source = Map->GetTerritoryById(1);
  auto* Empty = Map->GetTerritoryById(2);
  auto* Enemy = Map->GetTerritoryById(3);
  Empty->BecomeNeutral(0, ESkaldFaction::Dwarf);
  Source->AdjacentTerritories = {Empty, Enemy};
  Empty->AdjacentTerritories = {Source};
  Enemy->AdjacentTerritories = {Source};
  FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode, Map, Turns);
  auto* Game = World->GetGameInstance<USkaldGameInstance>();
  Game->SavedTurnIndex = 0;
  Game->SavedTurnPlayerId = Owner->GetStablePlayerId();
  Game->SavedTurnPhase = ETurnPhase::Attack;
  Game->bResumeTurns = true;
  if (!TestTrue(TEXT("Restore attack phase"), Turns->AttemptResumeSavedTurnState())) return false;
  Active->ServerHandleAttack(1,2,20,false);
  TestTrue(TEXT("No ladder rejects empty capital assault"), Empty->Unrest.bNeutral && Source->ArmyUnits == 55);
  SkaldWorks::Stock Stock;
  Stock.Qty[SkaldWorks::Single] = Stock.Qty[SkaldWorks::Pair] = 1;
  Source->Equipment.Write(Stock);
  Active->ServerHandleAttack(1,2,19,false);
  TestTrue(TEXT("Nineteen points rejected"), Empty->Unrest.bNeutral && Source->ArmyUnits == 55);
  Active->ServerHandleAttack(1,2,20,false);
  TestTrue(TEXT("Twenty points plus ladder occupy empty neutral capital"), Empty->OwningPlayer == Owner && Empty->ArmyUnits == 20);
  TestEqual(TEXT("Smallest ladder lands"), Empty->Equipment.Read().Qty[SkaldWorks::Single], 1);
  TestEqual(TEXT("Origin loses one ladder"), Source->Equipment.Read().Qty[SkaldWorks::Single], 0);
  TestEqual(TEXT("Origin retains remaining 35 points"), Source->ArmyUnits, 35);
  Active->ServerHandleAttack(1,3,20,false);
  if (!TestTrue(TEXT("External assault prepared"), Turns->HasPendingBattlePreparation())) return false;
  const auto Battle = Turns->GetPendingBattlePreparation();
  TestEqual(TEXT("Pair committed"), Battle.AssaultLadderToken, int32(SkaldWorks::Pair));
  TestEqual(TEXT("Ladder retained during prep"), Source->Equipment.Read().Qty[SkaldWorks::Pair], 1);
  Rival->ServerRequestRetreat();
  TestTrue(TEXT("External capital cannot retreat"), Turns->HasPendingBattlePreparation());
  Turns->NotifyPlayerReadyForBattle(Battle.AttackerPlayerID, true);
  Turns->NotifyPlayerReadyForBattle(Battle.DefenderPlayerID, true);
  TestTrue(TEXT("Battle launches"), Turns->bTriggerCalled);
  Game->PendingBattle = Battle;
  Game->bPendingBattleResolution = true;
  Game->PendingBattleResolution.bValid = true;
  Game->PendingBattleResolution.AttackerCommittedArmyCost = 20;
  Game->PendingBattleResolution.DefenderCommittedArmyCost = 10;
  Game->PendingBattleResolution.AttackerSurvivorArmyCost = 12;
  Turns->ResolveGridBattleResult();
  TestTrue(TEXT("Surviving army occupies capital"), Enemy->OwningPlayer == Owner && Enemy->ArmyUnits == 12);
  TestEqual(TEXT("Pair removed at resolution"), Source->Equipment.Read().Qty[SkaldWorks::Pair], 0);
  TestEqual(TEXT("Pair retained at battle site"), Enemy->Equipment.Read().Qty[SkaldWorks::Pair], 1);
  Turns->ResolveGridBattleResult();
  TestEqual(TEXT("Duplicate result cannot duplicate equipment"), Enemy->Equipment.Read().Qty[SkaldWorks::Pair], 1);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldEngineeringAuthorityTest,
    "Skald.Campaign.Engineering.AuthoritativeOrders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldEngineeringAuthorityTest::RunTest(const FString&) {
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
  FString Error;
  const int32 Resources = Owner->Resources;
  TestFalse(TEXT("Out of turn"), Mode->ApplyCapitalEngineering(Rival, 5, SkaldWorks::Ladders, Error));
  TestFalse(TEXT("Foreign capital"), Mode->ApplyCapitalEngineering(Active, 5, SkaldWorks::Ladders, Error));
  TestFalse(TEXT("Regular territory"), Mode->ApplyCapitalEngineering(Active, 4, SkaldWorks::Ladders, Error));
  TestFalse(TEXT("Recovered ladder cannot be built"), Mode->ApplyCapitalEngineering(Active, 1, SkaldWorks::Pair, Error));
  TestFalse(TEXT("Invalid order"), Mode->ApplyCapitalEngineering(Active, 1, 255, Error));
  TestEqual(TEXT("Rejections spend no action"), Owner->Campaign.EndActions.Num(), 0);
  const int32 Orders[] = {SkaldWorks::Ladders, SkaldWorks::Ram, SkaldWorks::Tower, SkaldWorks::Trebuchet,
      SkaldWorks::Boat, SkaldWorks::FixedTrebuchet, SkaldWorks::Ballista, SkaldWorks::Gate};
  for (int32 Index=0; Index<UE_ARRAY_COUNT(Orders); ++Index) {
    // Independent subsequent turn fixtures retain inventory and reset only the action history.
    if (Index % 3 == 0) Owner->Campaign.EndActions.Reset();
    const int32 Id = Index % 3 + 1;
    auto* Site = Map->GetTerritoryById(Id);
    TestTrue(TEXT("Legal construction"), Mode->ApplyCapitalEngineering(Active, Id, Orders[Index], Error));
    TestEqual(TEXT("Correct token"), Site->Equipment.Read().Qty[Orders[Index]], 1);
    TestFalse(TEXT("Duplicate capital order"), Mode->ApplyCapitalEngineering(Active, Id, Orders[Index], Error));
    if (Index % 3 == 2)
      TestFalse(TEXT("Fourth action from unused capital rejected"), Mode->ApplyCapitalEngineering(Active, 6, SkaldWorks::Gate, Error));
  }
  Owner->Campaign.EndActions.Reset();
  auto* Yard = Map->GetTerritoryById(1);
  TestTrue(TEXT("Emplace mobile trebuchet"), Mode->ApplyCapitalEngineering(Active, 1, SkaldWorks::Emplace, Error));
  TestEqual(TEXT("Mobile consumed"), Yard->Equipment.Read().Qty[SkaldWorks::Trebuchet], 0);
  TestEqual(TEXT("Defensive token created"), Yard->Equipment.Read().Qty[SkaldWorks::FixedTrebuchet], 1);
  Owner->Campaign.EndActions.Reset();
  TestTrue(TEXT("Mobilize defensive trebuchet"), Mode->ApplyCapitalEngineering(Active, 1, SkaldWorks::Mobilize, Error));
  TestEqual(TEXT("Mobile restored"), Yard->Equipment.Read().Qty[SkaldWorks::Trebuchet], 1);
  TestEqual(TEXT("Fixed consumed"), Yard->Equipment.Read().Qty[SkaldWorks::FixedTrebuchet], 0);
  TestEqual(TEXT("No cost in troops"), Yard->ArmyUnits, 35);
  TestEqual(TEXT("No resource cost"), Owner->Resources, Resources);
  auto* Destination = Map->GetTerritoryById(4);
  Yard->AdjacentTerritories = {Destination};
  Destination->AdjacentTerritories = {Yard};
  SkaldWorks::Stock Cargo;
  Cargo.Qty[SkaldWorks::Ladders] = Cargo.Qty[SkaldWorks::Trebuchet] = 1;
  FSkaldStores Manifest;
  Manifest.Write(Cargo);
  Active->ServerFortifyWithEquipment(1,4,1,Manifest);
  TestEqual(TEXT("Two tokens require two escorts"), Owner->Campaign.EndActions.Num(), 1);
  TestEqual(TEXT("Rejected cargo cannot move troops"), Yard->ArmyUnits, 35);
  Cargo.Qty[SkaldWorks::Trebuchet] = 0;
  Manifest.Write(Cargo);
  Active->ServerFortifyWithEquipment(1,4,1,Manifest);
  TestEqual(TEXT("One escort transports one ladder token"), Destination->Equipment.Read().Qty[SkaldWorks::Ladders], 1);
  TestEqual(TEXT("Cargo transport spends one action"), Owner->Campaign.EndActions.Num(), 2);
  TestEqual(TEXT("Escort moves with army"), Destination->ArmyUnits, 36);
  Active->ServerFortifyWithEquipment(4,1,1,Manifest);
  TestEqual(TEXT("Arrived equipment cannot move again this turn"), Destination->Equipment.Read().Qty[SkaldWorks::Ladders], 1);
  TestEqual(TEXT("Rejected second transfer consumes no action"), Owner->Campaign.EndActions.Num(), 2);
  FSkaldStores EmptyManifest;
  EmptyManifest.Write(SkaldWorks::Stock{});
  Active->ServerFortifyWithEquipment(1,4,1,EmptyManifest);
  TestEqual(TEXT("Troops can move without baggage"), Destination->ArmyUnits, 37);
  TestEqual(TEXT("Unselected trebuchet remains at origin"), Yard->Equipment.Read().Qty[SkaldWorks::Trebuchet], 1);
  TestEqual(TEXT("Zero cargo still spends one action"), Owner->Campaign.EndActions.Num(), 3);
  // Controlled exhausted normal budget, then exercise real validated orders.
  Owner->Campaign.FateRound = Owner->Campaign.Turn;
  for (int32 Card : {13,18,29}) {
    Owner->Campaign.FateHistory = {Card};
    Owner->Campaign.EndActions.Reset();
    for (int32 I=0; I<3; ++I) Owner->Campaign.RecordOrder(SkaldFate::Order::Move).Points=1;
    // Card 29 reserves its unrestricted bonus on the first order. Three normal
    // actions are represented by explicitly marking those seeded prior orders.
    for (auto& Prior : Owner->Campaign.EndActions) Prior.bFateBonus=false;
    if (Card==18) TestFalse(TEXT("Steel cannot construct other equipment"), Mode->ApplyCapitalEngineering(Active,6,SkaldWorks::Boat,Error));
    TestTrue(TEXT("Eligible fourth construction"), Mode->ApplyCapitalEngineering(Active,6,SkaldWorks::Ladders,Error));
    TestTrue(TEXT("Fourth construction marked as bonus"), Owner->Campaign.EndActions.Last().bFateBonus);
    TestFalse(TEXT("Fifth action remains prohibited"), Mode->ApplyCapitalEngineering(Active,2,SkaldWorks::Ladders,Error));
    TestFalse(TEXT("Cannot reuse capital"), Mode->ApplyCapitalEngineering(Active,6,SkaldWorks::Ladders,Error));
  }
  Owner->Campaign.FateHistory={14};
  Owner->Campaign.EndActions.Reset();
  for (int32 I=0; I<3; ++I) Owner->Campaign.RecordOrder(SkaldFate::Order::Build).bEngineering=true;
  TestFalse(TEXT("Forced March cannot build"), Mode->ApplyCapitalEngineering(Active,6,SkaldWorks::Ladders,Error));
  TestTrue(TEXT("Forced March permits fourth fortification"), Map->FortifyWithEquipment(Yard,Destination,1,EmptyManifest));
  TestTrue(TEXT("Fourth move marked as bonus"),Owner->Campaign.EndActions.Last().bFateBonus);
  TestFalse(TEXT("No fifth fortification"),Map->FortifyWithEquipment(Yard,Destination,1,EmptyManifest));
  return true;
}
#endif
