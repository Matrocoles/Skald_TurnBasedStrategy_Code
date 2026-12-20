#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "Components/ComboBoxString.h"
#include "Styling/SlateBrush.h"
#include "SettingsWidget.generated.h"

class ULobbyMenuWidget;
class UUserWidget;
class UButton;
class UComboBoxString;
class USlider;
class USoundClass;
class USoundMix;
class USkaldGameUserSettings;
/**
 * Shared lobby and pause settings. Edits are staged until Apply.
 */
UCLASS(Blueprintable, BlueprintType)
class SKALD_API USettingsWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    UButton* ApplyButton;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    UButton* MainMenuButton;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    UButton* ExitButton;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    UComboBoxString* DisplaySizeCombo;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    UComboBoxString* GraphicsQualityCombo;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    USlider* AudioSlider;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    USlider* EnemyTurnDelaySlider;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Widgets", meta = (BindWidgetOptional))
    USlider* BattleActionDelaySlider;

    UPROPERTY(EditAnywhere, Category="Skald|Audio")
    USoundMix* MasterSoundMix;

    UPROPERTY(EditAnywhere, Category="Skald|Audio")
    USoundClass* MasterSoundClass;

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void SetLobbyMenu(ULobbyMenuWidget* InMenu);

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void SetOwningMenu(UUserWidget* InMenu);

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UFUNCTION(BlueprintCallable)
    void OnApply();

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void OnMainMenu();

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void OnExit();

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void HandleResolutionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void HandleQualityChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void HandleAudioChanged(float Value);

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void HandleEnemyTurnDelayChanged(float Value);

    UFUNCTION(BlueprintCallable, Category="Skald|Widgets")
    void HandleBattleActionDelayChanged(float Value);

public:
    /** Called when the exit confirmation dialog is dismissed without quitting. */
    void HandleExitDeclined();

    /** Clear the active exit confirmation widget if present. */
    void ClearExitConfirmation();

private:
    UPROPERTY()
    TWeakObjectPtr<UUserWidget> OwningMenu;

    struct FDraft {
        int32 Mode = 1, Resolution = 0, Limit = 0, Sync = 0, Preset = 3;
        int32 Shadows = 3, Textures = 3, Effects = 3, Edges = 3, Distance = 3, Post = 3, Foliage = 3;
        int32 Invert = 0, Focus = 1;
        float Gain = 1.f, Orbit = 1.f, Pan = 1.f, Zoom = 1.f, Shake = 1.f;
        float Hold = 1.45f, Campaign = 5.f, Battle = 1.f;
        bool bApplyPreset = false;
    } Edit;
    TArray<FIntPoint> Modes;
    TArray<float> FrameCaps;
    int32 Page = 0;
    FSlateBrush FrameBrush;
    UPROPERTY(Transient)
    TObjectPtr<class UTexture2D> FrameArt;
    FText Status;
    bool bPreview = false;
    int32 OriginalMode = 1;
    FIntPoint OriginalSize = FIntPoint::ZeroValue;
    double Deadline = 0;
    FTSTicker::FDelegateHandle Watchdog;
    void ReadSettings();
    void SaveDraft();
    void RevertDisplay();
    void ChangePreset(int32 Level);
    void MarkEdited();
    TWeakObjectPtr<class UQuitConfirmationWidget> ExitConfirmationWidget;
};
