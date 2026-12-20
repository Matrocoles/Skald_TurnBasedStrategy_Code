#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkaldTypes.h"
#include "RevoltChoiceWidget.generated.h"

UCLASS()
class SKALD_API URevoltChoiceWidget : public UUserWidget {
  GENERATED_BODY()
public:
  int32 SiteId = 0;
  int32 SeatTurn = 0;
  int32 Strength = 0;
  FString SiteName;
  TArray<ESkaldFaction> Choices;
protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;
};
