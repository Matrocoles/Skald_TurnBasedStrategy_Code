#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "FighterPawn.h"
#include "Skald_PlayerCharacter.h"
#include "Skald_PlayerController.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "UI/BattleResultWidget.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldDiceCameraFocusTest, "Skald.Camera.BattleFocusTransition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldDiceCameraFocusTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Fixture world"), World)) return false;
    auto* Camera = World->SpawnActor<ASkald_PlayerCharacter>();
    auto* Fighter = World->SpawnActor<AFighterPawn>(FVector(1800, 800, 100), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Camera"), Camera) || !TestNotNull(TEXT("Focus target"), Fighter)) return false;
    Camera->SetBattleCameraActive(true);
    Camera->FocusCameraOnActor(Fighter);
    TestTrue(TEXT("Fighter focus starts a smooth transition"), Camera->IsCameraTransitionActive());
    Camera->FocusCameraOnActor(Fighter);
    for (int32 Frame = 0; Frame < 80; ++Frame) Camera->Tick(1.f / 60.f);
    TestFalse(TEXT("Repeated focus request still completes"), Camera->IsCameraTransitionActive());
    Camera->ClearCameraFocus();
    Camera->FocusCameraOnActor(Fighter);
    TestTrue(TEXT("A later focus request can transition"), Camera->IsCameraTransitionActive());
    Camera->OrbitBattleCamera(FVector2D(20, 5));
    TestFalse(TEXT("Manual orbit can interrupt focus"), Camera->IsCameraTransitionActive());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldBattleReportBlueprintTest, "Skald.Battle.HUD.CampaignReport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldBattleReportBlueprintTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Fixture world"), World)) return false;
    auto* Controller = World->SpawnActor<ASkaldPlayerController>();
    if (!TestNotNull(TEXT("Controller"), Controller)) return false;
    FString Error;
    ULocalPlayer* LocalPlayer = World->GetGameInstance()->CreateLocalPlayer(0, Error, false);
    if (!TestNotNull(TEXT("Local player"), LocalPlayer)) return false;
    Controller->SetPlayer(LocalPlayer);
    UClass* ReportClass = LoadClass<UBattleResultWidget>(nullptr,
        TEXT("/Game/Blueprints/UI/Skald_BattleResultWidget.Skald_BattleResultWidget_C"));
    if (!TestNotNull(TEXT("Existing result Blueprint class"), ReportClass)) return false;
    auto* Report = CreateWidget<UBattleResultWidget>(Controller, ReportClass);
    if (!TestNotNull(TEXT("Report widget"), Report)) return false;
    Report->AddToViewport();
    Report->SetBattleOutcome(false, true, 2, 3, FLinearColor::Red,
        FText::FromString(TEXT("Defender")), FText::FromString(TEXT("Human")),
        FText::FromString(TEXT("Attacker")), FText::FromString(TEXT("Orc")), false);
    Report->SetCampaignSummary(FText::FromString(TEXT("Test Territory")),
        FText::FromString(TEXT("Attacker captured the territory. Garrison 4")), 6, 5, false, false);

    auto ReadText = [Report](const TCHAR* PropertyName) {
        const FObjectProperty* Property = FindFProperty<FObjectProperty>(UBattleResultWidget::StaticClass(), PropertyName);
        const auto* Text = Property ? Cast<UTextBlock>(Property->GetObjectPropertyValue_InContainer(Report)) : nullptr;
        return Text ? Text->GetText().ToString() : FString();
    };
    TestEqual(TEXT("Local defeat is displayed"), ReadText(TEXT("BattleResultText")), FString(TEXT("Defeat")));
    TestEqual(TEXT("Resolved territory is displayed"), ReadText(TEXT("ResultsText")), FString(TEXT("Test Territory")));
    TestTrue(TEXT("Defender's own losses are shown on its side"), ReadText(TEXT("Casualties")).Contains(TEXT("3")));
    TestTrue(TEXT("Attacker losses remain on the opposing side"), ReadText(TEXT("EnemyCasualties")).Contains(TEXT("2")));
    TestTrue(TEXT("Committed budget is assigned to the correct side"), ReadText(TEXT("LeftRole")).Contains(TEXT("5 committed")));
    const FObjectProperty* ButtonProperty = FindFProperty<FObjectProperty>(UBattleResultWidget::StaticClass(), TEXT("CloseButton"));
    auto* Button = ButtonProperty ? Cast<UButton>(ButtonProperty->GetObjectPropertyValue_InContainer(Report)) : nullptr;
    if (TestNotNull(TEXT("Native continue button"), Button))
    {
        Button->OnClicked.Broadcast();
        TestFalse(TEXT("Continue removes the report"), Report->IsInViewport());
    }
    return true;
}

#endif
