#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/SkaldAutomationTestHelpers.h"
#include "UI/PhysicalDiceView.h"
#include "Skald_GameUserSettings.h"
#include "Skald_PlayerController.h"
#include "SkaldDiceD6.h"
#include "DiceRollArena.h"
#include "DiceRollConfig.h"
#include "Components/HorizontalBox.h"
#include "Components/VerticalBox.h"
#include "Components/SizeBox.h"
#include "Components/ScaleBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldGroupedInitiativeTest, "Skald.UI.Dice.GroupedStrategicInitiative",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldGroupedInitiativeTest::RunTest(const FString&) {
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World)) return false;
    auto* Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
    if (!TestNotNull(TEXT("Settings"), Prefs)) return false;
    TGuardValue<bool> Focus(Prefs->bFocusedDice, true);
    auto* PC = World->SpawnActor<ASkaldPlayerController>();
    FString Error;
    auto* Local = World->GetGameInstance()->CreateLocalPlayer(0, Error, false);
    if (!PC || !Local) return false;
    PC->SetPlayer(Local);
    auto* View = CreateWidget<UPhysicalDiceView>(PC, UPhysicalDiceView::StaticClass());
    if (!TestNotNull(TEXT("Physical dice view"), View)) return false;
    View->AddToViewport();
    auto* Config = NewObject<UDiceRollConfig>(World);
    const FVector Normals[] = { FVector::UpVector, FVector::ForwardVector, FVector::RightVector,
        FVector::LeftVector, FVector::BackwardVector, FVector::DownVector };
    for (int32 I = 0; I < UE_ARRAY_COUNT(Normals); ++I) {
        auto& Face = Config->FaceLookup.AddDefaulted_GetRef(); Face.LocalNormal = Normals[I]; Face.FaceValue = I + 1;
    }
    auto MakeScene = [&](FVector Position, FLinearColor Tint) {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Arena = World->SpawnActor<ADiceRollArena>(Position, FRotator::ZeroRotator, Params);
        auto* Die = World->SpawnActor<ASkaldDiceD6>(Position, FRotator::ZeroRotator, Params);
        if (Die) { Die->InitialiseFromConfig(Config); Die->PreparePresentation(); Die->ApplyTint(Tint, Config->DiceTintParameter); }
        return TArray<AActor*>{Arena, Die};
    };
    const auto First = MakeScene(FVector(0,0,1000), FLinearColor::Blue);
    const auto Second = MakeScene(FVector(5000,0,1000), FLinearColor::Red);
    const FGuid A = FGuid::NewGuid(), B = FGuid::NewGuid();
    View->BeginRoll(A, First, Config->ArenaBounds.GetExtent(), true);
    View->Describe(A, 0, 1, TEXT("Blue commander"));
    View->BeginRoll(B, Second, Config->ArenaBounds.GetExtent(), true);
    View->Describe(B, 0, 1, TEXT("Red commander"));
    const auto* Property = FindFProperty<FObjectProperty>(UPhysicalDiceView::StaticClass(), TEXT("Contest"));
    auto* Contest = Property ? Cast<UHorizontalBox>(Property->GetObjectPropertyValue_InContainer(View)) : nullptr;
    if (!TestNotNull(TEXT("Grouped contest row"), Contest)) return false;
    TestEqual(TEXT("Both live rollers appear in one row"), Contest->GetChildrenCount(), 2);
    auto ReadSeat = [Contest](int32 Index) {
        auto* Column = Cast<UVerticalBox>(Contest->GetChildAt(Index));
        auto* Size = Column ? Cast<USizeBox>(Column->GetChildAt(1)) : nullptr;
        auto* Scale = Size ? Cast<UScaleBox>(Size->GetContent()) : nullptr;
        auto* Label = Scale ? Cast<UTextBlock>(Scale->GetContent()) : nullptr;
        return Label ? Label->GetText().ToString() : FString();
    };
    View->Reveal(B, {5}, true);
    TestTrue(TEXT("First roller still pending after second finishes"), View->IsLivePresentation());
    TestEqual(TEXT("Second confirmed result belongs to its roller"), ReadSeat(1), FString(TEXT("Red commander   5")));
    View->Reveal(A, {3});
    TestFalse(TEXT("Both completed means the group is confirmed"), View->IsLivePresentation());
    TestEqual(TEXT("First result belongs to first roller"), ReadSeat(0), FString(TEXT("Blue commander   3")));
    View->Reveal(A, {6});
    TestEqual(TEXT("Duplicate result cannot overwrite confirmed face"), ReadSeat(0), FString(TEXT("Blue commander   3")));
    const FGuid C = FGuid::NewGuid();
    View->BeginRoll(C, First, Config->ArenaBounds.GetExtent(), true);
    View->Describe(C, 0, 2, TEXT("Blue commander"));
    TestEqual(TEXT("New initiative round clears only the previous group"), Contest->GetChildrenCount(), 1);
    View->Reveal(B, {6});
    TestTrue(TEXT("Late previous-round result does not complete reroll"), View->IsLivePresentation());
    View->Reveal(C, {4});
    TestEqual(TEXT("Reroll value remains associated with current round"), ReadSeat(0), FString(TEXT("Blue commander   4")));
    View->RemoveFromParent();
    return true;
}
#endif
