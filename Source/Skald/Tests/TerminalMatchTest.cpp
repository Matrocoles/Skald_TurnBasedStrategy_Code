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

namespace
{
bool RunMatchOutcome(FAutomationTestBase& Test, bool bDraw, bool bAbandon)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!Test.TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }

    auto* GameMode = World->SpawnActor<ASkaldGameMode>();
    Skald::Tests::AttachGameModeToWorld(World, GameMode);
    auto* GameState = GameMode->GetGameState<ASkaldGameState>();
    auto* Turns = World->SpawnActor<ATurnManager>();
    auto* Map = World->SpawnActor<AWorldMap>();
    FSkaldGameModeAutomationAccessor::SetMatchWorld(*GameMode, Map, Turns);

    TArray<ASkaldPlayerController*> Players;
    TArray<ASkaldPlayerState*> States;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        auto* PC = World->SpawnActor<ASkaldPlayerController>();
        auto* PS = World->SpawnActor<ASkaldPlayerState>();
        PC->PlayerState = PS;
        PS->SetOwner(PC);
        PS->SetPlayerId(Index + 1);
        PS->InitiativeRoll = 6 - Index;
        GameState->AddPlayerState(PS);
        Turns->RegisterController(PC);
        Players.Add(PC);
        States.Add(PS);

        auto* Territory = World->SpawnActor<ATerritory>();
        Territory->TerritoryID = Index + 1;
        Territory->OwningPlayer = PS;
        Territory->ArmyUnits = 4;
        Map->Territories.Add(Territory);
    }

    Turns->StartTurns(Players[0]);
    Map->Territories[1]->OwningPlayer = States[0];
    GameMode->CheckVictoryConditions();
    Test.TestTrue(TEXT("Middle seat is eliminated in PlayerState"), States[1]->IsEliminated);
    Test.TestFalse(TEXT("Two owners remain in the match"), GameState->HasTerminalMatchResult());
    Turns->AdvanceTurn();
    Test.TestTrue(TEXT("Turn skips eliminated seat"), Turns->GetActiveController() == Players[2]);

    if (bAbandon)
    {
        GameMode->Logout(Players[2]);
    }
    else
    {
        Map->Territories[2]->OwningPlayer = bDraw ? nullptr : States[0];
        if (bDraw)
        {
            Map->Territories[0]->OwningPlayer = nullptr;
            Map->Territories[1]->OwningPlayer = nullptr;
        }
        GameMode->CheckVictoryConditions();
    }
    Test.TestTrue(TEXT("Final opponent is eliminated"), States[2]->IsEliminated);
    Test.TestTrue(TEXT("The match records a terminal outcome"), GameState->HasTerminalMatchResult());
    Test.TestTrue(TEXT("The player-facing status recognizes a completed match"),
        Players[0]->GetStrategicWaitText().EqualTo(
            NSLOCTEXT("SkaldStatus", "MatchCompleted", "Match completed")));
    Test.TestEqual(TEXT("Draw has no winner and otherwise the sole remaining player wins"),
        GameState->MatchWinnerId, bDraw ? 0 : States[0]->GetStablePlayerId());
    const int32 WinnerId = GameState->MatchWinnerId;
    const int32 Units = States[0]->DeployableUnits;
    const FString RequestedTravel = World->NextURL;

    GameMode->CheckVictoryConditions();
    Turns->AdvanceTurn();
    Turns->AdvancePhase();
    Test.TestEqual(TEXT("Duplicate completion preserves the winner"), GameState->MatchWinnerId, WinnerId);
    Test.TestEqual(TEXT("Duplicate completion leaves the travel request unchanged"), World->NextURL, RequestedTravel);
    Test.TestEqual(TEXT("Completed match cannot grant additional armies"), States[0]->DeployableUnits, Units);
    return true;
}

} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldEliminationAndTerminalResult, "Skald.Match.EliminationAndTerminalResult",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldEliminationAndTerminalResult::RunTest(const FString&)
{
    return RunMatchOutcome(*this, false, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldZeroSurvivorsDraw, "Skald.Match.ZeroSurvivorsDraw",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldZeroSurvivorsDraw::RunTest(const FString&)
{
    return RunMatchOutcome(*this, true, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldAbandonmentIsDefeat, "Skald.Match.AbandonmentIsDefeat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldAbandonmentIsDefeat::RunTest(const FString&)
{
    return RunMatchOutcome(*this, false, true);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldRevoltCapitalElimination, "Skald.Match.RevoltCapitalElimination",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldRevoltCapitalElimination::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World)) return false;
    auto* Mode = World->SpawnActor<ASkaldGameMode>();
    Skald::Tests::AttachGameModeToWorld(World, Mode);
    auto* State = Mode->GetGameState<ASkaldGameState>();
    auto* Turns = World->SpawnActor<ATurnManager>();
    auto* Map = World->SpawnActor<AWorldMap>();
    FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode, Map, Turns);
    auto AddSeat = [&](int32 Id, ESkaldFaction Faction) {
        auto* PC = World->SpawnActor<ASkaldPlayerController>();
        auto* PS = World->SpawnActor<ASkaldPlayerState>();
        PC->PlayerState = PS;
        PS->SetOwner(PC);
        PS->SetPlayerId(Id);
        PS->Faction = Faction;
        PS->InitiativeRoll = 7-Id;
        State->AddPlayerState(PS);
        Turns->RegisterController(PC);
        return PS;
    };
    auto* Owner = AddSeat(1, ESkaldFaction::Human);
    auto* Rival = AddSeat(2, ESkaldFaction::Orc);
    auto AddSite = [&](int32 Id, ASkaldPlayerState* Player, bool bCapital) {
        auto* Site = World->SpawnActor<ATerritory>();
        Site->TerritoryID = Id;
        Site->OwningPlayer = Player;
        Site->bIsCapital = bCapital;
        Site->bAtlasRules = true;
        Site->ArmyUnits = bCapital ? 10 : 3;
        Map->Territories.Add(Site);
        return Site;
    };
    auto* Capital = AddSite(1, Owner, true);
    auto* Regular = AddSite(2, Owner, false);
    AddSite(3, Rival, true);
    Turns->StartTurns(Cast<ASkaldPlayerController>(Owner->GetOwner()));
    Capital->BecomeNeutral(2, ESkaldFaction::Dwarf);
    Mode->CheckVictoryConditions();
    TestFalse(TEXT("OT-13: loss of last capital alone is not elimination"), Owner->IsEliminated);
    TestFalse(TEXT("Match continues while owner retains regular territory"), State->HasTerminalMatchResult());
    TestEqual(TEXT("Neutral capital holds surviving points only"), Capital->ArmyUnits, 2);
    TestTrue(TEXT("Neutral capital awards no territory to the proxy commander"), Capital->Unrest.bNeutral && !Capital->OwningPlayer);
    Regular->BecomeNeutral(1, ESkaldFaction::Dwarf);
    Mode->CheckVictoryConditions();
    TestTrue(TEXT("Loss of last territory eliminates the owner"), Owner->IsEliminated);
    TestTrue(TEXT("Terminal result is recorded"), State->HasTerminalMatchResult());
    TestEqual(TEXT("Only remaining seat wins"), State->MatchWinnerId, Rival->GetStablePlayerId());
    return true;
}

#endif
