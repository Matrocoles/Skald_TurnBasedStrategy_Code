#include "Tests/SkaldAutomationTestHelpers.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/BattleFeedbackProbe.h"
#include "FighterPawn.h"
#include "UI/BattleHUDWidget.h"
#include "UI/W_FloatingText.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "UI/PrepareForBattleWidget.h"
#include "UI/SkaldMainHUDWidget.h"
#include "Skald_PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldBattleFeedbackTest, "Skald.Battle.HUD.AttackFeedbackQueue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldBattleFeedbackTest::RunTest(const FString&) {
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Fixture world"), World)) return false;
    auto* Controller = World->SpawnActor<ASkaldPlayerController>();
    FString Error;
    auto* Local = World->GetGameInstance()->CreateLocalPlayer(0, Error, false);
    if (!Controller || !Local) return false;
    Controller->SetPlayer(Local);
    auto* Class = LoadClass<UBattleHUDWidget>(nullptr, TEXT("/Game/Blueprints/UI/Skald_BattleHudWidget.Skald_BattleHudWidget_C"));
    if (!TestNotNull(TEXT("Existing battle HUD Blueprint"), Class)) return false;
    auto* HUD = CreateWidget<UBattleHUDWidget>(Controller, Class);
    if (!TestNotNull(TEXT("Battle HUD"), HUD)) return false;
    HUD->AddToViewport();
    HUD->ShowCombatFloater(FVector::ZeroVector, FText::FromString(TEXT("MISS")), FLinearColor::White, 1.f, true, 60.f);
    TArray<UUserWidget*> Floaters;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Floaters, UW_FloatingText::StaticClass(), true);
    TestTrue(TEXT("Fixture creates a real passive floater"), Floaters.Num() > 0);
    TestFalse(TEXT("A visible passive floater cannot block combat progression"), HUD->IsCombatPresentationActive());
    auto* Probe = NewObject<UBattleFeedbackProbe>(HUD);
    HUD->OnResolutionComplete.AddDynamic(Probe, &UBattleFeedbackProbe::Completed);
    HUD->OnDiceOutcomeRevealed.AddDynamic(Probe, &UBattleFeedbackProbe::Revealed);
    TArray<int32> ExpectedDamage, ExpectedFaces;
    for (int32 Batch = 0; Batch < 8; ++Batch) {
        for (int32 Scenario = 0; Scenario < 4; ++Scenario) {
            const TArray<int32> Rolls = Scenario == 0 ? TArray<int32>{1,2} :
                Scenario == 1 ? TArray<int32>{6} : TArray<int32>{4,6,1};
            FFighterStats AttackerStats, DefenderStats;
            AttackerStats.Strength = DefenderStats.Defence = 3;
            AttackerStats.AttackDice = Rolls.Num();
            AttackerStats.AttackDamage = 1;
            AttackerStats.CriticalBonusDamage = 1;
            DefenderStats.Health = Scenario == 3 ? 3 : 12;
            FRandomStream Scratch(19);
            const FDiceRollResult Result = UGridBattleManager::ResolveAttackDice(AttackerStats, DefenderStats, Scratch, Rolls);
            if (Scenario == 0) TestEqual(TEXT("All misses do no damage"), Result.TotalDamage, 0);
            if (Scenario == 1) TestEqual(TEXT("Critical deals bonus damage"), Result.TotalDamage, 2);
            if (Scenario == 2) TestEqual(TEXT("Multiple hits deal combined damage"), Result.TotalDamage, 3);
            if (Scenario == 3) TestEqual(TEXT("Lethal hit reaches zero health"), Result.EndingHealth, 0);
            ExpectedFaces.Append(Rolls);
            ExpectedDamage.Add(Result.TotalDamage);
            HUD->QueueDiceResolution(nullptr, nullptr, Result, false);
        }
    }
    Skald::Tests::TickAutomationTimers(*World, 1800, 1.f/60.f);
    TestTrue(TEXT("All 32 attacks complete exactly once in order"), Probe->CompletedDamage == ExpectedDamage);
    TestTrue(TEXT("Each miss, hit and critical receives exactly one ordered reveal"), Probe->RevealedFaces == ExpectedFaces);
    TestFalse(TEXT("Presentation queue releases the activation"), HUD->IsCombatPresentationActive());
    Skald::Tests::TickAutomationTimers(*World, 120, 1.f/60.f);
    TestEqual(TEXT("No delayed duplicate completion"), Probe->CompletedDamage.Num(), 32);
    auto* Enemy = World->SpawnActor<AFighterPawn>();
    if (!TestNotNull(TEXT("Enemy for repeated HUD attachment"), Enemy)) return false;
    // Recreate an existing listener before the replicated selection cache catches up.
    Enemy->OnHealthDisplayUpdated.AddUniqueDynamic(HUD, &UBattleHUDWidget::HandleEnemyHealthDisplayChanged);
    HUD->UpdateEnemyStatFighterBinding(Enemy);
    HUD->UpdateEnemyStatFighterBinding(nullptr);
    TestFalse(TEXT("One detach removes the only enemy listener"),
        Enemy->OnHealthDisplayUpdated.IsAlreadyBound(HUD, &UBattleHUDWidget::HandleEnemyHealthDisplayChanged));
    HUD->UpdateEnemyStatFighterBinding(Enemy);
    HUD->bManualAttackRollPromptActive = true;
    HUD->RemoveFromParent();
    TestFalse(TEXT("Manual roll cannot retain enemy binding at teardown"),
        Enemy->OnHealthDisplayUpdated.IsAlreadyBound(HUD, &UBattleHUDWidget::HandleEnemyHealthDisplayChanged));
    auto* PrepareClass = LoadClass<UPrepareForBattleWidget>(nullptr, TEXT("/Game/Blueprints/UI/Skald_PrepareForBattleWidget.Skald_PrepareForBattleWidget_C"));
    if (!TestNotNull(TEXT("Existing preparation Blueprint"), PrepareClass)) return false;
    auto* Prepare = CreateWidget<UPrepareForBattleWidget>(Controller, PrepareClass);
    if (!TestNotNull(TEXT("Preparation dialog"), Prepare)) return false;
    Prepare->SetBriefing(false, true, FText::FromString(TEXT("Human")), FText::FromString(TEXT("Orc")));
    Prepare->SetupBattleDetails(FText::FromString(TEXT("Attacker")), FText::FromString(TEXT("Origin")), nullptr,
        FText::FromString(TEXT("Defender")), FText::FromString(TEXT("Target")), nullptr, 7, 4);
    Prepare->AddToViewport();
    TestEqual(TEXT("Attacking territory"), Prepare->AttackingTerritoryName->GetText().ToString(), FString(TEXT("Origin")));
    TestEqual(TEXT("Defending territory"), Prepare->DefendingTerritoryName->GetText().ToString(), FString(TEXT("Target")));
    Prepare->SetRetreatButtonVisibility(ESlateVisibility::Visible);
    TestTrue(TEXT("Defender can select retreat"), Prepare->RetreatButton && Prepare->RetreatButton->GetIsEnabled());
    Prepare->SetRetreatButtonVisibility(ESlateVisibility::Collapsed);
    TestFalse(TEXT("Retreat disabled when unavailable"), Prepare->RetreatButton && Prepare->RetreatButton->GetIsEnabled());
    Prepare->MarkReady();
    Prepare->RemoveFromParent();
    auto* Main = CreateWidget<USkaldMainHUDWidget>(Controller, USkaldMainHUDWidget::StaticClass());
    if (!TestNotNull(TEXT("Campaign HUD"), Main)) return false;
    Main->LocalPlayerID = 256;
    Main->PrepareForBattleWidgetClass = PrepareClass;
    FPrepareForBattlePromptData Prompt;
    Prompt.AttackerPlayerID = 257;
    Prompt.DefenderPlayerID = 256;
    Prompt.AttackingTerritoryID = 7;
    Prompt.DefendingTerritoryID = 6;
    Prompt.Exits.SetNum(2);
    Prompt.Exits[0].Site = 5;
    Prompt.Exits[1].Site = 37;
    Main->ShowPrepareForBattleDialog(Prompt);
    auto* Brief = Main->ActivePrepareForBattleWidget;
    if (!TestNotNull(TEXT("Defender briefing"), Brief) ||
        !TestNotNull(TEXT("Route selector"), Brief->RouteButton.Get())) return false;
    Brief->RouteButton->OnClicked.Broadcast();
    Main->ShowPrepareForBattleDialog(Prompt);
    TestTrue(TEXT("Opponent ready refresh preserves live briefing"),
        Brief == Main->ActivePrepareForBattleWidget);
    auto Selected = [Main]() {
        const auto* Current = Main->ActivePrepareForBattleWidget;
        return Current && Current->RoutesShown.IsValidIndex(Current->RouteIndex) ?
            Current->RoutesShown[Current->RouteIndex].Site : INDEX_NONE;
    };
    TestEqual(TEXT("Defender choice survives opponent ready"), Selected(), 37);
    Prompt.Exits.Swap(0, 1);
    Main->ShowPrepareForBattleDialog(Prompt);
    TestEqual(TEXT("Selection follows site rather than index"), Selected(), 37);
    Prompt.Exits.RemoveAt(0);
    Main->ShowPrepareForBattleDialog(Prompt);
    TestEqual(TEXT("Invalidated route cannot be retained"), Selected(), 5);
    Main->HidePrepareForBattleDialog();
    Prompt.Exits.AddDefaulted();
    Prompt.Exits.Last().Site = 37;
    Main->ShowPrepareForBattleDialog(Prompt);
    TestEqual(TEXT("New preparation starts with its default"), Selected(), 5);
    Main->HidePrepareForBattleDialog();
    return true;
}
#endif
