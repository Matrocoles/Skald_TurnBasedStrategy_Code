#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Skald_GameUserSettings.h"
#include "SettingsWidget.h"
#include "Skald_PlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace {
TSharedPtr<SButton> FindSettingsButton(const TSharedRef<SWidget>& Widget, const FString& Caption) {
    if (Widget->GetType() == TEXT("SButton")) {
        FChildren* Children = Widget->GetChildren();
        for (int32 Index = 0; Children && Index < Children->Num(); ++Index) {
            const auto Child = Children->GetChildAt(Index);
            if (Child->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Child)->GetText().ToString() == Caption)
                return StaticCastSharedRef<SButton>(Widget);
        }
    }
    FChildren* Children = Widget->GetChildren();
    for (int32 Index = 0; Children && Index < Children->Num(); ++Index) {
        if (auto Result = FindSettingsButton(Children->GetChildAt(Index), Caption)) return Result;
    }
    return nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldSettingsPersistenceTest, "Skald.UI.SettingsPersistence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldSettingsPersistenceTest::RunTest(const FString&) {
    const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Diagnostics"),
        FString::Printf(TEXT("SettingsFixture-%s"), *FGuid::NewGuid().ToString())));
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Ini = FPaths::Combine(Directory, TEXT("GameUserSettings.ini"));
    {
        FConfigCacheIni IsolatedCache(EConfigCacheType::Temporary);
        IsolatedCache.Add(Ini, FConfigFile());
        auto* Preferences = NewObject<USkaldGameUserSettings>();
        Preferences->MasterGain = .37f;
        Preferences->CameraPan = 1.45f;
        Preferences->CameraOrbit = .75f;
        Preferences->CameraZoom = 1.8f;
        Preferences->CameraShakeScale = .35f;
        Preferences->bInvertPitch = true;
        Preferences->bFocusedDice = false;
        Preferences->FaceHold = 2.3f;
        Preferences->SetEnemyTurnStepDelay(8.f);
        Preferences->SetBattleActionDelay(2.f);
        Preferences->SetScreenResolution(FIntPoint(1280, 720));
        Preferences->SetFullscreenMode(EWindowMode::Windowed);
        Preferences->SetVSyncEnabled(true);
        Preferences->SetFrameRateLimit(60.f);
        // SaveSettings uses UObject's Config serializer. Isolate that serializer
        // from the engine's live GameUserSettings and editor scalability files.
        Preferences->SaveConfig(CPF_Config, *Ini, &IsolatedCache, false);
        if (FConfigFile* File = IsolatedCache.Find(Ini)) {
            File->bCanSaveAllSections = true;
            FString Serialized;
            File->WriteToString(Serialized, Ini);
            TestTrue(TEXT("Settings serialized to disk"), FFileHelper::SaveStringToFile(Serialized, *Ini));
        } else {
            AddError(TEXT("Isolated settings config was not created"));
        }
        TestTrue(TEXT("Settings saved to isolated INI"), FPaths::FileExists(Ini));
        FConfigFile Reloaded;
        Reloaded.Read(Ini);
        GConfig->Add(Ini, Reloaded);
        auto* Restored = NewObject<USkaldGameUserSettings>();
        Restored->MasterGain = 1.f;
        Restored->bFocusedDice = true;
        Restored->SetBattleActionDelay(1.f);
        Restored->LoadConfig(Restored->GetClass(), *Ini);
        TestEqual(TEXT("Master volume persists"), Restored->MasterGain, .37f);
        TestEqual(TEXT("Pan persists"), Restored->CameraPan, 1.45f);
        TestEqual(TEXT("Orbit persists"), Restored->CameraOrbit, .75f);
        TestEqual(TEXT("Zoom persists"), Restored->CameraZoom, 1.8f);
        TestEqual(TEXT("Shake persists"), Restored->CameraShakeScale, .35f);
        TestTrue(TEXT("Invert pitch persists"), Restored->bInvertPitch);
        TestFalse(TEXT("Tray presentation preference persists"), Restored->bFocusedDice);
        TestEqual(TEXT("Result hold persists"), Restored->FaceHold, 2.3f);
        TestEqual(TEXT("World AI pace persists"), Restored->GetEnemyTurnStepDelay(), 8.f);
        TestEqual(TEXT("Battle AI pace persists"), Restored->GetBattleActionDelay(), 2.f);
        TestEqual(TEXT("Window mode persists"), Restored->GetFullscreenMode(), EWindowMode::Windowed);
        TestEqual(TEXT("Resolution persists"), Restored->GetScreenResolution(), FIntPoint(1280,720));
        TestTrue(TEXT("VSync persists"), Restored->IsVSyncEnabled());
        TestEqual(TEXT("Frame cap persists"), Restored->GetFrameRateLimit(), 60.f);
        GConfig->UnloadFile(Ini);
    }
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Fixture world"), World)) return false;
    auto* Controller = World->SpawnActor<ASkaldPlayerController>();
    FString Error;
    auto* LocalPlayer = World->GetGameInstance()->CreateLocalPlayer(0, Error, false);
    if (!Controller || !LocalPlayer) return false;
    Controller->SetPlayer(LocalPlayer);
    auto* Class = LoadClass<USettingsWidget>(nullptr, TEXT("/Game/Blueprints/UI/Skald_SettingsWidget.Skald_SettingsWidget_C"));
    if (!TestNotNull(TEXT("Settings Blueprint"), Class)) return false;
    auto* Menu = CreateWidget<USettingsWidget>(Controller, Class);
    if (!TestNotNull(TEXT("Settings menu"), Menu)) return false;
    Menu->AddToViewport();
    const auto Root = Menu->TakeWidget();
    for (const FString Tab : {FString(TEXT("Display")), FString(TEXT("Graphics")), FString(TEXT("Sound & camera")), FString(TEXT("Battle"))}) {
        auto Button = FindSettingsButton(Root, Tab);
        if (TestTrue(*FString::Printf(TEXT("Native settings tab %s exists"), *Tab), Button.IsValid())) Button->SimulateClick();
    }
    TestTrue(TEXT("Apply changes button present"), FindSettingsButton(Root, TEXT("Apply changes")).IsValid());
    const auto* Current = USkaldGameUserSettings::GetSkaldGameUserSettings();
    if (TestNotNull(TEXT("Registered custom settings"), Current)) {
        const float OriginalGain = Current->MasterGain;
        auto Defaults = FindSettingsButton(Root, TEXT("Defaults"));
        if (Defaults) Defaults->SimulateClick();
        TestEqual(TEXT("Staged defaults do not change live settings"), Current->MasterGain, OriginalGain);
    }
    auto Back = FindSettingsButton(Root, TEXT("Back"));
    if (TestTrue(TEXT("Back button present"), Back.IsValid())) Back->SimulateClick();
    TestFalse(TEXT("Back closes the settings menu"), Menu->IsInViewport());
    return true;
}
#endif
