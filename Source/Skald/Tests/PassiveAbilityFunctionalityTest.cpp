#include "Tests/PassiveAbilityFunctionalityTest.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

void UTestGridOverlayComponent::SetDifficultCell(const FIntPoint& Cell, bool bIsDifficult)
{
    if (bIsDifficult)
    {
        DifficultCells.Add(Cell);
    }
    else
    {
        DifficultCells.Remove(Cell);
    }
}

bool UTestGridOverlayComponent::IsDifficultTerrain(const FIntPoint& GridCoord) const
{
    return DifficultCells.Contains(GridCoord);
}

#if defined(WITH_AUTOMATION_TESTS)
#if WITH_AUTOMATION_TESTS

#include "Abilities/SkaldAbilityComponent.h"
#include "FighterPawn.h"
#include "GridBattleManager.h"
#include "GridOverlayActor.h"
#include "Skald_PlayerController.h"
#include "Skald_GameInstance.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRallyingShotTurnFlowTest,
    "Skald.Ability.Active.RallyingShotTurnFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRallyingShotTurnFlowTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    if (!World)
    {
        return false;
    }

    ASkaldPlayerController* Controller = World->SpawnActor<ASkaldPlayerController>();
    AFighterPawn* Archer = World->SpawnActor<AFighterPawn>();
    AFighterPawn* Enemy = World->SpawnActor<AFighterPawn>(
        FVector(500, 0, 0), FRotator::ZeroRotator);
    AFighterPawn* Ally = World->SpawnActor<AFighterPawn>(
        FVector(250, 0, 0), FRotator::ZeroRotator);
    const FStructProperty* Cell = FindFProperty<FStructProperty>(
        AFighterPawn::StaticClass(), TEXT("CurrentCell"));
    if (!Controller || !Archer || !Enemy || !Ally || !Cell)
    {
        AddError(TEXT("Could not create the Rallying Shot fixture."));
        return false;
    }

    *Cell->ContainerPtrToValuePtr<FIntPoint>(Archer) = FIntPoint(0, 0);
    *Cell->ContainerPtrToValuePtr<FIntPoint>(Enemy) = FIntPoint(3, 0);
    *Cell->ContainerPtrToValuePtr<FIntPoint>(Ally) = FIntPoint(1, 0);
    Archer->Faction = ESkaldFaction::Human;
    Archer->bIsAttacker = true;
    Ally->bIsAttacker = true;
    Archer->Stats.Health = 10;
    Archer->Stats.ArmyCost = 1;
    Archer->Stats.AttackRange = 4;
    Archer->Stats.AttackDice = 2;
    Enemy->Stats.Health = 30;
    Ally->Stats.Health = 10;
    Ally->GetAbilityComponent()->RefreshAbilityLoadout(Ally->Stats, Ally->Faction);
    Controller->bControlsAttackerSide = true;

    USkaldAbilityComponent* Ability = Archer->GetAbilityComponent();
    Ability->RefreshAbilityLoadout(Archer->Stats, Archer->Faction);
    Archer->BeginActivation();

    FPendingAbilityCommand Command;
    Command.SourceFighter = Archer;
    Command.Slot = ESkaldAbilitySlot::Ability1;
    Command.AbilityId = TEXT("Ability_Human_Skirmish");
    Command.Targeting = Controller->GetAbilityTargetingInfo(Command.AbilityId);

    FText Error;
    TestFalse(TEXT("An allied fighter cannot be the attack target"),
        Controller->ExecuteAbilityCommandInternal(Command, Ally, nullptr, &Error));
    TestEqual(TEXT("Invalid target preserves both actions"), Archer->GetActionsRemaining(), 2);
    TestTrue(TEXT("Rallying Shot starts against an enemy"),
        Controller->ExecuteAbilityCommandInternal(Command, Enemy, nullptr, &Error));
    TestTrue(TEXT("The shot queues immediately"), Archer->IsResolvingQueuedAttack());
    TestEqual(TEXT("Rallying Shot spends exactly one action"), Archer->GetActionsRemaining(), 1);
    TestFalse(TEXT("Second ability is blocked while the attack runs"),
        Controller->ExecuteAbilityCommandInternal(Command, Enemy, nullptr, &Error));
    TestEqual(TEXT("Rejected duplicate does not spend the last action"), Archer->GetActionsRemaining(), 1);

    Skald::Tests::TickAutomationTimers(*World, 80, 0.25f);
    TestFalse(TEXT("First shot resolves"), Archer->IsResolvingQueuedAttack());
    TestTrue(TEXT("The last action can fire Rallying Shot"),
        Controller->ExecuteAbilityCommandInternal(Command, Enemy, nullptr, &Error));
    TestEqual(TEXT("Last-action shot does not refund or double-charge"), Archer->GetActionsRemaining(), 0);
    Skald::Tests::TickAutomationTimers(*World, 81, 0.25f);
    TestFalse(TEXT("Last-action shot resolves"), Archer->IsResolvingQueuedAttack());

    // Exercise the on-hit delegate with a fixed outcome so this does not rely
    // on the physical dice or on the combat random seed.
    USkaldGameInstance* Game = World->GetGameInstance<USkaldGameInstance>();
    UGridBattleManager* Battle = NewObject<UGridBattleManager>(Game);
    Game->GridBattleManager = Battle;
    const FArrayProperty* Order = FindFProperty<FArrayProperty>(
        UGridBattleManager::StaticClass(), TEXT("InitiativeOrder"));
    if (!TestNotNull(TEXT("Battle initiative order"), Order))
    {
        return false;
    }
    *Order->ContainerPtrToValuePtr<TArray<AFighterPawn*>>(Battle) = {Archer, Ally, Enemy};
    Archer->BeginActivation();
    const int32 AllyMovement = Ally->Stats.Movement;
    TestTrue(TEXT("Rallying Shot arms its on-hit effect"),
        Ability->TryBeginAbility(ESkaldAbilitySlot::Ability1, Error));
    FDiceRollResult Hit;
    Hit.HitCount = 1;
    Battle->ReportAttackResolution(Archer, Enemy, Hit);
    TestEqual(TEXT("An ally on the same battle side gains movement"), Ally->Stats.Movement, AllyMovement + 1);
    Battle->NotifyAttackPresentationComplete();
    Ability->HandleRoundStarted();

    Archer->Faction = ESkaldFaction::Undead;
    Archer->Stats.ArmyCost = 2;
    Archer->Stats.Health = 4;
    Archer->InitializeMaxHealth(10);
    Ability->RefreshAbilityLoadout(Archer->Stats, Archer->Faction);
    Archer->BeginActivation();
    const int32 AttackDice = Archer->Stats.AttackDice;
    TestTrue(TEXT("Soul Harvest activates"),
        Ability->TryBeginAbility(ESkaldAbilitySlot::Ability1, Error));
    TestEqual(TEXT("Soul Harvest adds one attack die"), Archer->Stats.AttackDice, AttackDice + 1);
    Hit.HitCount = 2;
    Hit.EndingHealth = 20;
    Battle->ReportAttackResolution(Archer, Enemy, Hit);
    TestEqual(TEXT("Soul Harvest heals once per hit"), Archer->Stats.Health, 6);
    TestEqual(TEXT("Soul Harvest restores normal dice after resolution"), Archer->Stats.AttackDice, AttackDice);
    TestEqual(TEXT("Soul Harvest does not refund nonlethal attacks"), Archer->GetActionsRemaining(), 1);
    Battle->NotifyAttackPresentationComplete();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityPresentationTimeoutTest,
    "Skald.Ability.Active.PresentationTimeout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAbilityPresentationTimeoutTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    if (!World)
    {
        return false;
    }

    UGridBattleManager* Battle = NewObject<UGridBattleManager>(World->GetGameInstance());
    Battle->ReportAttackResolution(nullptr, nullptr, FDiceRollResult());
    TestTrue(TEXT("An attack waits for presentation"), Battle->IsAwaitingAttackPresentation());
    AddExpectedError(TEXT("Attack presentation timed out"), EAutomationExpectedErrorFlags::Contains, 1);
    Skald::Tests::TickAutomationTimers(*World, 65, 0.25f);
    TestFalse(TEXT("Missing presentation callback releases combat"), Battle->IsAwaitingAttackPresentation());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityAttackRangeAndCostTest,
    "Skald.Ability.Active.AttackRangeAndCost",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAbilityAttackRangeAndCostTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }

    AFighterPawn* Source = World->SpawnActor<AFighterPawn>();
    AFighterPawn* Target = World->SpawnActor<AFighterPawn>(
        FVector(500.0, 0.0, 0.0), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Source"), Source) || !TestNotNull(TEXT("Target"), Target))
    {
        return false;
    }

    const FStructProperty* CellProperty =
        FindFProperty<FStructProperty>(AFighterPawn::StaticClass(), TEXT("CurrentCell"));
    if (!TestNotNull(TEXT("Fighter cell property"), CellProperty))
    {
        return false;
    }
    *CellProperty->ContainerPtrToValuePtr<FIntPoint>(Source) = FIntPoint(0, 0);
    *CellProperty->ContainerPtrToValuePtr<FIntPoint>(Target) = FIntPoint(3, 0);
    Source->Stats.Health = 10;
    Source->Stats.AttackRange = 1;
    Source->Stats.ArmyCost = 5;
    Source->Faction = ESkaldFaction::Empire;
    Target->Stats.Health = 10;
    Target->bIsAttacker = true;

    USkaldAbilityComponent* Ability = Source->GetAbilityComponent();
    Ability->RefreshAbilityLoadout(Source->Stats, Source->Faction);
    Source->BeginActivation();

    TestFalse(TEXT("Normal attack cannot reach the target"),
              Source->CanStartAbilityAttack(Target, INDEX_NONE));
    const int32 Seed = World->GetGameInstance<USkaldGameInstance>()->CombatRandomStream.GetCurrentSeed();
    const int32 Actions = Source->GetActionsRemaining();
    const FSkaldAttackPreview Preview = Source->PreviewBasicAttack(Target);
    TestEqual(TEXT("Preview explains the out-of-range attack"), Preview.Block, ESkaldTacticalBlock::OutOfRange);
    TestEqual(TEXT("Preview reports footprint distance"), Preview.Distance, 3);
    Source->Stats.AttackRange = 3;
    TestEqual(TEXT("Preview agrees when the target is in range"),
              Source->PreviewBasicAttack(Target).Block, ESkaldTacticalBlock::None);
    Source->Stats.AttackDice = 2;
    Source->Stats.AttackDamage = 2;
    Source->Stats.CriticalBonusDamage = 1;
    Target->Stats.Defence = 4;
    for (int32 Strength : {3, 4, 5})
    {
        Source->Stats.Strength = Strength;
        const FSkaldBaseAttackOdds Odds = Source->PreviewBaseAttackOdds(Target);
        TestTrue(TEXT("In-range basic odds are available"), Odds.bAvailable);
        FRandomStream Scratch(19);
        double Hits = 0;
        double Damage = 0;
        double AnyHit = 0;
        double Criticals = 0;
        for (int32 First = 1; First <= 6; ++First)
        {
            for (int32 Second = 1; Second <= 6; ++Second)
            {
                const FDiceRollResult Result = UGridBattleManager::ResolveAttackDice(
                    Source->Stats, Target->Stats, Scratch, {First, Second});
                Hits += Result.HitCount;
                AnyHit += Result.HitCount > 0;
                Damage += Result.TotalDamage;
                Criticals += Result.CriticalHitCount;
            }
        }
        TestTrue(TEXT("Expected hits match exhaustive two-die resolution"), FMath::IsNearlyEqual(Odds.ExpectedHits, Hits / 36.0));
        TestTrue(TEXT("Chance of any hit matches exhaustive resolution"), FMath::IsNearlyEqual(Odds.AtLeastOneHitChance, AnyHit / 36.0));
        TestTrue(TEXT("Expected base damage matches exhaustive resolution without health clipping"), FMath::IsNearlyEqual(Odds.ExpectedRawDamage, Damage / 36.0));
        TestTrue(TEXT("Critical chance matches exhaustive resolution"), FMath::IsNearlyEqual(Odds.DamagingCriticalChancePerDie, Criticals / 72.0));
        TestEqual(TEXT("Controlled faces consume no random values"), Scratch.GetCurrentSeed(), 19);
    }
    Source->Stats.AttackRange = 1;
    TestEqual(TEXT("Invalid target is reported"), Source->PreviewBasicAttack(nullptr).Block,
              ESkaldTacticalBlock::InvalidTarget);
    Source->Stats.Movement = 4;
    TestEqual(TEXT("Current cell is not offered as a move"),
              Source->PreviewMove(Source->GetCurrentCell()).Block, ESkaldTacticalBlock::SameCell);
    FText PreviewFailure;
    TestTrue(TEXT("Ability availability uses the existing validator"),
             Ability->PreviewAbilityAvailability(ESkaldAbilitySlot::Ability1, PreviewFailure));
    TestEqual(TEXT("Queries leave combat randomness untouched"),
              World->GetGameInstance<USkaldGameInstance>()->CombatRandomStream.GetCurrentSeed(), Seed);
    TestEqual(TEXT("Queries leave action count untouched"), Source->GetActionsRemaining(), Actions);
    TestTrue(TEXT("Extended ability range reaches the target"),
             Source->CanStartAbilityAttack(Target, 3));
    TestFalse(TEXT("Shorter ability range rejects the target"),
              Source->CanStartAbilityAttack(Target, 2));

    FText Error;
    Source->ConsumeAction();
    TestFalse(TEXT("Artillery rejects a fighter with only one action"),
              Ability->TryBeginAbility(ESkaldAbilitySlot::Ability1, Error));
    TestEqual(TEXT("Failed ability leaves remaining action untouched"),
              Source->GetActionsRemaining(), 1);
    Source->BeginActivation();
    if (!TestTrue(TEXT("Artillery can spend two actions"),
                  Ability->TryBeginAbility(ESkaldAbilitySlot::Ability1, Error)))
    {
        return false;
    }
    TestEqual(TEXT("Artillery spends both actions"), Source->GetActionsRemaining(), 0);
    Source->PerformAbilityAttack(Target, 3, true);
    TestTrue(TEXT("Prepaid ability attack starts with no actions left"),
             Source->IsResolvingQueuedAttack());
    TestEqual(TEXT("Ability attack does not alter basic range"), Source->Stats.AttackRange, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEliteAbilityCooldownAndHealingTest,
    "Skald.Ability.Active.EliteCooldownAndHealing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEliteAbilityCooldownAndHealingTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }

    AFighterPawn* Fighter = World->SpawnActor<AFighterPawn>();
    if (!TestNotNull(TEXT("Fighter"), Fighter))
    {
        return false;
    }
    Fighter->Stats.ArmyCost = 5;
    Fighter->Stats.Health = 4;
    Fighter->InitializeMaxHealth(8);
    USkaldAbilityComponent* Ability = Fighter->GetAbilityComponent();
    Fighter->Faction = ESkaldFaction::LizardFolk;
    Ability->RefreshAbilityLoadout(Fighter->Stats, Fighter->Faction);
    Fighter->BeginActivation();

    FText Error;
    TestTrue(TEXT("Primeval Regeneration activates"),
             Ability->TryBeginAbility(ESkaldAbilitySlot::Ability1, Error));
    TestEqual(TEXT("Regeneration restores three health"), Fighter->Stats.Health, 7);
    TestFalse(TEXT("Regeneration cannot be used twice on cooldown"),
              Ability->TryBeginAbility(ESkaldAbilitySlot::Ability1, Error));

    Fighter->Faction = ESkaldFaction::Orc;
    Ability->RefreshAbilityLoadout(Fighter->Stats, Fighter->Faction);
    Fighter->BeginActivation();
    TestTrue(TEXT("WAAAGH Roar activates"),
             Ability->TryBeginAbility(ESkaldAbilitySlot::Ability1, Error));
    TestEqual(TEXT("WAAAGH Roar spends two actions"), Fighter->GetActionsRemaining(), 0);
    for (int32 Round = 0; Round < 3; ++Round)
    {
        Ability->HandleRoundStarted();
    }
    Fighter->BeginActivation();
    TestTrue(TEXT("WAAAGH Roar becomes available after three rounds"),
             Ability->CanActivateAbility(ESkaldAbilitySlot::Ability1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPassiveUndeadNecroticResilienceTest,
                                 "Skald.Ability.Passive.UndeadNecroticResilience",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)

bool FPassiveUndeadNecroticResilienceTest::RunTest(const FString& Parameters)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    TestNotNull(TEXT("World"), World);
    if (!World)
    {
        return false;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AFighterPawn* Human = World->SpawnActor<AFighterPawn>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    AFighterPawn* Undead = World->SpawnActor<AFighterPawn>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    TestNotNull(TEXT("Human fighter"), Human);
    TestNotNull(TEXT("Undead fighter"), Undead);
    if (!Human || !Undead)
    {
        return false;
    }

    Human->Faction = ESkaldFaction::Human;
    Human->Stats.Health = 3;
    Human->Stats.Strength = 4;
    Human->MaxHealth = Human->Stats.Health;

    Undead->Faction = ESkaldFaction::Undead;
    Undead->Stats.Health = 3;
    Undead->Stats.Strength = 4;
    Undead->MaxHealth = Undead->Stats.Health;

    // The fixture has no GameMode to dispatch BeginPlay to these actors.
    Human->DispatchBeginPlay();
    Undead->DispatchBeginPlay();

    if (USkaldAbilityComponent* HumanAbility = Human->GetAbilityComponent())
    {
        HumanAbility->RefreshAbilityLoadout(Human->Stats, Human->Faction);
    }
    if (USkaldAbilityComponent* UndeadAbility = Undead->GetAbilityComponent())
    {
        UndeadAbility->RefreshAbilityLoadout(Undead->Stats, Undead->Faction);
    }

    const int32 HumanBaseStrength = Human->Stats.Strength;
    const int32 UndeadBaseStrength = Undead->Stats.Strength;
    const int32 UndeadBaseDefence = Undead->Stats.Defence;
    const int32 UndeadBaseAttackDice = Undead->Stats.AttackDice;

    Human->Stats.Health = 1;
    Human->OnHealthChanged.Broadcast(1);
    TestEqual(TEXT("Human loses strength at 1 HP"), Human->Stats.Strength, HumanBaseStrength - 1);

    Human->Stats.Health = 3;
    Human->OnHealthChanged.Broadcast(3);
    TestEqual(TEXT("Human regains strength after healing"), Human->Stats.Strength, HumanBaseStrength);

    Undead->Stats.Health = 1;
    Undead->OnHealthChanged.Broadcast(1);
    TestEqual(TEXT("Undead retains strength at 1 HP"), Undead->Stats.Strength, UndeadBaseStrength);
    TestEqual(TEXT("Undead gains defence at 1 HP"), Undead->Stats.Defence, UndeadBaseDefence + 1);
    TestEqual(TEXT("Undead gains attack dice at 1 HP"), Undead->Stats.AttackDice, UndeadBaseAttackDice + 1);

    Undead->Stats.Health = 3;
    Undead->OnHealthChanged.Broadcast(3);
    TestEqual(TEXT("Undead strength unaffected after healing"), Undead->Stats.Strength, UndeadBaseStrength);
    TestEqual(TEXT("Undead defence bonus removed after healing"), Undead->Stats.Defence, UndeadBaseDefence);
    TestEqual(TEXT("Undead attack dice bonus removed after healing"), Undead->Stats.AttackDice, UndeadBaseAttackDice);

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrogPassiveDifficultTerrainTest,
                                 "Skald.Ability.Passive.FrogTerrainCost",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)

bool FFrogPassiveDifficultTerrainTest::RunTest(const FString& Parameters)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    TestNotNull(TEXT("World"), World);
    if (!World)
    {
        return false;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AFighterPawn* Human = World->SpawnActor<AFighterPawn>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    AFighterPawn* Frog = World->SpawnActor<AFighterPawn>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator, SpawnParams);
    TestNotNull(TEXT("Human fighter"), Human);
    TestNotNull(TEXT("Frog fighter"), Frog);
    if (!Human || !Frog)
    {
        return false;
    }

    Human->Faction = ESkaldFaction::Human;
    Human->Stats.Health = 3;
    Human->Stats.Strength = 4;
    Human->MaxHealth = Human->Stats.Health;

    Frog->Faction = ESkaldFaction::FrogFolk;
    Frog->Stats.Health = 3;
    Frog->Stats.Strength = 4;
    Frog->MaxHealth = Frog->Stats.Health;

    World->Tick(LEVELTICK_All, 0.0f);

    if (USkaldAbilityComponent* HumanAbility = Human->GetAbilityComponent())
    {
        HumanAbility->RefreshAbilityLoadout(Human->Stats, Human->Faction);
    }
    if (USkaldAbilityComponent* FrogAbility = Frog->GetAbilityComponent())
    {
        FrogAbility->RefreshAbilityLoadout(Frog->Stats, Frog->Faction);
    }

    UTestGridOverlayComponent* Grid = NewObject<UTestGridOverlayComponent>();
    TestNotNull(TEXT("Test grid"), Grid);
    if (!Grid)
    {
        return false;
    }

    Grid->SetDifficultCell(FIntPoint::ZeroValue, true);
    Grid->SetDifficultCell(FIntPoint(1, 0), true);

    const int32 HumanCost = Human->GetMovementStepCost(FIntPoint::ZeroValue, FIntPoint(1, 0), Grid);
    const int32 FrogCost = Frog->GetMovementStepCost(FIntPoint::ZeroValue, FIntPoint(1, 0), Grid);

    TestEqual(TEXT("Humans pay difficult terrain cost"), HumanCost, 2);
    TestEqual(TEXT("Frogs ignore difficult terrain"), FrogCost, 1);

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldMovementPreviewTest, "Skald.Query.DiagonalMovement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldMovementPreviewTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }
    auto* GridActor = World->SpawnActor<AGridOverlayActor>();
    auto* Fighter = World->SpawnActor<AFighterPawn>();
    if (!TestNotNull(TEXT("Grid actor"), GridActor) || !TestNotNull(TEXT("Fighter"), Fighter))
    {
        return false;
    }
    auto* Grid = GridActor->FindComponentByClass<UGridOverlayComponent>();
    const auto* CellProperty = FindFProperty<FStructProperty>(AFighterPawn::StaticClass(), TEXT("CurrentCell"));
    if (!TestNotNull(TEXT("Grid"), Grid) || !TestNotNull(TEXT("Cell property"), CellProperty))
    {
        return false;
    }
    if (!GridActor->HasActorBegunPlay())
    {
        GridActor->DispatchBeginPlay();
    }
    const FIntPoint Start(4, 4);
    const FIntPoint Target(5, 5);
    const FIntPoint Corner(5, 4);
    *CellProperty->ContainerPtrToValuePtr<FIntPoint>(Fighter) = Start;
    Fighter->Stats.Health = 10;
    Fighter->Stats.Movement = 1;
    Fighter->BeginActivation();
    const int32 Actions = Fighter->GetActionsRemaining();

    Grid->SetOccupied(Corner, true);
    if (!TestTrue(TEXT("Fixture grid records the occupied corner"), Grid->IsOccupied(Corner)))
    {
        return false;
    }
    TestEqual(TEXT("An occupied corner blocks a one-step diagonal"),
              Fighter->PreviewMove(Target).Block, ESkaldTacticalBlock::Unreachable);
    Fighter->MoveToCell(Target);
    TestEqual(TEXT("Execution also rejects corner cutting"), Fighter->GetCurrentCell(), Start);
    Grid->SetOccupied(Corner, false);
    const FSkaldMovePreview Preview = Fighter->PreviewMove(Target);
    TestEqual(TEXT("Open diagonal is reachable"), Preview.Block, ESkaldTacticalBlock::None);
    TestEqual(TEXT("One open step costs one"), Preview.PathCost, 1);
    TestTrue(TEXT("Path contains both anchors"), Preview.Path == TArray<FIntPoint>{Start, Target});
    TestEqual(TEXT("Preview does not move the fighter"), Fighter->GetCurrentCell(), Start);
    TestEqual(TEXT("Preview and rejected execution spend no actions"), Fighter->GetActionsRemaining(), Actions);
    Fighter->MoveToCell(Target);
    TestEqual(TEXT("Legal movement lands at the preview destination"), Fighter->GetCurrentCell(), Target);
    TestEqual(TEXT("Execution spends one action"), Fighter->GetActionsRemaining(), Actions - 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmpirePassiveInitiativeRerollTest,
                                 "Skald.Ability.Passive.EmpireInitiativeReroll",
                                 EAutomationTestFlags::EditorContext |
                                     EAutomationTestFlags::EngineFilter)

bool FEmpirePassiveInitiativeRerollTest::RunTest(const FString& Parameters)
{
    Skald::Tests::FScopedAutomationTestWorld TestWorld;
    UWorld* World = TestWorld.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }

    const auto SpawnParticipant = [World](const FFighter& Definition)
    {
        FActorSpawnParameters SpawnParams;
        SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AFighterPawn* Fighter = World->SpawnActor<AFighterPawn>(
            FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
        if (Fighter)
        {
            Fighter->Faction = Definition.Faction;
            Fighter->Stats = Definition.Stats;
        }
        return Fighter;
    };

    UGridBattleManager* Manager = NewObject<UGridBattleManager>();
    TestNotNull(TEXT("Battle manager"), Manager);
    if (!Manager)
    {
        return false;
    }

    TArray<FFighter> Attackers;
    Attackers.AddDefaulted(1);
    Attackers[0].Faction = ESkaldFaction::Empire;
    Attackers[0].Stats.Health = 5;

    TArray<FFighter> Defenders;
    Defenders.AddDefaulted(1);
    Defenders[0].Faction = ESkaldFaction::Human;
    Defenders[0].Stats.Health = 5;

    Manager->InitBattle(Attackers, Defenders);
    AFighterPawn* Attacker = SpawnParticipant(Attackers[0]);
    AFighterPawn* Defender = SpawnParticipant(Defenders[0]);
    if (!TestNotNull(TEXT("Attacker fighter"), Attacker) ||
        !TestNotNull(TEXT("Defender fighter"), Defender))
    {
        return false;
    }
    Manager->RegisterFighter(Attacker, true);
    Manager->RegisterFighter(Defender, false);

    const int32 Seed = 1337;
    Manager->SetRandomSeed(Seed);
    Manager->RollInitiative();

    const int32 AttackerRoll = Manager->GetLastInitiativeRollAttacker();
    const int32 DefenderRoll = Manager->GetLastInitiativeRollDefender();

    FRandomStream Stream;
    Stream.Initialize(Seed);
    const int32 InitialAttacker = Stream.RandRange(1, UGridBattleManager::InitiativeDiceSides);
    const int32 InitialDefender = Stream.RandRange(1, UGridBattleManager::InitiativeDiceSides);
    const int32 AttackerReroll = Stream.RandRange(1, UGridBattleManager::InitiativeDiceSides);

    TestTrue(TEXT("Empire reroll at least matches initial"), AttackerRoll >= InitialAttacker);
    if (AttackerReroll > InitialAttacker)
    {
        TestEqual(TEXT("Empire uses better reroll"), AttackerRoll, AttackerReroll);
    }
    else
    {
        TestEqual(TEXT("Empire keeps initial roll when better"), AttackerRoll, InitialAttacker);
    }
    TestEqual(TEXT("Defender roll unchanged without passive"), DefenderRoll, InitialDefender);

    UGridBattleManager* BothEmpireManager = NewObject<UGridBattleManager>();
    TestNotNull(TEXT("Second battle manager"), BothEmpireManager);
    if (!BothEmpireManager)
    {
        return false;
    }

    TArray<FFighter> EmpireAttackers = Attackers;
    TArray<FFighter> EmpireDefenders = Attackers;

    BothEmpireManager->InitBattle(EmpireAttackers, EmpireDefenders);
    AFighterPawn* EmpireAttacker = SpawnParticipant(EmpireAttackers[0]);
    AFighterPawn* EmpireDefender = SpawnParticipant(EmpireDefenders[0]);
    if (!TestNotNull(TEXT("Attacker fighter"), EmpireAttacker) ||
        !TestNotNull(TEXT("Defender fighter"), EmpireDefender))
    {
        return false;
    }
    BothEmpireManager->RegisterFighter(EmpireAttacker, true);
    BothEmpireManager->RegisterFighter(EmpireDefender, false);

    const int32 SecondSeed = 2024;
    BothEmpireManager->SetRandomSeed(SecondSeed);
    BothEmpireManager->RollInitiative();

    const int32 BothAttackerRoll = BothEmpireManager->GetLastInitiativeRollAttacker();
    const int32 BothDefenderRoll = BothEmpireManager->GetLastInitiativeRollDefender();

    FRandomStream SecondStream;
    SecondStream.Initialize(SecondSeed);
    const int32 InitialAttacker2 = SecondStream.RandRange(1, UGridBattleManager::InitiativeDiceSides);
    const int32 InitialDefender2 = SecondStream.RandRange(1, UGridBattleManager::InitiativeDiceSides);
    const int32 AttackerReroll2 = SecondStream.RandRange(1, UGridBattleManager::InitiativeDiceSides);
    const int32 DefenderReroll2 = SecondStream.RandRange(1, UGridBattleManager::InitiativeDiceSides);

    TestTrue(TEXT("Both empire attacker benefits from reroll"), BothAttackerRoll >= InitialAttacker2);
    if (AttackerReroll2 > InitialAttacker2)
    {
        TestEqual(TEXT("Both empire attacker takes better reroll"), BothAttackerRoll, AttackerReroll2);
    }
    else
    {
        TestEqual(TEXT("Both empire attacker keeps initial"), BothAttackerRoll, InitialAttacker2);
    }

    TestTrue(TEXT("Both empire defender benefits from reroll"), BothDefenderRoll >= InitialDefender2);
    if (DefenderReroll2 > InitialDefender2)
    {
        TestEqual(TEXT("Both empire defender takes better reroll"), BothDefenderRoll, DefenderReroll2);
    }
    else
    {
        TestEqual(TEXT("Both empire defender keeps initial"), BothDefenderRoll, InitialDefender2);
    }

    return true;
}

#endif // WITH_AUTOMATION_TESTS
#endif // defined(WITH_AUTOMATION_TESTS)
