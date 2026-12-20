#include "Misc/AutomationTest.h"

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "Skald_GameInstance.h"
#include "SkaldSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Skald_AIController.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "WorldMap.h"
#include "Territory.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldAIDecisionFlowTest, "Skald.AI.DecisionFlow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldAIDecisionFlowTest::RunTest(const FString& Parameters)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    TestNotNull(TEXT("World created"), World);
    if (!World)
    {
        return false;
    }

    // Create core actors
    ATurnManager* TM = World->SpawnActor<ATurnManager>();
    ASkaldAIController* PC1 = World->SpawnActor<ASkaldAIController>();
    ASkaldPlayerController* PC2 = World->SpawnActor<ASkaldPlayerController>();
    ASkaldGameMode* GameMode = World->SpawnActor<ASkaldGameMode>();
    ASkaldPlayerState* PS1 = World->SpawnActor<ASkaldPlayerState>();
    ASkaldPlayerState* PS2 = World->SpawnActor<ASkaldPlayerState>();
    AWorldMap* Map = World->SpawnActor<AWorldMap>();

    TestNotNull(TEXT("TurnManager"), TM);
    TestNotNull(TEXT("AI Controller"), PC1);
    TestNotNull(TEXT("AI PlayerState"), PS1);
    TestNotNull(TEXT("WorldMap"), Map);
    if (!TM || !PC1 || !PC2 || !PS1 || !PS2 || !Map || !GameMode)
    {
        return false;
    }

    Skald::Tests::AttachGameModeToWorld(World, GameMode);
    ASkaldGameState* GameState = GameMode->GetGameState<ASkaldGameState>();
    if (!TestNotNull(TEXT("GameState"), GameState))
    {
        return false;
    }

    PC1->PlayerState = PS1;
    PS1->SetOwner(PC1);
    PS1->SetPlayerId(1);
    PS1->bIsAI = true;
    GameState->AddPlayerState(PS1);

    PC2->PlayerState = PS2;
    PS2->SetOwner(PC2);
    PS2->SetPlayerId(2);
    GameState->AddPlayerState(PS2);
    TM->RegisterController(PC1);
    TM->RegisterController(PC2);

    // Territories setup
    ATerritory* TA = World->SpawnActor<ATerritory>();
    ATerritory* TB = World->SpawnActor<ATerritory>();
    ATerritory* TC = World->SpawnActor<ATerritory>();
    TestNotNull(TEXT("Territory A"), TA);
    TestNotNull(TEXT("Territory B"), TB);
    TestNotNull(TEXT("Territory C"), TC);
    if (!TA || !TB || !TC)
    {
        return false;
    }

    TA->TerritoryID = 1; TA->OwningPlayer = PS1; TA->ArmyUnits = 30;
    TB->TerritoryID = 2; TB->OwningPlayer = PS2; TB->ArmyUnits = 1;
    TC->TerritoryID = 3; TC->OwningPlayer = PS1; TC->ArmyUnits = 1;

    TA->bIsCapital = true;
    TB->bIsCapital = true;
    TA->AdjacentTerritories = {TB, TC};
    TB->AdjacentTerritories = {TA};
    TC->AdjacentTerritories = {TA};

    Map->Territories = {TA, TB, TC};

    FSkaldGameModeAutomationAccessor::MarkWorldInitialized(*GameMode);
    TM->StartTurns(PC1);
    PS1->DeployableUnits = 4;
    PS1->Resources = 4;

    Skald::Tests::TickAutomationTimers(*World, 100, 0.25f);

    TestEqual(TEXT("Deployable units spent"), PS1->DeployableUnits, 0);
    TestEqual(TEXT("Reinforcement resources spent"), PS1->Resources, 0);
    TestEqual(TEXT("AI leaves non-capital garrison unchanged"), TC->ArmyUnits, 1);
    TestTrue(TEXT("AI waits for the battle preparation handoff"),
             TM->HasPendingBattlePreparation());
    const FS_BattlePayload& Battle = TM->GetPendingBattlePreparation();
    TestEqual(TEXT("AI attacks from its capital"), Battle.FromTerritoryID, TA->TerritoryID);
    TestEqual(TEXT("AI targets the neighboring opponent"), Battle.TargetTerritoryID, TB->TerritoryID);
    TestEqual(TEXT("Defender keeps territory until battle resolves"), TB->OwningPlayer, PS2);
    TestEqual(TEXT("Attack phase stays active pending battle"), TM->GetCurrentPhase(), ETurnPhase::Attack);

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldAIResumeRevoltTest, "Skald.AI.ResumeRevolt",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldAIResumeRevoltTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }

    auto* Manager = World->SpawnActor<ATurnManager>();
    auto* State = World->SpawnActor<ASkaldGameState>();
    World->SetGameState(State);
    auto* Human = World->SpawnActor<ASkaldPlayerController>();
    auto* AI = World->SpawnActor<ASkaldAIController>();
    auto* HumanState = World->SpawnActor<ASkaldPlayerState>();
    auto* AIState = World->SpawnActor<ASkaldPlayerState>();
    HumanState->SetPlayerId(101);
    AIState->SetPlayerId(202);
    AIState->bIsAI = true;
    Human->PlayerState = HumanState;
    AI->PlayerState = AIState;
    State->AddPlayerState(HumanState);
    State->AddPlayerState(AIState);
    Manager->RegisterController(Human);
    Manager->RegisterController(AI);

    auto* Map = World->SpawnActor<AWorldMap>();
    auto* Territory = World->SpawnActor<ATerritory>();
    Territory->OwningPlayer = HumanState;
    Map->Territories.Add(Territory);

    FBoolProperty* BattleMapFlag = FindFProperty<FBoolProperty>(
        ASkaldPlayerController::StaticClass(), TEXT("bIsBattleMap"));
    if (!TestNotNull(TEXT("Controller-local battle flag"), BattleMapFlag))
    {
        return false;
    }
    BattleMapFlag->SetPropertyValue_InContainer(AI, true);

    auto* Game = World->GetGameInstance<USkaldGameInstance>();
    Game->SavedTurnIndex = 0;
    Game->SavedTurnPlayerId = AIState->GetStablePlayerId();
    Game->SavedTurnPhase = ETurnPhase::Revolt;
    Game->bResumeTurns = true;
    TestTrue(TEXT("Saved Revolt resumes using the AI's stable ID"), Manager->AttemptResumeSavedTurnState());
    TestTrue(TEXT("AI hands the turn to the next player"), Manager->GetActiveController() == Human);
    TestEqual(TEXT("Next player's turn starts in Reinforcement"),
              Manager->GetCurrentPhase(), ETurnPhase::Reinforcement);

    AI->EndTurn();
    TestTrue(TEXT("Inactive AI cannot end the human turn"), Manager->GetActiveController() == Human);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldDeferredSaveRestoreTest, "Skald.SaveGame.DeferredOverworldRestore",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldDeferredSaveRestoreTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }

    auto* GameMode = World->SpawnActor<ASkaldGameMode>();
    Skald::Tests::AttachGameModeToWorld(World, GameMode);
    auto* Controller = World->SpawnActor<ASkaldPlayerController>();
    auto* State = World->SpawnActor<ASkaldPlayerState>();
    State->SetPlayerId(101);
    Controller->PlayerState = State;
    State->SetOwner(Controller);

    auto* Save = NewObject<USkaldSaveGame>();
    Save->GameFlow.bTurnsStarted = true;
    Save->GameFlow.CurrentPhase = ETurnPhase::Movement;
    Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = 501;
    Save->Players.AddDefaulted_GetRef().PlayerID = 501;
    Save->Controllers.AddDefaulted_GetRef().PlayerId = 501;
    FS_Territory& SavedTerritory = Save->Territories.AddDefaulted_GetRef();
    SavedTerritory.TerritoryID = 1;
    SavedTerritory.OwnerPlayerID = 501;
    SavedTerritory.ArmyUnits = 9;

    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize save"), UGameplayStatics::SaveGameToMemory(Save, Bytes)))
    {
        return false;
    }
    auto* Game = World->GetGameInstance<USkaldGameInstance>();
    Game->LoadedSaveGame = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestNotNull(TEXT("Deserialize save"), Game->LoadedSaveGame))
    {
        return false;
    }

    if (!GameMode->HasActorBegunPlay())
    {
        GameMode->DispatchBeginPlay();
    }
    FSkaldGameModeAutomationAccessor::RegisterPlayer(GameMode, Controller);
    TestNotNull(TEXT("Pending save survives while the world map is missing"), Game->LoadedSaveGame);

    auto* Map = World->SpawnActor<AWorldMap>();
    auto* Territory = World->SpawnActor<ATerritory>();
    Territory->TerritoryID = 1;
    Map->Territories.Add(Territory);
    FSkaldGameModeAutomationAccessor::TryInitializeWorldAndStart(*GameMode);

    TestNull(TEXT("Save consumed when the map is available"), Game->LoadedSaveGame);
    ATurnManager* Manager = GameMode->GetTurnManager();
    if (!TestNotNull(TEXT("Turn manager"), Manager))
    {
        return false;
    }
    TestEqual(TEXT("Saved phase restored"), Manager->GetCurrentPhase(), ETurnPhase::Movement);
    TestTrue(TEXT("Restored controller owns the turn"), Manager->GetActiveController() == Controller);
    TestEqual(TEXT("Controller keeps the saved stable player ID"),
              Controller->GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId(), 501);
    TestEqual(TEXT("Territory troop count restored"), Territory->ArmyUnits, 9);
    return true;
}
#endif  // WITH_AUTOMATION_TESTS
#endif  // defined(WITH_AUTOMATION_TESTS)
