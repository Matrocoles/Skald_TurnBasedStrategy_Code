#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "ConfirmAttackWidget.generated.h"

class UButton;
class USpinBox;
class USoundBase;

/**
 * Simple confirmation widget with Approve/Cancel buttons for attack
 * selection.
*/
UCLASS(BlueprintType, Blueprintable)
class SKALD_API UConfirmAttackWidget : public UUserWidget {
  GENERATED_BODY()

public:
  virtual TSharedRef<SWidget> RebuildWidget() override;
  bool bBuiltDialog = false;
  int32 SendLimit = 1;
  int32 RequiredTroops = 1;
  FString Route;
  virtual void NativeConstruct() override;

  /** Configure selector for maximum army size available. */
  UFUNCTION(BlueprintCallable, Category = "Skald|Attack")
  void Setup(int32 MaxUnits);

  /** Spin box allowing the player to choose army size. */
  UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
  USpinBox *ArmySelector;

  UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
  UButton *ApproveButton;

  UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
  UButton *CancelButton;

  /** Number of units chosen by the player. */
  UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Skald|Attack")
  int32 ArmyCount = 1;

  /** Sound to play when the confirm attack widget appears. */
  UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skald|Attack")
  TObjectPtr<USoundBase> SendTroops;

private:
  UFUNCTION(BlueprintCallable, Category = "Skald|Attack")
  void HandleValueChanged(float NewValue);
};
