#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FocusedDice.generated.h"

// Read-only projection of live physics poses and separate confirmed result faces.
UCLASS()
class SKALD_API UFocusedDice : public UUserWidget {
  GENERATED_BODY()
public:
  bool Track(const TArray<AActor*> &Actors, FVector Extent);
  void Confirm(const TArray<int32> &Values);
  void Advance(float Seconds);
  void Clear();
  void PreviewCampaign(int32 Sides,int32 Value,float Elapsed);

protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;
  virtual int32 NativePaint(const FPaintArgs &Args, const FGeometry &Geometry,
      const FSlateRect &Clip, FSlateWindowElementList &List, int32 Layer,
      const FWidgetStyle &Style, bool bParentEnabled) const override;
private:
  struct FDie {
    TWeakObjectPtr<AActor> Body;
    FQuat Spin = FQuat::Identity;
    int32 ConfirmedValue = INDEX_NONE;
    FColor Tint = FColor::White;
    FVector Drift = FVector::ZeroVector;
    int32 Faces[6] = {};
  };
  TArray<FDie> Dice;
  FVector Origin = FVector::ZeroVector;
  FVector Half = FVector::OneVector;
  int32 CampaignSides=6;
  bool bShowingResults = false;
};
