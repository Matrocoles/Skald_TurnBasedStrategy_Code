#include "Misc/AutomationTest.h"

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS
#include "FighterPawn.h"
#include "Tests/BattleInitiativePresentationProbe.h"
#include "GridBattleManager.h"
#include "SkaldDiceManager.h"
#include "DiceRollConfig.h"
#include "DiceRollArena.h"
#include "SkaldDiceD6.h"
#include "GameFramework/WorldSettings.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Engine/World.h"
#include "Components/TextBlock.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "UI/BattleHUDWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FBattleInitiativeWaitsBeforeTurnSwitchTest,
    "Skald.Battle.Initiative.WaitsBeforeTurnSwitch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBattleInitiativeWaitsBeforeTurnSwitchTest::RunTest(const FString& Parameters)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    TestNotNull(TEXT("World created"), World);
    if (!World)
    {
        return false;
    }

    UGridBattleManager* Manager = NewObject<UGridBattleManager>(World);
    TestNotNull(TEXT("Battle manager"), Manager);
    if (!Manager)
    {
        return false;
    }

    TArray<FFighter> Attackers;
    Attackers.AddDefaulted(1);
    Attackers[0].Faction = ESkaldFaction::Human;
    Attackers[0].Stats.Health = 5;

    TArray<FFighter> Defenders;
    Defenders.AddDefaulted(1);
    Defenders[0].Faction = ESkaldFaction::Undead;
    Defenders[0].Stats.Health = 5;

    Manager->InitBattle(Attackers, Defenders);

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride =
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AFighterPawn* Attacker = World->SpawnActor<AFighterPawn>(
        FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    AFighterPawn* Defender = World->SpawnActor<AFighterPawn>(
        FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator, SpawnParams);
    TestNotNull(TEXT("Attacker spawned"), Attacker);
    TestNotNull(TEXT("Defender spawned"), Defender);
    if (!Attacker || !Defender)
    {
        return false;
    }

    Attacker->Faction = ESkaldFaction::Human;
    Attacker->Stats.Health = 5;
    Defender->Faction = ESkaldFaction::Undead;
    Defender->Stats.Health = 5;

    Manager->RegisterFighter(Attacker, true);
    Manager->RegisterFighter(Defender, false);

    Manager->StartRound();
    TestTrue(TEXT("Round pauses for battle initiative"),
             Manager->IsAwaitingInitiativeRoll());
    TestEqual(TEXT("Initiative winner is unset before roll"),
              Manager->GetInitiativeWinner(), ESkaldFaction::None);

    const bool bInitialAttackerTurn = Manager->IsAttackerTurn();
    Manager->AdvanceTurn();

    TestTrue(TEXT("AdvanceTurn keeps waiting for initiative"),
             Manager->IsAwaitingInitiativeRoll());
    TestEqual(TEXT("AdvanceTurn does not switch sides before initiative"),
              Manager->IsAttackerTurn(), bInitialAttackerTurn);
    TestNull(TEXT("No active fighter before initiative resolves"),
             Manager->GetActiveFighter());

    auto* Presentation = NewObject<UBattleInitiativePresentationProbe>(World);
    Manager->OnInitiativeRollCompleted.AddDynamic(Presentation,
        &UBattleInitiativePresentationProbe::Observe);

    Manager->ConfirmInitiativeRoll(1, 6);

    TestFalse(TEXT("Confirmed roll clears initiative wait"),
              Manager->IsAwaitingInitiativeRoll());
    TestEqual(TEXT("Defender result controls first battle turn"),
              Manager->IsAttackerTurn(), false);
    TestEqual(TEXT("Defender faction wins initiative"),
              Manager->GetInitiativeWinner(), ESkaldFaction::Undead);

    TestFalse(TEXT("Winner cannot activate before round-start presentation finishes"),
             Manager->ActivateFighter(Defender));
    TestNull(TEXT("Early request did not latch a fighter"), Manager->GetActiveFighter());
    Skald::Tests::TickAutomationTimers(*World, 12, 0.25f);
    TestTrue(TEXT("Winner can activate after the presentation"), Manager->ActivateFighter(Defender));
    TestTrue(TEXT("Round initialization does not reset the subsequent activation"),
             Defender->IsCurrentlyActive() && Manager->GetActiveFighter() == Defender);

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBattleCasualtyActivationTest,
    "Skald.Battle.Activation.CasualtyPreservesActiveSide",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBattleCasualtyActivationTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World)) return false;
    auto* Manager = NewObject<UGridBattleManager>(World);
    TArray<FFighter> Attackers, Defenders;
    Attackers.AddDefaulted(2);
    Defenders.AddDefaulted();
    for (FFighter& Pawn : Attackers) { Pawn.Faction = ESkaldFaction::Human; Pawn.Stats.Health = 5; }
    Defenders[0].Faction = ESkaldFaction::Undead;
    Defenders[0].Stats.Health = 5;
    Manager->InitBattle(Attackers, Defenders);
    auto Spawn = [&](bool bAttacks, float X) {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Pawn = World->SpawnActor<AFighterPawn>(FVector(X,0,0), FRotator::ZeroRotator, Params);
        if (Pawn) {
            Pawn->Faction = bAttacks ? ESkaldFaction::Human : ESkaldFaction::Undead;
            Pawn->Stats.Health = 5;
            Manager->RegisterFighter(Pawn, bAttacks);
        }
        return Pawn;
    };
    auto* Casualty = Spawn(true, 0);
    auto* Survivor = Spawn(true, 100);
    auto* Active = Spawn(false, 200);
    if (!Casualty || !Survivor || !Active) return false;
    Manager->StartRound();
    Manager->ConfirmInitiativeRoll(1, 6);
    Skald::Tests::TickAutomationTimers(*World, 12, .25f);
    if (!TestTrue(TEXT("Defender activates"), Manager->ActivateFighter(Active))) return false;
    const int32 Actions = Active->GetActionsRemaining();
    Casualty->Stats.Health = 0;
    Manager->UnregisterFighter(Casualty);
    TestEqual(TEXT("Active fighter remains selected"), Manager->GetActiveFighter(), Active);
    TestFalse(TEXT("Casualty cannot hand turn to attackers"), Manager->IsAttackerTurn());
    TestEqual(TEXT("Remaining actions preserved"), Active->GetActionsRemaining(), Actions);
    TestFalse(TEXT("Other side cannot activate early"), Manager->CanActivateFighter(Survivor));
    Manager->UnregisterFighter(Casualty);
    TestFalse(TEXT("Duplicate casualty callback cannot switch side"), Manager->IsAttackerTurn());
    Manager->FinishActivation(Active, EGridActivationFinishReason::Manual);
    TestTrue(TEXT("Actual activation completion hands off"), Manager->IsAttackerTurn());
    TestTrue(TEXT("Surviving opponent can activate"), Manager->ActivateFighter(Survivor));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBattleHudTurnLabelsTest,
    "Skald.Battle.HUD.InitiativeAndTurnLabels",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBattleHudTurnLabelsTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }
    auto* Game = World->GetGameInstance<USkaldGameInstance>();
    auto* Controller = World->SpawnActor<ASkaldPlayerController>();
    auto* HUD = NewObject<UBattleHUDWidget>(World);
    if (!TestNotNull(TEXT("Game instance"), Game) ||
        !TestNotNull(TEXT("Controller"), Controller) ||
        !TestNotNull(TEXT("HUD world"), HUD->GetWorld()))
    {
        return false;
    }
    HUD->InitiativeText = NewObject<UTextBlock>(HUD);
    HUD->PlayersTurnText = NewObject<UTextBlock>(HUD);
    HUD->RoundText = NewObject<UTextBlock>(HUD);
    Controller->BattleHudWidget = HUD;
    Game->PendingBattle.AttackerDisplayName = TEXT("Human attacker");
    Game->PendingBattle.DefenderDisplayName = TEXT("AI defender");
    Game->PendingBattle.bDefenderIsAI = true;

    auto* Manager = NewObject<UGridBattleManager>(World);
    Game->GridBattleManager = Manager;
    TArray<FFighter> Attackers;
    Attackers.AddDefaulted(2);
    for (FFighter& Fighter : Attackers)
    {
        Fighter.Faction = ESkaldFaction::Human;
        Fighter.Stats.Health = 5;
    }
    TArray<FFighter> Defenders;
    Defenders.AddDefaulted();
    Defenders[0].Faction = ESkaldFaction::Undead;
    Defenders[0].Stats.Health = 5;
    Manager->InitBattle(Attackers, Defenders);

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* First = World->SpawnActor<AFighterPawn>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    auto* Second = World->SpawnActor<AFighterPawn>(FVector(100, 0, 0), FRotator::ZeroRotator, Spawn);
    auto* Defender = World->SpawnActor<AFighterPawn>(FVector(200, 0, 0), FRotator::ZeroRotator, Spawn);
    for (AFighterPawn* Fighter : {First, Second, Defender})
    {
        if (!TestNotNull(TEXT("Fighter"), Fighter))
        {
            return false;
        }
        Fighter->Stats.Health = 5;
        Fighter->Faction = Fighter == Defender ? ESkaldFaction::Undead : ESkaldFaction::Human;
        Manager->RegisterFighter(Fighter, Fighter != Defender);
    }
    Manager->StartRound();
    const int32 Round = Manager->GetCurrentRound();
    Controller->UpdateBattleRoundDisplay(Round, ESkaldFaction::None);
    TestEqual(TEXT("No initiative announcement before resolution"),
        HUD->InitiativeText->GetVisibility(), ESlateVisibility::Collapsed);
    Manager->ConfirmInitiativeRoll(1, 6);
    Controller->UpdateBattleRoundDisplay(Round, Manager->GetInitiativeWinner());
    Controller->UpdateBattlePlayersTurnDisplay();
    TestEqual(TEXT("Winner announcement is visible"), HUD->InitiativeText->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("Turn label waits for announcement"), HUD->PlayersTurnText->GetVisibility(), ESlateVisibility::Collapsed);
    Skald::Tests::TickAutomationTimers(*World, 8, 0.25f);
    Controller->UpdateBattleRoundDisplay(Round, Manager->GetInitiativeWinner());
    Skald::Tests::TickAutomationTimers(*World, 8, 0.25f);
    TestEqual(TEXT("Announcement ends"), HUD->InitiativeText->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("Turn label becomes visible"), HUD->PlayersTurnText->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("Defender can select the first fighter"), HUD->PlayersTurnText->GetText().ToString(), FString(TEXT("AI defender's Turn")));

    if (!TestTrue(TEXT("Defender activates"), Manager->ActivateFighter(Defender)))
    {
        return false;
    }
    Manager->FinishActivation(Defender, EGridActivationFinishReason::Auto);
    // Simulate a stale fighter pointer during the owner handoff.
    Controller->LockedActiveFighter = Defender;
    Controller->UpdateBattleRoundDisplay(Round, Manager->GetInitiativeWinner());
    Controller->UpdateBattlePlayersTurnDisplay();
    TestNull(TEXT("No active fighter during handoff"), Manager->GetActiveFighter());
    TestEqual(TEXT("Attacker can select the next fighter"), HUD->PlayersTurnText->GetText().ToString(), FString(TEXT("Human attacker's Turn")));
    TestEqual(TEXT("Old initiative remains hidden"), HUD->InitiativeText->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("Selection turn remains visible"), HUD->PlayersTurnText->GetVisibility(), ESlateVisibility::HitTestInvisible);

    if (!TestTrue(TEXT("First attacker activates"), Manager->ActivateFighter(First)))
    {
        return false;
    }
    Manager->FinishActivation(First, EGridActivationFinishReason::Manual);
    Controller->UpdateBattleRoundDisplay(Round, Manager->GetInitiativeWinner());
    Controller->UpdateBattlePlayersTurnDisplay();
    TestTrue(TEXT("Consecutive activation retains attacker ownership"), Manager->IsAttackerTurn());
    TestEqual(TEXT("Same-side selection stays visible"), HUD->PlayersTurnText->GetText().ToString(), FString(TEXT("Human attacker's Turn")));
    TestEqual(TEXT("Consecutive activation does not replay initiative"), HUD->InitiativeText->GetVisibility(), ESlateVisibility::Collapsed);

    Controller->UpdateBattleRoundDisplay(Round + 1, ESkaldFaction::None);
    TestEqual(TEXT("New round awaits initiative"), HUD->InitiativeText->GetVisibility(), ESlateVisibility::Collapsed);
    Controller->UpdateBattleRoundDisplay(Round + 1, ESkaldFaction::Human);
    TestEqual(TEXT("New round can announce once"), HUD->InitiativeText->GetVisibility(), ESlateVisibility::HitTestInvisible);

    // Exercise the same state-only path used by remote clients.
    Game->GridBattleManager = nullptr;
    auto* State = World->SpawnActor<ASkaldGameState>();
    if (!TestNotNull(TEXT("Replicated state fixture"), State))
    {
        return false;
    }
    World->SetGameState(State);
    HUD->HideInitiativeText();
    State->SetBattleRoundState(Round + 1, ESkaldFaction::Human, 1, 1, true);
    Controller->UpdateBattlePlayersTurnDisplay();
    TestEqual(TEXT("State-only attacker selection"), HUD->PlayersTurnText->GetText().ToString(),
        FString(TEXT("Human attacker's Turn")));
    State->SetBattleRoundState(Round + 1, ESkaldFaction::Human, 0, 1, false);
    Controller->UpdateBattleRoundDisplay(Round + 1, State->GetBattleInitiativeWinner());
    Controller->UpdateBattlePlayersTurnDisplay();
    TestEqual(TEXT("State-only handoff displays defender despite attacker initiative win"),
        HUD->PlayersTurnText->GetText().ToString(), FString(TEXT("AI defender's Turn")));
    TestEqual(TEXT("State-only handoff does not replay initiative"),
        HUD->InitiativeText->GetVisibility(), ESlateVisibility::Collapsed);
    Controller->BattleHudWidget = nullptr;
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBattleInitiativeTieTest, "Skald.Battle.Initiative.AutomaticTieReroll",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBattleInitiativeTieTest::RunTest(const FString&) {
    for (bool bPhysical : {false, true}) {
        Skald::Tests::FScopedAutomationTestWorld Fixture;
        UWorld* World = Fixture.Get();
        if (!TestNotNull(TEXT("World"), World)) return false;
        auto* Config = NewObject<UDiceRollConfig>(World);
        Config->bUseSpriteOnly = !bPhysical;
        Config->bDeterministicSeed = true;
        if (bPhysical) {
            World->GetWorldSettings()->NotifyBeginPlay();
            Config->ArenaClass = ADiceRollArena::StaticClass();
            Config->PlayerDiceClass = ASkaldDiceD6::StaticClass();
            Config->SpawnHeightOffset = 26.f;
            Config->SpawnImpulseRange = FVector2D(15.f, 35.f);
            Config->SpawnPopImpulse = 0.f;
            Config->PhysicalThrowTimeout = 8.f;
            const FVector Normals[] = {FVector::UpVector, FVector::ForwardVector, FVector::RightVector,
                FVector::LeftVector, FVector::BackwardVector, FVector::DownVector};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Normals); ++Index) {
                auto& Mapping = Config->FaceLookup.AddDefaulted_GetRef();
                Mapping.LocalNormal = Normals[Index]; Mapping.FaceValue = Index + 1;
            }
        }
        auto* DiceManager = World->GetGameInstance()->GetSubsystem<USkaldDiceManager>();
        DiceManager->SetConfig(Config);
        auto* Manager = NewObject<UGridBattleManager>(World);
        TArray<FFighter> Attackers, Defenders;
        Attackers.AddDefaulted(); Defenders.AddDefaulted();
        Attackers[0].Faction = ESkaldFaction::Human;
        Defenders[0].Faction = ESkaldFaction::Undead;
        Attackers[0].Stats.Health = Defenders[0].Stats.Health = 5;
        Manager->InitBattle(Attackers, Defenders);
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Attacker = World->SpawnActor<AFighterPawn>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
        auto* Defender = World->SpawnActor<AFighterPawn>(FVector(100,0,0), FRotator::ZeroRotator, Params);
        if (!Attacker || !Defender) return false;
        Attacker->Faction = ESkaldFaction::Human; Defender->Faction = ESkaldFaction::Undead;
        Attacker->Stats.Health = Defender->Stats.Health = 5;
        Manager->RegisterFighter(Attacker,true); Manager->RegisterFighter(Defender,false);
        auto* Probe = NewObject<UBattleInitiativePresentationProbe>(World);
        Manager->OnInitiativeRollCompleted.AddDynamic(Probe, &UBattleInitiativePresentationProbe::Observe);
        DiceManager->OnDiceRollStarted.AddDynamic(Probe, &UBattleInitiativePresentationProbe::ObserveDiceStart);
        Manager->StartRound();
        Manager->ConfirmInitiativeRoll(4,4);
        TestTrue(TEXT("Tie waits for automatic reroll"), Manager->IsAwaitingInitiativeRoll());
        TestEqual(TEXT("Tie has no winner"), Manager->GetInitiativeWinner(), ESkaldFaction::None);
        TestFalse(TEXT("Tie cannot activate a fighter"), Manager->ActivateFighter(Attacker));
        Manager->ConfirmInitiativeRoll(6,1);
        TestEqual(TEXT("Duplicate readiness does not resolve a pending tie"), Probe->CompletionCount, 0);
        if (bPhysical) {
            bool bObservedPhysical = false;
            TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
            for (int32 Frame = 0; Frame < 2400; ++Frame) {
                ++GFrameCounter;
                World->Tick(LEVELTICK_All, 1.f/60.f);
                for (const FGuid& Id : Probe->StartedRolls)
                    bObservedPhysical |= DiceManager->DidRollUsePhysicalDice(Id);
                if (Probe->CompletionCount > 0 && Manager->CanActivateFighter(Probe->LastAttacker > Probe->LastDefender ? Attacker : Defender)) break;
            }
            TestTrue(TEXT("Automatic reroll uses a real physical dice arena"), bObservedPhysical);
        } else {
            Skald::Tests::TickAutomationTimers(*World, 400, .1f);
        }
        TestEqual(TEXT("Reroll announces exactly one winner"), Probe->CompletionCount, 1);
        TestTrue(TEXT("Authoritative reroll is unequal"), Probe->LastAttacker != Probe->LastDefender);
        TestTrue(TEXT("Both reroll results are valid"), Probe->LastAttacker >= 1 && Probe->LastAttacker <= 6 && Probe->LastDefender >= 1 && Probe->LastDefender <= 6);
        TestTrue(TEXT("Winner can activate after reroll"), Manager->ActivateFighter(Probe->LastAttacker > Probe->LastDefender ? Attacker : Defender));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBattleHitThresholdTest, "Skald.Battle.Combat.DisplayedHitThreshold",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBattleHitThresholdTest::RunTest(const FString&) {
    FFighterStats Attack, Guard;
    Guard.Defence = 3; Guard.Health = 100;
    Attack.AttackDice = 6; Attack.AttackDamage = 1; Attack.CriticalBonusDamage = 1;
    for (int32 Strength : {2,3,4}) {
        Attack.Strength = Strength;
        for (int32 Critical : {3,4,5,6}) {
            FDiceRollResult Result;
            Result.StartingHealth = Guard.Health;
            Result.DiceOutcomes.SetNum(6);
            AFighterPawn::ApplyPhysicalRollResults(Result, {1,2,3,4,5,6}, Attack, Guard, Critical);
            const int32 Target = AFighterPawn::HitTarget(Attack, Guard, Critical);
            for (int32 Face = 1; Face <= 6; ++Face)
                TestEqual(TEXT("Displayed hit threshold matches authoritative face interpretation"), Result.DiceOutcomes[Face-1].bHit, Face >= Target);
        }
    }
    return true;
}

#endif // WITH_AUTOMATION_TESTS
#endif // defined(WITH_AUTOMATION_TESTS)
