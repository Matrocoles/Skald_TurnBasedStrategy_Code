#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AttackFeedback.generated.h"

struct FDiceRollResult;

/** Passive battle feedback. The animation never owns the combat completion callback. */
UCLASS()
class SKALD_API UAttackFeedback : public UUserWidget {
  GENERATED_BODY()
public:
  void Present(const FDiceRollResult &Result, const FString &TargetName);
protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;
  virtual void NativeTick(const FGeometry &Geometry, float Seconds) override;
private:
  TWeakObjectPtr<class UBorder> Frame;
  TWeakObjectPtr<class UTextBlock> Headline, Breakdown;
  float Age = 0.f;
  float Duration = 0.f;
  bool bCritical = false;
};
