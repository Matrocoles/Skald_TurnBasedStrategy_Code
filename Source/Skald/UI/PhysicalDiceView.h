#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PhysicalDiceView.generated.h"

/** A passive player-screen layer. It never takes input or changes the view target. */
UCLASS()
class SKALD_API UPhysicalDiceView : public UUserWidget {
  GENERATED_BODY()
public:
  void BeginRoll(const FGuid &Id, const TArray<AActor*> &Actors, FVector Extent, bool bInitiative);
  void Reveal(const FGuid &Id, const TArray<int32> &Values, bool bServerConfirmation = false);
  void AwaitConfirmation(const FGuid &Id);
  void Describe(const FGuid &Id, int32 HitTarget, int32 StrategicRound, const FString &Roller);
  void ResetContest();
  void ShowDraw(int32 Face);
  void Stop();
  bool IsLivePresentation() const { return CurrentRoll.IsValid() && !bConfirmed && !bAwaitingConfirmation; }

protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;
  virtual void NativeDestruct() override;
  virtual void NativeTick(const FGeometry &Geometry, float Seconds) override;

private:
  UPROPERTY(Transient)
  TObjectPtr<class UTextureRenderTarget2D> Target;
  UPROPERTY(Transient)
  TObjectPtr<class USceneCaptureComponent2D> Capture;
  UPROPERTY(Transient)
  TObjectPtr<class UTextBlock> Heading;
  UPROPERTY(Transient)
  TObjectPtr<class UTextBlock> Readout;
  UPROPERTY(Transient)
  TObjectPtr<class UImage> Picture;
  UPROPERTY(Transient)
  TObjectPtr<class UFocusedDice> CloseUp;
  UPROPERTY(Transient)
  TObjectPtr<class USizeBox> Area;
  // Each strategic participant rolls independently and may finish out of order.
  UPROPERTY(Transient)
  TObjectPtr<class UHorizontalBox> Contest;
  struct FSeat {
    TWeakObjectPtr<UFocusedDice> Die;
    TWeakObjectPtr<UTextBlock> Label;
    FString Name;
    int32 Value = 0;
  };
  TMap<FGuid, FSeat> Seats;
  int32 ContestRound = 0;
  bool bContest = false;
  bool bFocus = false;
  bool bConfirmed = false;
  bool bAwaitingConfirmation = false;
  FGuid CurrentRoll;
  float FrameDelay = 0.f;
  float Lifetime = 0.f;
  FVector TrayExtent = FVector::ZeroVector;
  TArray<TWeakObjectPtr<AActor>> TrackedDice;
  void CaptureTray();
  void ReleaseCapture();
};
