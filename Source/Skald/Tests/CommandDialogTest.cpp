#include "SkaldAutomationTestHelpers.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "StartGameWidget.h"
#include "ChoosePlayerWidget.h"
#include "UI/ConfirmAttackWidget.h"
#include "UI/DeployWidget.h"
#include "UI/CommandAmount.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Territory.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/SpinBox.h"
#include "Components/VerticalBox.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldCommandDialogTest, "Skald.UI.CommandDialogs",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldCommandDialogTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Fixture world"), World)) return false;
    auto* Controller = World->SpawnActor<ASkaldPlayerController>();
    FString Error;
    ULocalPlayer* LocalPlayer = World->GetGameInstance()->CreateLocalPlayer(0, Error, false);
    if (!TestNotNull(TEXT("Controller"), Controller) || !TestNotNull(TEXT("Local player"), LocalPlayer)) return false;
    Controller->SetPlayer(LocalPlayer);
    auto LoadWidget = [Controller](const TCHAR* Name) -> UUserWidget* {
        const FString Path = FString::Printf(TEXT("/Game/Blueprints/UI/%s.%s_C"), Name, Name);
        UClass* Class = LoadClass<UUserWidget>(nullptr, *Path);
        return Class ? CreateWidget<UUserWidget>(Controller, Class) : nullptr;
    };
    auto* Start = Cast<UStartGameWidget>(LoadWidget(TEXT("Skald_StartGameWidget")));
    if (!TestNotNull(TEXT("Start menu Blueprint"), Start)) return false;
    Start->AddToViewport();
    if (!TestNotNull(TEXT("Single player button"), Start->SingleplayerButton) ||
        !TestNotNull(TEXT("Faction selection"), Start->FactionComboBox)) return false;
    Start->SingleplayerButton->OnClicked.Broadcast();
    TestTrue(TEXT("Single player setup opens"), Start->SetupGroup.IsValid() && Start->SetupGroup->IsVisible());
    TestTrue(TEXT("Faction options loaded"), Start->FactionComboBox->GetOptionCount() > 1);
    Start->RemoveFromParent();
    auto* Network = Cast<UStartGameWidget>(LoadWidget(TEXT("Skald_StartGameWidget")));
    if (!TestNotNull(TEXT("Network menu Blueprint"), Network)) return false;
    Network->AddToViewport();
    if (!TestNotNull(TEXT("Multiplayer button"), Network->MultiplayerButton)) return false;
    Network->MultiplayerButton->OnClicked.Broadcast();
    TestTrue(TEXT("Multiplayer setup opens"), Network->NetworkGroup.IsValid() && Network->NetworkGroup->IsVisible());
    Network->RemoveFromParent();
    auto* Choose = Cast<UChoosePlayerWidget>(LoadWidget(TEXT("Skald_ChoosePlayerWidget")));
    if (!TestNotNull(TEXT("Commander selection Blueprint"), Choose)) return false;
    Choose->AddToViewport();
    if (!TestNotNull(TEXT("Lock-in button"), Choose->LockInButton) ||
        !TestNotNull(TEXT("Commander name"), Choose->DisplayNameBox) ||
        !TestNotNull(TEXT("Commander faction"), Choose->FactionComboBox)) return false;
    TestFalse(TEXT("Empty commander profile cannot lock in"), Choose->LockInButton->GetIsEnabled());
    Choose->DisplayNameBox->SetText(FText::FromString(TEXT("Test Commander")));
    if (Choose->FactionComboBox->GetOptionCount() > 0) Choose->FactionComboBox->SetSelectedIndex(0);
    TestTrue(TEXT("Valid commander profile can lock in"), Choose->LockInButton->GetIsEnabled());
    Choose->RemoveFromParent();
    auto* Attack = Cast<UConfirmAttackWidget>(LoadWidget(TEXT("Skald_ConfirmAttackWidget")));
    if (!TestNotNull(TEXT("Attack confirmation Blueprint"), Attack)) return false;
    Attack->RequiredTroops = SkaldConstants::CapitalAttackArmyRequirement;
    Attack->Setup(Attack->RequiredTroops - 1);
    Attack->AddToViewport();
    if (!TestNotNull(TEXT("Attack approval"), Attack->ApproveButton)) return false;
    TestFalse(TEXT("Insufficient capital army disables approval"), Attack->ApproveButton->GetIsEnabled());
    Attack->RemoveFromParent();
    auto* LegalAttack = Cast<UConfirmAttackWidget>(LoadWidget(TEXT("Skald_ConfirmAttackWidget")));
    if (!TestNotNull(TEXT("Legal attack confirmation"), LegalAttack)) return false;
    LegalAttack->RequiredTroops = SkaldConstants::CapitalAttackArmyRequirement;
    LegalAttack->Setup(LegalAttack->RequiredTroops + 2);
    LegalAttack->AddToViewport();
    TestTrue(TEXT("Legal capital army enables approval"), LegalAttack->ApproveButton->GetIsEnabled());
    TestEqual(TEXT("Defaults to the required army"), FMath::RoundToInt(LegalAttack->ArmySelector->GetValue()), LegalAttack->RequiredTroops);
    LegalAttack->RemoveFromParent();
    auto* Deploy = Cast<UDeployWidget>(LoadWidget(TEXT("Skald_DeployWidget")));
    auto* Source = World->SpawnActor<ATerritory>();
    auto* Destination = World->SpawnActor<ATerritory>();
    if (!TestNotNull(TEXT("Deployment Blueprint"), Deploy) || !Source || !Destination) return false;
    Source->ArmyUnits = 8;
    Deploy->SetupTransfer(Source, Destination, nullptr, 4);
    Deploy->AddToViewport();
    TestTrue(TEXT("Legal transfer enables confirmation"), Deploy->AcceptButton->GetIsEnabled());
    TestEqual(TEXT("Transfer starts with one troop"), FMath::RoundToInt(Deploy->AmountSelector->GetValue()), 1);
    Deploy->RemoveFromParent();
    return true;
}
#endif
