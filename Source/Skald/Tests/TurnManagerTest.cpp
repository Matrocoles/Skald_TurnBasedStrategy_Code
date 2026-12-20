#include "TurnManagerTest.h"

#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Skald_PlayerController.h"
#include "Skald_AIController.h"
#include "Skald_GameState.h"
#include "Skald_PlayerState.h"
#include "Skald_GameInstance.h"
#include "Engine/World.h"
#include "Territory.h"
#include "WorldMap.h"
#include "UObject/UnrealType.h"

namespace {

int32 GetCurrentTurnIndex(ATurnManager *TurnManager) {
  if (!TurnManager) {
    return INDEX_NONE;
  }

  if (FIntProperty *Prop = FindFProperty<FIntProperty>(
          ATurnManager::StaticClass(), TEXT("CurrentIndex"))) {
    return Prop->GetPropertyValue_InContainer(TurnManager);
  }

  return INDEX_NONE;
}

} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldTurnManagerPhaseTest, "Skald.TurnManager.PhaseTransitions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerPhaseTest::RunTest(const FString& Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld* World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATurnManager* TM = World->SpawnActor<ATurnManager>();
  ASkaldPlayerController* PC = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerState* PS = World->SpawnActor<ASkaldPlayerState>();
  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("PlayerController"), PC);
  TestNotNull(TEXT("PlayerState"), PS);
  if (!TM || !PC || !PS) {
    return false;
  }

  AWorldMap* Map = World->SpawnActor<AWorldMap>();
  ATerritory* Territory = World->SpawnActor<ATerritory>();
  if (!TestNotNull(TEXT("World map"), Map) ||
      !TestNotNull(TEXT("Territory"), Territory)) {
    return false;
  }
  Territory->TerritoryID = 1;
  Territory->OwningPlayer = PS;
  Map->RegisterTerritory(Territory);
  PC->PlayerState = PS;
  TM->RegisterController(PC);
  TM->StartTurns();

  TestEqual(TEXT("Initial phase"), TM->GetCurrentPhase(), ETurnPhase::Reinforcement);
  TM->AdvancePhase();
  TestEqual(TEXT("After reinforcement"), TM->GetCurrentPhase(), ETurnPhase::Attack);
  TM->AdvancePhase();
  TestEqual(TEXT("After attack"), TM->GetCurrentPhase(), ETurnPhase::Engineering);
  TM->AdvancePhase();
  TestEqual(TEXT("After engineering"), TM->GetCurrentPhase(), ETurnPhase::Treasure);
  TM->AdvancePhase();
  TestEqual(TEXT("After treasure"), TM->GetCurrentPhase(), ETurnPhase::Movement);
  TM->AdvancePhase();
  TestEqual(TEXT("After movement"), TM->GetCurrentPhase(), ETurnPhase::EndTurn);
  TM->AdvancePhase();
  TestEqual(TEXT("After end turn"), TM->GetCurrentPhase(), ETurnPhase::Revolt);
  TM->AdvancePhase();
  TestEqual(TEXT("Stays in revolt"), TM->GetCurrentPhase(), ETurnPhase::Revolt);

  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldTurnManagerInitiativeTest, "Skald.TurnManager.InitiativeSort", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerInitiativeTest::RunTest(const FString& Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld* World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATurnManager* TM = World->SpawnActor<ATurnManager>();
  ASkaldPlayerController* PC1 = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerController* PC2 = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerState* PS1 = World->SpawnActor<ASkaldPlayerState>();
  ASkaldPlayerState* PS2 = World->SpawnActor<ASkaldPlayerState>();
  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("PlayerController1"), PC1);
  TestNotNull(TEXT("PlayerController2"), PC2);
  TestNotNull(TEXT("PlayerState1"), PS1);
  TestNotNull(TEXT("PlayerState2"), PS2);
  if (!TM || !PC1 || !PC2 || !PS1 || !PS2) {
    return false;
  }

  PC1->PlayerState = PS1;
  PC2->PlayerState = PS2;
  PS1->InitiativeRoll = 2;
  PS2->InitiativeRoll = 5;

  TM->RegisterController(PC1);
  TM->RegisterController(PC2);
  TM->SortControllersByInitiative();

  const TArray<ASkaldPlayerController*> Controllers = TM->GetControllers();
  TestEqual(TEXT("Controller count"), Controllers.Num(), 2);
  TestTrue(TEXT("Highest initiative first"), Controllers[0] == PC2);
  TestTrue(TEXT("Lowest initiative second"), Controllers[1] == PC1);

  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldTurnManagerPendingBattleClearsTest,
                                 "Skald.TurnManager.PendingBattleClears",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerPendingBattleClearsTest::RunTest(const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATestTurnManagerNoTravel *TM = World->SpawnActor<ATestTurnManagerNoTravel>();
  TestNotNull(TEXT("TurnManager"), TM);
  if (!TM) {
    return false;
  }

  TestFalse(TEXT("No pending battle initially"), TM->HasPendingBattlePreparation());

  FS_BattlePayload Battle;
  Battle.AttackerPlayerID = 1;
  Battle.DefenderPlayerID = 2;
  Battle.FromTerritoryID = 10;
  Battle.TargetTerritoryID = 20;
  Battle.bAttackerIsAI = false;
  Battle.bDefenderIsAI = false;

  TM->RequestPrepareBattle(Battle);
  TestTrue(TEXT("Pending battle after request"),
           TM->HasPendingBattlePreparation());

  TM->NotifyPlayerReadyForBattle(1, true);
  TestTrue(TEXT("Still pending after single ready"),
           TM->HasPendingBattlePreparation());

  TM->NotifyPlayerReadyForBattle(2, true);

  TestTrue(TEXT("TriggerGridBattle invoked"), TM->bTriggerCalled);
  TestEqual(TEXT("Battle payload forwarded"),
            TM->CapturedBattle.FromTerritoryID, Battle.FromTerritoryID);
  TestFalse(TEXT("Pending battle cleared"), TM->HasPendingBattlePreparation());

  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldRepeatedAttackRetreatTest,
    "Skald.TurnManager.RepeatedAttackRetreat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldRepeatedAttackRetreatTest::RunTest(const FString&) {
  Skald::Tests::FScopedAutomationTestWorld Fixture;
  UWorld* World = Fixture.Get();
  if (!World) {
    return false;
  }

  auto* Manager = World->SpawnActor<ATestTurnManagerNoTravel>();
  auto* Game = World->GetGameInstance<USkaldGameInstance>();
  auto* State = World->SpawnActor<ASkaldGameState>();
  World->SetGameState(State);
  auto* Attacker = World->SpawnActor<ASkaldPlayerController>();
  auto* Defender = World->SpawnActor<ASkaldAIController>();
  auto* AttackState = World->SpawnActor<ASkaldPlayerState>();
  auto* DefendState = World->SpawnActor<ASkaldPlayerState>();
  AttackState->SetPlayerId(101);
  DefendState->SetPlayerId(202);
  DefendState->bIsAI = true;
  Attacker->PlayerState = AttackState;
  Defender->PlayerState = DefendState;
  State->AddPlayerState(AttackState);
  State->AddPlayerState(DefendState);
  Manager->RegisterController(Attacker);
  Manager->RegisterController(Defender);

  auto* Map = World->SpawnActor<AWorldMap>();
  auto* Source = World->SpawnActor<ATerritory>();
  auto* Target = World->SpawnActor<ATerritory>();
  auto* Destination = World->SpawnActor<ATerritory>();
  Source->TerritoryID = 1;
  Target->TerritoryID = 2;
  Destination->TerritoryID = 3;
  Source->OwningPlayer = AttackState;
  Target->OwningPlayer = DefendState;
  Destination->OwningPlayer = DefendState;
  Source->ArmyUnits = 12;
  Target->ArmyUnits = 1;
  Destination->ArmyUnits = 3;
  Map->Territories = {Source, Target, Destination};

  Manager->StartTurns(Attacker);
  Manager->AdvancePhase();
  FS_BattlePayload Battle;
  Battle.AttackerPlayerID = AttackState->GetStablePlayerId();
  Battle.DefenderPlayerID = DefendState->GetStablePlayerId();
  Battle.FromTerritoryID = 1;
  Battle.TargetTerritoryID = 2;
  Battle.ArmyCountSent = 6;
  Battle.DefenderArmyCount = 1;
  Battle.bDefenderIsAI = true;
  Manager->HandleAttackConfirmed(Battle);
  Manager->NotifyPlayerReadyForBattle(Battle.AttackerPlayerID, true);
  TestTrue(TEXT("First attack launches"), Manager->bTriggerCalled);

  Game->bIsInBattleMap = true;
  Manager->ResolveGridBattleResult();
  TestTrue(TEXT("An early result callback cannot leave the tactical map"), Game->bIsInBattleMap);
  Game->bIsInBattleMap = false;

  Game->PendingBattle = Battle;
  Game->bPendingBattleResolution = true;
  Game->PendingBattleResolution.bValid = true;
  Game->PendingBattleResolution.AttackerCommittedArmyCost = 6;
  Game->PendingBattleResolution.DefenderCommittedArmyCost = 1;
  Game->PendingBattleResolution.DefenderSurvivorArmyCost = 1;
  Manager->ResolveGridBattleResult();
  TestFalse(TEXT("Battle resolution releases the overworld"), Game->bTurnStateFrozenForTravel);
  const int32 SourceAfterCommit = Source->ArmyUnits;
  const int32 TargetAfterCommit = Target->ArmyUnits;
  Manager->ResolveGridBattleResult();
  TestEqual(TEXT("Duplicate result leaves the source garrison unchanged"), Source->ArmyUnits, SourceAfterCommit);
  TestEqual(TEXT("Duplicate result leaves the target garrison unchanged"), Target->ArmyUnits, TargetAfterCommit);

  Target->AdjacentTerritories = {Destination};
  Battle.ArmyCountSent = 5;
  Manager->bTriggerCalled = false;
  Manager->HandleAttackConfirmed(Battle);
  TestTrue(TEXT("Second attack prepares in the same phase"), Manager->HasPendingBattlePreparation());
  Skald::Tests::TickAutomationTimers(*World, 3, 0.1f);
  TestFalse(TEXT("AI retreat clears preparation"), Manager->HasPendingBattlePreparation());
  TestFalse(TEXT("Retreat does not stream a battle"), Manager->bTriggerCalled);
  TestFalse(TEXT("Retreat releases the overworld"), Game->bTurnStateFrozenForTravel);
  TestEqual(TEXT("Attacker retains the source garrison"), Source->ArmyUnits, 1);
  TestTrue(TEXT("Attacker captures the evacuated territory"), Target->OwningPlayer == AttackState);
  TestEqual(TEXT("Committed troops occupy the captured territory"), Target->ArmyUnits, 5);
  TestEqual(TEXT("Defender's troops reach the adjacent territory"), Destination->ArmyUnits, 4);
  TestEqual(TEXT("Attack phase continues"), Manager->GetCurrentPhase(), ETurnPhase::Attack);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldTurnManagerAIWaitsForPlayerTest,
                                 "Skald.TurnManager.AIWaitsForPlayerReady",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerAIWaitsForPlayerTest::RunTest(const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATestTurnManagerNoTravel *TM = World->SpawnActor<ATestTurnManagerNoTravel>();
  TestNotNull(TEXT("TurnManager"), TM);
  if (!TM) {
    return false;
  }

  FS_BattlePayload Battle;
  Battle.AttackerPlayerID = 1;
  Battle.DefenderPlayerID = 2;
  Battle.FromTerritoryID = 10;
  Battle.TargetTerritoryID = 20;
  Battle.bAttackerIsAI = false;
  Battle.bDefenderIsAI = true;

  TM->RequestPrepareBattle(Battle);

  const FSkaldBattleReadyState InitialState = TM->GetPendingReadyState();
  TestFalse(TEXT("Defender AI waits for player readiness"),
            InitialState.bDefenderReady);
  TestFalse(TEXT("Human attacker starts unready"), InitialState.bAttackerReady);
  TestTrue(TEXT("Pending battle awaiting confirmations"),
           TM->HasPendingBattlePreparation());
  TestFalse(TEXT("Battle has not been triggered before confirmations"),
            TM->bTriggerCalled);

  TM->NotifyPlayerReadyForBattle(1, true);

  TestTrue(TEXT("Battle triggers once player confirms"), TM->bTriggerCalled);
  TestFalse(TEXT("Pending battle clears after trigger"),
            TM->HasPendingBattlePreparation());

  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FSkaldTurnManagerPromptMatchesWithoutPlayerIdTest,
    "Skald.TurnManager.PreparePromptMatchesWithoutPlayerId",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerPromptMatchesWithoutPlayerIdTest::RunTest(
    const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATestTurnManagerNoTravel *TM = World->SpawnActor<ATestTurnManagerNoTravel>();
  ATestBattlePromptController *AttackerController =
      World->SpawnActor<ATestBattlePromptController>();
  ATestBattlePromptController *DefenderController =
      World->SpawnActor<ATestBattlePromptController>();
  ASkaldPlayerState *AttackerPS = World->SpawnActor<ASkaldPlayerState>();
  ASkaldPlayerState *DefenderPS = World->SpawnActor<ASkaldPlayerState>();

  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("AttackerController"), AttackerController);
  TestNotNull(TEXT("DefenderController"), DefenderController);
  TestNotNull(TEXT("AttackerPlayerState"), AttackerPS);
  TestNotNull(TEXT("DefenderPlayerState"), DefenderPS);
  if (!TM || !AttackerController || !DefenderController || !AttackerPS ||
      !DefenderPS) {
    return false;
  }

  AttackerController->PlayerState = AttackerPS;
  DefenderController->PlayerState = DefenderPS;
  AttackerPS->PlayerDisplayName = TEXT("Alpha");
  DefenderPS->PlayerDisplayName = TEXT("Bravo");

  TM->RegisterController(AttackerController);
  TM->RegisterController(DefenderController);

  FS_BattlePayload Battle;
  Battle.FromTerritoryID = 1;
  Battle.TargetTerritoryID = 2;
  Battle.AttackerPlayerID = 42;
  Battle.DefenderPlayerID = 77;
  Battle.AttackerDisplayName = TEXT("Alpha");
  Battle.DefenderDisplayName = TEXT("Bravo");

  FSkaldBattleReadyState ReadyState;
  ReadyState.AttackerPlayerID = Battle.AttackerPlayerID;
  ReadyState.DefenderPlayerID = Battle.DefenderPlayerID;
  ReadyState.bAttackerReady = false;
  ReadyState.bDefenderReady = false;

  TM->ForcePendingBattleState(Battle, ReadyState);

  TestFalse(TEXT("Attacker prompt initially hidden"),
            AttackerController->bPromptVisible);
  TestFalse(TEXT("Defender prompt initially hidden"),
            DefenderController->bPromptVisible);

  TM->InvokeBroadcastPreparePrompt(Battle,
                                   TEXT("PromptMatchesWithoutPlayerIdTest"));

  TestTrue(TEXT("Attacker receives prompt despite missing PlayerId"),
           AttackerController->bPromptVisible);
  TestTrue(TEXT("Defender receives prompt despite missing PlayerId"),
           DefenderController->bPromptVisible);

  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FSkaldTurnManagerReturnMapPrefersPendingBattleTest,
    "Skald.TurnManager.ReturnMapPrefersPendingBattle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerReturnMapPrefersPendingBattleTest::RunTest(
    const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATurnManager *TM = World->SpawnActor<ATurnManager>();
  USkaldGameInstance *GI = World->GetGameInstance<USkaldGameInstance>();
  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("GameInstance"), GI);
  if (!TM || !GI) {
    return false;
  }

  FS_BattlePayload Battle;
  Battle.ReturnMap = TEXT("/Game/Maps/WorldMap");
  TM->SetPendingBattlePayload(Battle);

  FS_BattlePayload GIBattle;
  GIBattle.ReturnMap = TEXT("/Game/Maps/SomeOtherMap");
  GI->PendingBattle = GIBattle;
  GI->SetPendingReturnMap(TEXT("/Game/Maps/FallbackMap"));

  FString ResolvedMap;
  FString ResolvedSource;
  const bool bResolved =
      TM->ResolveBattleReturnMapNameForTesting(ResolvedMap, ResolvedSource);

  TestTrue(TEXT("Resolved return map"), bResolved);
  TestEqual(TEXT("PendingBattle takes precedence"), ResolvedSource,
            FString(TEXT("PendingBattle.ReturnMap")));
  TestEqual(TEXT("Resolved canonical map"), ResolvedMap,
            FString(TEXT("/Game/Maps/WorldMap")));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FSkaldTurnManagerReturnMapUsesGameInstancePendingBattleTest,
    "Skald.TurnManager.ReturnMapUsesGameInstancePendingBattle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerReturnMapUsesGameInstancePendingBattleTest::RunTest(
    const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATurnManager *TM = World->SpawnActor<ATurnManager>();
  USkaldGameInstance *GI = World->GetGameInstance<USkaldGameInstance>();
  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("GameInstance"), GI);
  if (!TM || !GI) {
    return false;
  }

  TM->SetPendingBattlePayload(FS_BattlePayload());

  FS_BattlePayload GIBattle;
  GIBattle.ReturnMap = TEXT("/Game/Maps/WorldMap");
  GI->PendingBattle = GIBattle;
  GI->SetPendingReturnMap(TEXT("/Game/Maps/FallbackMap"));

  FString ResolvedMap;
  FString ResolvedSource;
  const bool bResolved =
      TM->ResolveBattleReturnMapNameForTesting(ResolvedMap, ResolvedSource);

  TestTrue(TEXT("Resolved return map"), bResolved);
  TestEqual(TEXT("GameInstance pending battle used"), ResolvedSource,
            FString(TEXT("GameInstance.PendingBattle.ReturnMap")));
  TestEqual(TEXT("Resolved canonical map"), ResolvedMap,
            FString(TEXT("/Game/Maps/WorldMap")));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FSkaldTurnManagerReturnMapUsesPendingReturnMapTest,
    "Skald.TurnManager.ReturnMapUsesPendingReturnMap",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerReturnMapUsesPendingReturnMapTest::RunTest(
    const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATurnManager *TM = World->SpawnActor<ATurnManager>();
  USkaldGameInstance *GI = World->GetGameInstance<USkaldGameInstance>();
  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("GameInstance"), GI);
  if (!TM || !GI) {
    return false;
  }

  TM->SetPendingBattlePayload(FS_BattlePayload());
  GI->PendingBattle = FS_BattlePayload();
  GI->SetPendingReturnMap(TEXT("/Game/Maps/WorldMap"));

  FString ResolvedMap;
  FString ResolvedSource;
  const bool bResolved =
      TM->ResolveBattleReturnMapNameForTesting(ResolvedMap, ResolvedSource);

  TestTrue(TEXT("Resolved return map"), bResolved);
  TestEqual(TEXT("GameInstance pending return map used"), ResolvedSource,
            FString(TEXT("GameInstance.PendingReturnMap")));
  TestEqual(TEXT("Resolved canonical map"), ResolvedMap,
            FString(TEXT("/Game/Maps/WorldMap")));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldTurnManagerSkipsEliminatedTest,
                                 "Skald.TurnManager.SkipEliminatedPlayers",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)
