#include "Misc/AutomationTest.h"

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS
#include "PlayerControllerValidationTest.h"

#include "Tests/SkaldAutomationTestHelpers.h"
#include "WorldMap.h"
#include "Territory.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FSkaldDeployUnitsValidationFeedbackTest,
    "Skald.PlayerController.DeployValidationFeedback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldDeployUnitsValidationFeedbackTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    TestNotNull(TEXT("World created"), World);
    if (!World)
    {
        return false;
    }

    ATestPlayerController* PC = World->SpawnActor<ATestPlayerController>();
    TestNotNull(TEXT("PlayerController"), PC);
    if (!PC)
    {
        return false;
    }

    UTestHUDWidget* HUD = NewObject<UTestHUDWidget>(PC);
    PC->SetHUD(HUD);

    ATurnManager* TM = World->SpawnActor<ATurnManager>();
    ASkaldPlayerState* PS1 = World->SpawnActor<ASkaldPlayerState>();
    if (!TestNotNull(TEXT("TurnManager"), TM) ||
        !TestNotNull(TEXT("PlayerState"), PS1))
    {
        return false;
    }
    PC->PlayerState = PS1;
    PS1->SetPlayerId(1);
    PS1->SetOwner(PC);
    TM->RegisterController(PC);
    ASkaldGameMode* GameMode = World->SpawnActor<ASkaldGameMode>();
    if (!TestNotNull(TEXT("GameMode"), GameMode))
    {
        return false;
    }
    Skald::Tests::AttachGameModeToWorld(World, GameMode);
    ASkaldGameState* GameState = GameMode->GetGameState<ASkaldGameState>();
    if (!TestNotNull(TEXT("GameState"), GameState))
    {
        return false;
    }
    GameState->AddPlayerState(PS1);
    AWorldMap* InitialMap = World->SpawnActor<AWorldMap>();
    ATerritory* Terr = World->SpawnActor<ATerritory>();
    if (!TestNotNull(TEXT("Initial world map"), InitialMap) ||
        !TestNotNull(TEXT("Territory"), Terr))
    {
        return false;
    }
    Terr->TerritoryID = 42;
    InitialMap->Territories = {Terr};
    TM->StartTurns(PC);
    InitialMap->Destroy();
    PS1->DeployableUnits = 5;

    // Missing world map
    PC->ServerDeployUnits(1, 1);
    TestTrue(TEXT("Missing map error"), HUD->LastError.Contains(TEXT("World map")));

    // World map exists but territory invalid
    HUD->LastError.Empty();
    AWorldMap* WM = World->SpawnActor<AWorldMap>();
    PC->ServerDeployUnits(1, 1);
    TestTrue(TEXT("Invalid territory error"),
             HUD->LastError.Contains(TEXT("Invalid territory")));

    // Setup players and territory for ownership/units tests
    HUD->LastError.Empty();
    ASkaldPlayerState* PS2 = World->SpawnActor<ASkaldPlayerState>();
    PS2->SetPlayerId(2);
    Terr->OwningPlayer = PS2;
    WM->Territories = {Terr};
    PS1->DeployableUnits = 5;

    PC->ServerDeployUnits(Terr->TerritoryID, 1);
    TestTrue(TEXT("Not owner error"), HUD->LastError.Contains(TEXT("own")));

    // Insufficient units
    HUD->LastError.Empty();
    Terr->OwningPlayer = PS1;
    Terr->bIsCapital = false;
    PS1->DeployableUnits = 5;
    PC->ServerDeployUnits(Terr->TerritoryID, 1);
    TestTrue(TEXT("Capital requirement error"),
             HUD->LastError.Contains(TEXT("capital")));

    // Set as capital and retry insufficient units
    HUD->LastError.Empty();
    Terr->bIsCapital = true;
    PS1->DeployableUnits = 0;
    PC->ServerDeployUnits(Terr->TerritoryID, 1);
    TestTrue(TEXT("Insufficient units error"),
             HUD->LastError.Contains(TEXT("deployable units")));

    return true;
}
#endif  // WITH_AUTOMATION_TESTS
#endif  // defined(WITH_AUTOMATION_TESTS)
