#include "UI/ConfirmAttackWidget.h"
#include "Components/Button.h"
#include "Components/SpinBox.h"
#include "Kismet/GameplayStatics.h"

void UConfirmAttackWidget::NativeConstruct() {
  Super::NativeConstruct();

  if (ArmySelector) {
    ArmySelector->SetMinValue(1.f);
    ArmySelector->SetDelta(1.f);
    ArmySelector->SetValue(ArmyCount);
    ArmySelector->OnValueChanged.AddDynamic(
        this, &UConfirmAttackWidget::HandleValueChanged);
  }

  if (SendTroops) {
    UGameplayStatics::PlaySound2D(this, SendTroops);
  }
}

void UConfirmAttackWidget::Setup(int32 MaxUnits) {
  SendLimit = MaxUnits;
  MaxUnits = FMath::Max(1, MaxUnits);
  ArmyCount = FMath::Clamp(ArmyCount, FMath::Min(RequiredTroops,MaxUnits), MaxUnits);
  if (ArmySelector) {
    ArmySelector->SetMaxValue(static_cast<double>(MaxUnits));
    ArmySelector->SetValue(ArmyCount);
  }
}

void UConfirmAttackWidget::HandleValueChanged(float NewValue) {
  ArmyCount = FMath::RoundToInt(NewValue);
}
