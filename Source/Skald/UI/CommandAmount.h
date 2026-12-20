#pragma once
#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "CommandAmount.generated.h"

class USpinBox;

// Present integer controls while retaining the original Blueprint value and events.
UCLASS()
class SKALD_API UCommandAmount : public UWidget {
  GENERATED_BODY()
public:
  void Configure(USpinBox *InSource, int32 Low, int32 High, int32 Pool = -1,
                 int32 Destination = -1, bool bDeploy = false);
protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;
private:
  UPROPERTY(Transient)
  TObjectPtr<USpinBox> Source;
  int32 Minimum = 1, Maximum = 1, Available = -1, Garrison = -1;
  bool bReinforcing = false;
  int32 ReadAmount() const;
  void WriteAmount(int32 Amount);
  FText Summary() const;
};
