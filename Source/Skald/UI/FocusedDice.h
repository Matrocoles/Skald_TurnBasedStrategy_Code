#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FocusedDice.generated.h"

// Read-only projection of the live physical throw. Only the result event may
// align a face to the viewer. The underlying bodies are never moved by the HUD.
UCLASS()
class SKALD_API UFocusedDice : public UUserWidget {
  GENERATED_BODY()
public:
  void Track(const TArray<AActor*> &Actors, FVector Extent);
  void Confirm(const TArray<int32> &Values);
  void Advance(float Seconds);
protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;
  virtual int32 NativePaint(const FPaintArgs &Args, const FGeometry &Geometry,
      const FSlateRect &Clip, FSlateWindowElementList &List, int32 Layer,
      const FWidgetStyle &Style, bool bParentEnabled) const override;
private:
  struct FDie {
    TWeakObjectPtr<AActor> Body;
    FColor Enamel = FColor(255,238,195);
    FQuat PreviousBody = FQuat::Identity;
    FQuat DisplayTarget = FQuat::Identity;
    FQuat Spin = FQuat::Identity;
    FQuat Finish = FQuat::Identity;
    FVector Drift = FVector::ZeroVector;
    int32 Faces[6] = {2,5,3,4,1,6};
  };
  TArray<FDie> Dice;
  FVector Origin = FVector::ZeroVector;
  FVector Half = FVector::OneVector;
  float RevealAge = -1.f;
};
