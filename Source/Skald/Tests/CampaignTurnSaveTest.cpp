#include "SkaldSaveGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "SkaldSaveGameLibrary.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#include "Skald_PlayerState.h"
#include "Skald_AIController.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "WorldMap.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldCampaignTurnSaveTest,
    "Skald.Campaign.EndActions.SaveRoundTrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldCampaignTurnSaveTest::RunTest(const FString&) {
  auto *Save = NewObject<USkaldSaveGame>();
  Save->GameFlow.CurrentPhase = ETurnPhase::EndActions;
  auto &Seat = Save->Players.AddDefaulted_GetRef().Campaign;
  Seat.Version = 1;
  Seat.Turn = 2;
  Seat.bOpensRound = true;
  Seat.AttackTargets.Add(12);
  for (int32 Points : {2, 3}) {
    auto &Transfer = Seat.EndActions.AddDefaulted_GetRef();
    Transfer.TerritoryID = 7;
    Transfer.Points = Points;
  }

  TArray<uint8> Bytes;
  if (!TestTrue(TEXT("Serialize campaign"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
  auto *Loaded = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
  if (!TestNotNull(TEXT("Read campaign"), Loaded) ||
      !TestEqual(TEXT("Seat count"), Loaded->Players.Num(), 1)) return false;
  auto &Restored = Loaded->Players[0].Campaign;
  TestTrue(TEXT("Action phase"), Loaded->GameFlow.CurrentPhase == ETurnPhase::EndActions);
  TestTrue(TEXT("Selected opener"), Restored.bOpensRound);
  TestTrue(TEXT("Attack history"), Restored.AttackTargets.Contains(12));
  TestEqual(TEXT("One remaining action"), SkaldCampaign::Remaining(Restored.EndActions.Num()), 1);
  TestEqual(TEXT("Incoming points locked"), Restored.Fortifiable(7, 7), 2);
  SkaldCampaign::BeginTurn(Restored, [](SkaldCampaign::OpeningStep) {});
  TestEqual(TEXT("Next round"), Restored.Turn, 3);
  TestEqual(TEXT("Fresh budget"), SkaldCampaign::Remaining(Restored.EndActions.Num()), 3);
  TestEqual(TEXT("Old locks cleared"), Restored.Fortifiable(7, 7), 7);
  TestTrue(TEXT("Old targets cleared"), Restored.AttackTargets.IsEmpty());
  return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldCampaignEndActionsRestoreTest,
    "Skald.Campaign.EndActions.RestoreAndContinue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldCampaignEndActionsRestoreTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  UWorld* World = Fixture.Get();
  if (!TestNotNull(TEXT("World"), World)) return false;
  auto* GameMode = World->SpawnActor<ASkaldGameMode>();
  Skald::Tests::AttachGameModeToWorld(World, GameMode);
  auto* Controller = World->SpawnActor<ASkaldPlayerController>();
  auto* State = World->SpawnActor<ASkaldPlayerState>();
  auto* Opponent = World->SpawnActor<ASkaldPlayerController>();
  auto* OpponentState = World->SpawnActor<ASkaldPlayerState>();
  Opponent->PlayerState = OpponentState;
  OpponentState->SetOwner(Opponent);
  OpponentState->SetPlayerId(102);
  Controller->PlayerState = State;
  State->SetOwner(Controller);
  State->SetPlayerId(101);

  auto* Save = NewObject<USkaldSaveGame>();
  Save->GameFlow.bTurnsStarted = true;
  Save->GameFlow.CurrentPhase = ETurnPhase::EndActions;
  Save->GameFlow.TurnNumber = 3;
  Save->GameFlow.RoundNumber = 2;
  Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = 501;
  Save->Controllers.AddDefaulted_GetRef().PlayerId = 501;
  auto& SavedPlayer = Save->Players.AddDefaulted_GetRef();
  SavedPlayer.PlayerID = 501;
  SavedPlayer.DeployableUnits = 0;
  SavedPlayer.Campaign.Version = 1;
  SavedPlayer.Campaign.Turn = 2;
  SavedPlayer.Campaign.bOpensRound = true;
  SavedPlayer.Campaign.AttackTargets.Add(2);
  for (int32 Points : {2, 3}) {
    auto& Transfer = SavedPlayer.Campaign.EndActions.AddDefaulted_GetRef();
    Transfer.TerritoryID = 1;
    Transfer.Points = Points;
  }
  for (int32 Id : {1, 2}) {
    auto& Site = Save->Territories.AddDefaulted_GetRef();
    Site.TerritoryID = Id;
    Site.OwnerPlayerID = 501;
    Site.ArmyUnits = Id == 1 ? 8 : 5;
    Site.bAtlasRules = true;
    Site.AdjacentIDs.Add(3 - Id);
  }
  Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = 502;
  Save->Controllers.AddDefaulted_GetRef().PlayerId = 502;
  auto& OpponentSave = Save->Players.AddDefaulted_GetRef();
  OpponentSave.PlayerID = 502;
  OpponentSave.Faction = ESkaldFaction::Orc;
  OpponentSave.Campaign.Version = 1;
  OpponentSave.Campaign.Turn = 1;
  auto& OpponentSite = Save->Territories.AddDefaulted_GetRef();
  OpponentSite.TerritoryID = 3;
  OpponentSite.OwnerPlayerID = 502;
  OpponentSite.ArmyUnits = 10;
  OpponentSite.IsCapital = true;
  OpponentSite.bAtlasRules = true;
  auto& IsolatedSite = Save->Territories.AddDefaulted_GetRef();
  IsolatedSite.TerritoryID = 4;
  IsolatedSite.OwnerPlayerID = 501;
  IsolatedSite.ArmyUnits = 2;
  IsolatedSite.bAtlasRules = true;
  FText Error;
  if (!TestTrue(TEXT("Valid end-action snapshot"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save, Error))) return false;
  const FString Slot = TEXT("Automation_CampaignEndActions_") + FGuid::NewGuid().ToString();
  if (!TestTrue(TEXT("Write isolated slot"), USkaldSaveGameLibrary::SaveSkaldGame(Save, Slot, 0))) return false;
  auto* Loaded = USkaldSaveGameLibrary::LoadSkaldGame(Slot, 0);
  UGameplayStatics::DeleteGameInSlot(Slot, 0);
  if (!TestNotNull(TEXT("Read isolated slot"), Loaded)) return false;
  auto* Game = World->GetGameInstance<USkaldGameInstance>();
  Game->LoadedSaveGame = Loaded;
  if (!GameMode->HasActorBegunPlay()) GameMode->DispatchBeginPlay();
  FSkaldGameModeAutomationAccessor::RegisterPlayer(GameMode, Controller);
  FSkaldGameModeAutomationAccessor::RegisterPlayer(GameMode, Opponent);
  auto* Map = World->SpawnActor<AWorldMap>();
  auto* Source = World->SpawnActor<ATerritory>();
  auto* Target = World->SpawnActor<ATerritory>();
  Source->TerritoryID = 1;
  Target->TerritoryID = 2;
  auto* EnemySite = World->SpawnActor<ATerritory>();
  EnemySite->TerritoryID = 3;
  auto* Isolated = World->SpawnActor<ATerritory>();
  Isolated->TerritoryID = 4;
  Map->Territories = {Source, Target, EnemySite, Isolated};
  FSkaldGameModeAutomationAccessor::TryInitializeWorldAndStart(*GameMode);

  auto* Turns = GameMode->GetTurnManager();
  if (!TestNotNull(TEXT("Restored turn manager"), Turns)) return false;
  TestNull(TEXT("Save consumed"), Game->LoadedSaveGame);
  // Registration can replace the temporary PlayerState. Inspect the actual restored owner.
  Controller = Turns->GetActiveController();
  if (!TestNotNull(TEXT("Restored controller"), Controller)) return false;
  State = Controller->GetPlayerState<ASkaldPlayerState>();
  if (!TestNotNull(TEXT("Restored player state"), State)) return false;
  TestEqual(TEXT("Restored stable ID"), State->GetStablePlayerId(), 501);
  TestEqual(TEXT("Phase restored"), Turns->GetCurrentPhase(), ETurnPhase::EndActions);
  TestEqual(TEXT("Round restored"), Turns->GetStrategicRoundNumber(), 2);
  TestEqual(TEXT("No duplicate grant"), State->DeployableUnits, 0);
  TestEqual(TEXT("Two committed actions persisted"), State->Campaign.EndActions.Num(), 2);
  TestEqual(TEXT("Original troops remain mobile"), State->Campaign.Fortifiable(1, Source->MobilePoints()), 2);
  TestEqual(TEXT("Attack targets preserved"), State->Campaign.AttackTargets.Num(), 1);
  TestTrue(TEXT("Restored owner"), Source->OwningPlayer == State);
  TestTrue(TEXT("Restored adjacency"), Source->AdjacentTerritories.Contains(Target));
  TestEqual(TEXT("Source restored"), Source->ArmyUnits, 8);
  TestEqual(TEXT("Target restored"), Target->ArmyUnits, 5);
  Controller->ServerHandleMove(1, 4, 1);
  Controller->ServerHandleMove(1, 2, 0);
  TestEqual(TEXT("Invalid amount and disconnected route do not spend actions"), State->Campaign.EndActions.Num(), 2);
  TestEqual(TEXT("Isolated territory unchanged"), Isolated->ArmyUnits, 2);
  Controller->ServerHandleMove(1, 2, 3);
  TestEqual(TEXT("Locked arrivals rejected"), State->Campaign.EndActions.Num(), 2);
  Controller->ServerHandleMove(1, 2, 2);
  TestEqual(TEXT("Third action committed"), State->Campaign.EndActions.Num(), 3);
  TestEqual(TEXT("Source reconciles"), Source->ArmyUnits, 6);
  TestEqual(TEXT("Destination reconciles"), Target->ArmyUnits, 7);
  Controller->ServerHandleMove(1, 2, 1);
  TestEqual(TEXT("Fourth action rejected"), State->Campaign.EndActions.Num(), 3);
  TestEqual(TEXT("Source unchanged"), Source->ArmyUnits, 6);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldCampaignAIFinishTest,
    "Skald.Campaign.EndActions.AICompletion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldCampaignAIFinishTest::RunTest(const FString&) {
  for (const bool bPreexistingLadder : {false, true}) {
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World)) return false;
    auto* Mode = World->SpawnActor<ASkaldGameMode>();
    Skald::Tests::AttachGameModeToWorld(World, Mode);
    auto* GameState = Mode->GetGameState<ASkaldGameState>();
    auto* Turns = World->SpawnActor<ATurnManager>();
    auto* AI = World->SpawnActor<ASkaldAIController>();
    auto* Human = World->SpawnActor<ASkaldPlayerController>();
    auto* AIState = World->SpawnActor<ASkaldPlayerState>();
    auto* HumanState = World->SpawnActor<ASkaldPlayerState>();
    AI->PlayerState = AIState;
    Human->PlayerState = HumanState;
    AIState->SetPlayerId(101);
    HumanState->SetPlayerId(202);
    AIState->SetOwner(AI);
    HumanState->SetOwner(Human);
    AIState->bIsAI = true;
    AIState->Campaign.Version = HumanState->Campaign.Version = 1;
    AIState->Campaign.Turn = 1;
    AIState->Campaign.bOpensRound = true;
    GameState->AddPlayerState(AIState);
    GameState->AddPlayerState(HumanState);
    Turns->RegisterController(AI);
    Turns->RegisterController(Human);
    auto* Map = World->SpawnActor<AWorldMap>();
    for (int32 Id : {1, 2, 3}) {
      auto* Site = World->SpawnActor<ATerritory>();
      Site->TerritoryID = Id;
      Site->OwningPlayer = Id < 3 ? AIState : HumanState;
      Site->ArmyUnits = Id == 2 ? 12 : 10;
      Site->bIsCapital = Id != 2;
      Site->bAtlasRules = true;
      Map->Territories.Add(Site);
    }
    Map->Territories[0]->AdjacentTerritories = {Map->Territories[1], Map->Territories[2]};
    Map->Territories[1]->AdjacentTerritories = {Map->Territories[0]};
    Map->Territories[2]->AdjacentTerritories = {Map->Territories[0]};
    if (bPreexistingLadder) {
      SkaldWorks::Stock Stock;
      Stock.Qty[SkaldWorks::Ladders] = 1;
      Map->Territories[0]->Equipment.Write(Stock);
    }
    FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode, Map, Turns);
    auto* Game = World->GetGameInstance<USkaldGameInstance>();
    Game->SavedTurnIndex = 0;
    Game->SavedTurnPlayerId = AIState->GetStablePlayerId();
    Game->SavedTurnPhase = ETurnPhase::EndActions;
    Game->bResumeTurns = true;
    if (!TestTrue(TEXT("Resume AI action phase"), Turns->AttemptResumeSavedTurnState())) return false;
    Skald::Tests::TickAutomationTimers(*World, 100, 0.25f);
    TestTrue(TEXT("AI hands turn to human"), Turns->GetActiveController() == Human);
    TestEqual(TEXT("Human first turn"), HumanState->Campaign.Turn, 1);
    TestEqual(TEXT("Human first grant"), HumanState->DeployableUnits, 7);
    TestTrue(TEXT("AI within action budget"), AIState->Campaign.EndActions.Num() <= 3);
    TestTrue(TEXT("AI spends an engineering action on its capital"), AIState->Campaign.EndActions.ContainsByPredicate(
        [](const auto& Action) { return Action.bEngineering && Action.TerritoryID == 1; }));
    TestEqual(TEXT("AI constructs and preserves one ladder token"),
        Map->Territories[0]->Equipment.Read().Qty[SkaldWorks::Ladders] +
        Map->Territories[1]->Equipment.Read().Qty[SkaldWorks::Ladders], 1);
    TestEqual(TEXT("AI reinforces a supplied capital instead of building a second ladder"),
        Map->Territories[0]->Equipment.Read().Qty[SkaldWorks::Gate], bPreexistingLadder ? 1 : 0);
    TestEqual(TEXT("AI round unchanged"), AIState->Campaign.Turn, 1);
    AI->EndTurn();
    TestTrue(TEXT("Inactive AI cannot skip human turn"), Turns->GetActiveController() == Human);
  }
  return true;
}
#endif
