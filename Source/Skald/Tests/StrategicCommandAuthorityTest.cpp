#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "WorldMap.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldStrategicCommandAuthorityTest, "Skald.Match.StrategicCommandAuthority",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldStrategicCommandAuthorityTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }

    auto* Mode = World->SpawnActor<ASkaldGameMode>();
    Skald::Tests::AttachGameModeToWorld(World, Mode);
    auto* State = Mode->GetGameState<ASkaldGameState>();
    auto* Turns = World->SpawnActor<ATurnManager>();
    auto* Map = World->SpawnActor<AWorldMap>();
    FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode, Map, Turns);
    auto* Active = World->SpawnActor<ASkaldPlayerController>();
    auto* Other = World->SpawnActor<ASkaldPlayerController>();
    auto* ActiveState = World->SpawnActor<ASkaldPlayerState>();
    auto* OtherState = World->SpawnActor<ASkaldPlayerState>();
    Active->PlayerState = ActiveState;
    Other->PlayerState = OtherState;
    ActiveState->SetPlayerId(11);
    ActiveState->SetOwner(Active);
    OtherState->SetPlayerId(22);
    OtherState->SetOwner(Other);
    State->AddPlayerState(ActiveState);
    State->AddPlayerState(OtherState);
    Turns->RegisterController(Active);
    Turns->RegisterController(Other);
    auto* Home = World->SpawnActor<ATerritory>();
    auto* Enemy = World->SpawnActor<ATerritory>();
    Home->TerritoryID = 1;
    Home->OwningPlayer = ActiveState;
    Home->bHasTreasure = true;
    Home->bIsCapital = true;
    Enemy->TerritoryID = 2;
    Enemy->OwningPlayer = OtherState;
    Enemy->bHasTreasure = true;
    Map->Territories = {Home, Enemy};

    Turns->StartTurns(Active);
    const int32 StartingResources = ActiveState->Resources;
    const int32 FirstSiegeId = FSkaldGameModeAutomationAccessor::GetNextSiegeId(*Mode);
    FString Error;
    TestEqual(TEXT("Wrong phase cannot build"),
        Mode->BuildSiegeForPlayer(Active, 1, ESiegeWeapon::Catapult, Error), 0);
    TestFalse(TEXT("Wrong phase cannot dig"), Mode->DigTreasureForPlayer(Active, 1, Error));
    Turns->AdvancePhase();
    Turns->AdvancePhase();

    TestEqual(TEXT("Missing identity cannot build"),
        Mode->BuildSiegeForPlayer(nullptr, 1, ESiegeWeapon::Catapult, Error), 0);
    TestEqual(TEXT("Inactive owner cannot build"),
        Mode->BuildSiegeForPlayer(Other, 2, ESiegeWeapon::Catapult, Error), 0);
    TestEqual(TEXT("Active player cannot build on enemy land"),
        Mode->BuildSiegeForPlayer(Active, 2, ESiegeWeapon::Catapult, Error), 0);
    TestEqual(TEXT("Invalid ID cannot build"),
        Mode->BuildSiegeForPlayer(Active, -1, ESiegeWeapon::Catapult, Error), 0);
    TestEqual(TEXT("Invalid type cannot build"),
        Mode->BuildSiegeForPlayer(Active, 1, static_cast<ESiegeWeapon>(255), Error), 0);
    TestEqual(TEXT("Rejected requests never allocate an ID"), FSkaldGameModeAutomationAccessor::GetNextSiegeId(*Mode), FirstSiegeId);
    TestEqual(TEXT("Legal build allocates one siege"),
        Mode->BuildSiegeForPlayer(Active, 1, ESiegeWeapon::Catapult, Error), FirstSiegeId);
    TestEqual(TEXT("Duplicate build rejected"),
        Mode->BuildSiegeForPlayer(Active, 1, ESiegeWeapon::Catapult, Error), 0);
    TestEqual(TEXT("Duplicate consumes no additional ID"), FSkaldGameModeAutomationAccessor::GetNextSiegeId(*Mode), FirstSiegeId + 1);
    TestEqual(TEXT("Engineering preserves current no-cost rule"), ActiveState->Resources, StartingResources);
    TestEqual(TEXT("Foreign territory remains unchanged"), Enemy->BuiltSiegeID, 0);

    TestFalse(TEXT("Capital engineering requires sufficient resources"),
        Mode->ApplyCapitalEngineering(Active, 1, 0, Error));
    ActiveState->Resources = 20;
    TestFalse(TEXT("Invalid upgrade identifier does not spend resources"),
        Mode->ApplyCapitalEngineering(Active, 1, 255, Error));
    TestTrue(TEXT("Valid capital engineering succeeds"),
        Mode->ApplyCapitalEngineering(Active, 1, 0, Error));
    TestFalse(TEXT("Repeated capital request does not charge twice"),
        Mode->ApplyCapitalEngineering(Active, 1, 0, Error));
    TestEqual(TEXT("Capital engineering costs ten"), ActiveState->Resources, 10);

    Turns->AdvancePhase();
    TestFalse(TEXT("Inactive owner cannot dig"), Mode->DigTreasureForPlayer(Other, 2, Error));
    TestFalse(TEXT("Active player cannot dig on enemy land"), Mode->DigTreasureForPlayer(Active, 2, Error));
    TestFalse(TEXT("Invalid territory cannot be dug"), Mode->DigTreasureForPlayer(Active, 0, Error));
    FS_BattlePayload Pending;
    Pending.FromTerritoryID = 1;
    Pending.TargetTerritoryID = 2;
    Turns->SetPendingBattlePreparation(Pending);
    TestFalse(TEXT("Pending battle blocks digging"), Mode->DigTreasureForPlayer(Active, 1, Error));
    Turns->SetPendingBattlePreparation(FS_BattlePayload());
    TestTrue(TEXT("Legal dig succeeds"), Mode->DigTreasureForPlayer(Active, 1, Error));
    TestFalse(TEXT("Duplicate dig cannot award resources"), Mode->DigTreasureForPlayer(Active, 1, Error));
    TestEqual(TEXT("Exactly five resources awarded"), ActiveState->Resources, 15);
    TestTrue(TEXT("Foreign treasure stays available"), Enemy->bHasTreasure);
    State->MatchWinnerId = ActiveState->GetStablePlayerId();
    Home->bHasTreasure = true;
    TestFalse(TEXT("Terminal match blocks commands"), Mode->DigTreasureForPlayer(Active, 1, Error));
    TestTrue(TEXT("Terminal rejection does not consume treasure"), Home->bHasTreasure);
    return true;
}

#endif