bool FSkaldTurnManagerSkipsEliminatedTest::RunTest(const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  TestNotNull(TEXT("World created"), World);
  if (!World) {
    return false;
  }

  ATurnManager *TM = World->SpawnActor<ATurnManager>();
  ASkaldPlayerController *PC1 = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerController *PC2 = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerController *PC3 = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerState *PS1 = World->SpawnActor<ASkaldPlayerState>();
  ASkaldPlayerState *PS2 = World->SpawnActor<ASkaldPlayerState>();
  ASkaldPlayerState *PS3 = World->SpawnActor<ASkaldPlayerState>();
  AWorldMap *WorldMap = World->SpawnActor<AWorldMap>();

  TestNotNull(TEXT("TurnManager"), TM);
  TestNotNull(TEXT("PlayerController1"), PC1);
  TestNotNull(TEXT("PlayerController2"), PC2);
  TestNotNull(TEXT("PlayerController3"), PC3);
  TestNotNull(TEXT("PlayerState1"), PS1);
  TestNotNull(TEXT("PlayerState2"), PS2);
  TestNotNull(TEXT("PlayerState3"), PS3);
  TestNotNull(TEXT("WorldMap"), WorldMap);
  if (!TM || !PC1 || !PC2 || !PC3 || !PS1 || !PS2 || !PS3 || !WorldMap) {
    return false;
  }

  PC1->PlayerState = PS1;
  PC2->PlayerState = PS2;
  PC3->PlayerState = PS3;
  PS1->InitiativeRoll = 3;
  PS2->InitiativeRoll = 2;
  PS3->InitiativeRoll = 1;

  TM->RegisterController(PC1);
  TM->RegisterController(PC2);
  TM->RegisterController(PC3);

  ATerritory *T1 = World->SpawnActor<ATerritory>();
  ATerritory *T2 = World->SpawnActor<ATerritory>();
  ATerritory *T3 = World->SpawnActor<ATerritory>();
  TestNotNull(TEXT("Territory1"), T1);
  TestNotNull(TEXT("Territory2"), T2);
  TestNotNull(TEXT("Territory3"), T3);
  if (!T1 || !T2 || !T3) {
    return false;
  }

  WorldMap->Territories = {T1, T2, T3};

  TM->StartTurns();
  TestEqual(TEXT("Initial controller index"), GetCurrentTurnIndex(TM), 0);

  TM->AdvanceTurn();
  TestEqual(TEXT("Second controller active"), GetCurrentTurnIndex(TM), 1);

  PS2->IsEliminated = true;
  TM->AdvanceTurn();
  TestEqual(TEXT("Skips eliminated controller"), GetCurrentTurnIndex(TM), 1);
  TestEqual(TEXT("Remaining controller count"), TM->GetControllers().Num(), 2);

  PS3->IsEliminated = true;
  TM->AdvanceTurn();
  TestEqual(TEXT("Wraps to first controller when others eliminated"),
            GetCurrentTurnIndex(TM), 0);
  TestEqual(TEXT("Single controller remains"), TM->GetControllers().Num(), 1);

  return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FSkaldBattleResultAcknowledgementTest,
    "Skald.TurnManager.BattleResultAcknowledgement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldBattleResultAcknowledgementTest::RunTest(const FString &Parameters) {
  Skald::Tests::FScopedAutomationTestWorld TestWorld;
  UWorld *World = TestWorld.Get();
  if (!TestNotNull(TEXT("World"), World)) {
    return false;
  }

  ATurnManager *Manager = World->SpawnActor<ATurnManager>();
  ASkaldPlayerController *Player = World->SpawnActor<ASkaldPlayerController>();
  ASkaldPlayerState *State = World->SpawnActor<ASkaldPlayerState>();
  USkaldGameInstance *GameInstance = World->GetGameInstance<USkaldGameInstance>();
  if (!TestNotNull(TEXT("Turn manager"), Manager) ||
      !TestNotNull(TEXT("Player controller"), Player) ||
      !TestNotNull(TEXT("Player state"), State) ||
      !TestNotNull(TEXT("Game instance"), GameInstance)) {
    return false;
  }

  State->SetPlayerId(12);
  FIntProperty *StableIdProperty = FindFProperty<FIntProperty>(
      ASkaldPlayerState::StaticClass(), TEXT("StablePlayerId"));
  if (!TestNotNull(TEXT("Stable player ID property"), StableIdProperty)) {
    return false;
  }
  StableIdProperty->SetPropertyValue_InContainer(State, 42);
  Player->PlayerState = State;
  Player->SetTurnManager(Manager);
  Manager->RegisterController(Player);

  Player->ServerAcknowledgeBattleResults();
  TestTrue(TEXT("A close unrelated to a resolving battle does not skip review"),
           Manager->BeginBattleResultAcknowledgementWindow());
  Player->ServerAcknowledgeBattleResults();
  TestFalse(TEXT("Closing clears the wait when stable and raw IDs differ"),
            Manager->IsAwaitingBattleResultAcknowledgement());

  GameInstance->bPendingBattleResolution = true;
  Player->ServerAcknowledgeBattleResults();
  GameInstance->bPendingBattleResolution = false;
  TestFalse(TEXT("A close before world resolution is counted"),
            Manager->BeginBattleResultAcknowledgementWindow());

  TestTrue(TEXT("A subsequent battle starts a fresh review"),
           Manager->BeginBattleResultAcknowledgementWindow());
  TestTrue(TEXT("Missing acknowledgements have a scheduled timeout"),
           World->GetTimerManager().TimerExists(Manager->BattleResultAckTimeoutHandle));
  Manager->ExpireBattleResultAcknowledgements();
  TestFalse(TEXT("Timeout releases the wait"),
            Manager->IsAwaitingBattleResultAcknowledgement());
  return true;
}

#endif  // WITH_AUTOMATION_TESTS
