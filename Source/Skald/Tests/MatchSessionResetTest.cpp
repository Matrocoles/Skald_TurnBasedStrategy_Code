#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "SkaldDiceManager.h"
#include "Skald_GameInstance.h"
#include "SkaldSaveGame.h"
#include "Tests/SkaldAutomationTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldMatchSessionResetTest, "Skald.Match.SessionReset",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldMatchSessionResetTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Fixture world"), World)) return false;
    auto* Instance = World->GetGameInstance<USkaldGameInstance>();
    if (!TestNotNull(TEXT("Persistent game instance"), Instance)) return false;
    auto* Dice = Instance->GetSubsystem<USkaldDiceManager>();
    if (!TestNotNull(TEXT("Persistent dice subsystem"), Dice)) return false;

    // Reuse the same game instance across three abandoned session contexts.
    for (int32 Stage = 0; Stage < 3; ++Stage)
    {
        Instance->SavedTurnIndex = 1;
        Instance->SavedTurnPlayerId = 2;
        Instance->SavedTurnPhase = ETurnPhase::Attack;
        Instance->bResumeTurns = true;
        Instance->bTurnStateFrozenForTravel = Stage != 0;
        Instance->bTravelPending = Stage == 1;
        Instance->bIsInBattleMap = Stage == 2;
        Instance->bPendingBattleResolution = Stage == 2;
        Instance->PendingBattleResolution.bValid = Stage == 2;
        Instance->CachedWorldMapTerritories.AddDefaulted();
        Instance->PendingTravelTerritories.AddDefaulted();
        Instance->LoadedSaveGame = NewObject<USkaldSaveGame>(Instance);
        Instance->RecordTerminalMatchResult(2, 2);

        int32 Completions = 0;
        const FGuid Roll = Dice->StartAuthoritativeRoll(1, 0, Stage == 0,
            FLinearColor::Red, FLinearColor::Blue, FGuid::NewGuid(),
            [&Completions](const TArray<FTransform>&, const TArray<int32>& Results)
            {
                if (!Results.IsEmpty()) ++Completions;
            });
        TestTrue(TEXT("Old session can begin a dice roll"), Roll.IsValid() && Dice->IsRollActive(Roll));

        Instance->ResetSessionData();
        TestFalse(TEXT("No active old roll"), Dice->IsRollActive(Roll));
        TestFalse(TEXT("No pending travel"), Instance->IsTravelPending());
        TestFalse(TEXT("No frozen turn"), Instance->bTurnStateFrozenForTravel);
        TestFalse(TEXT("No pending battle result"), Instance->bPendingBattleResolution);
        TestFalse(TEXT("No battle map"), Instance->bIsInBattleMap);
        TestFalse(TEXT("No pending resume"), Instance->bResumeTurns);
        TestFalse(TEXT("No terminal outcome"), Instance->HasTerminalMatchResult());
        TestTrue(TEXT("No cached territories"), Instance->CachedWorldMapTerritories.IsEmpty());
        TestTrue(TEXT("No pending travel territories"), Instance->PendingTravelTerritories.IsEmpty());
        TestNull(TEXT("No old save object"), Instance->LoadedSaveGame);
        TestEqual(TEXT("Turn index reset"), Instance->SavedTurnIndex, 0);
        TestEqual(TEXT("Initial phase restored"), Instance->SavedTurnPhase, ETurnPhase::Reinforcement);
        Skald::Tests::TickAutomationTimers(*World, 180, 1.f / 60.f);
        TestEqual(TEXT("Abandoned roll never submits a result"), Completions, 0);
    }
    return true;
}

#endif
