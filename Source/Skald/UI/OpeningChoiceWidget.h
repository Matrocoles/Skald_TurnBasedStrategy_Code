#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OpeningChoiceWidget.generated.h"

UCLASS()
class SKALD_API UOpeningChoiceWidget : public UUserWidget {
  GENERATED_BODY()
public:
  bool bCampaign = false;
protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;
};
