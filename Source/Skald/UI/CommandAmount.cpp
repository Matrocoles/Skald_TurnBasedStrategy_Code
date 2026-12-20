#include "UI/CommandAmount.h"
#include "Components/SpinBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void UCommandAmount::Configure(USpinBox *InSource, int32 Low, int32 High,
                               int32 Pool, int32 Destination, bool bDeploy) {
  Source = InSource;
  Minimum = Low;
  Maximum = FMath::Max(Low, High);
  Available = Pool;
  Garrison = Destination;
  bReinforcing = bDeploy;
}

int32 UCommandAmount::ReadAmount() const {
  return Source ? FMath::Clamp(FMath::RoundToInt(Source->GetValue()), Minimum, Maximum) : Minimum;
}

void UCommandAmount::WriteAmount(int32 Amount) {
  if (!Source) return;
  const int32 Clamped = FMath::Clamp(Amount, Minimum, Maximum);
  if (FMath::IsNearlyEqual(Source->GetValue(), static_cast<float>(Clamped))) return;
  const bool bHasOriginalSlate = Source->GetCachedWidget().IsValid();
  Source->SetValue(Clamped);
  // The native amount control replaces the original spin box in the visible tree.
  // Preserve its Blueprint value-change delegates when it has no Slate widget.
  if (!bHasOriginalSlate) Source->OnValueChanged.Broadcast(Clamped);
}

FText UCommandAmount::Summary() const {
  const int32 Count = ReadAmount();
  FString Line = FString::Printf(TEXT("Limit %d"), Maximum);
  if (Available >= 0) {
    Line += bReinforcing ? TEXT("    Reserve ") : TEXT("    Left behind ");
    Line += FString::FromInt(FMath::Max(0, Available - Count));
  }
  if (Garrison >= 0) Line += FString::Printf(TEXT("    Garrison %d"), Garrison + Count);
  return FText::FromString(Line);
}

TSharedRef<SWidget> UCommandAmount::RebuildWidget() {
  auto Row = SNew(SHorizontalBox);
  auto Step = [&](const TCHAR *Caption, int32 Offset, int32 SetTo) {
    Row->AddSlot().FillWidth(Offset ? 1.f : 1.36f).Padding(3,0)
    [ SNew(SButton)
      .ButtonColorAndOpacity(FLinearColor(.24f,.15f,.065f))
      .HAlign(HAlign_Center).VAlign(VAlign_Center)
      .IsEnabled_Lambda([this,Offset,SetTo] {
        return Offset ? (Offset < 0 ? ReadAmount() > Minimum : ReadAmount() < Maximum)
                      : ReadAmount() != SetTo;
      })
      .OnClicked_Lambda([this,Offset,SetTo] {
        WriteAmount(Offset ? ReadAmount() + Offset : SetTo);
        return FReply::Handled();
      })
      [ SNew(STextBlock).Text(FText::FromString(Caption))
        .ColorAndOpacity(FLinearColor(1.f,.89f,.65f))
        .Font(FCoreStyle::GetDefaultFontStyle("Bold", Offset ? 23 : 16)) ] ];
  };
  Step(TEXT("-"),-1,0);
  Row->AddSlot().FillWidth(2.2f).Padding(3,0)
  [ SNew(SSpinBox<int32>)
    .MinValue(Minimum).MaxValue(Maximum).MinSliderValue(Minimum).MaxSliderValue(Maximum)
    .Delta(1).Justification(ETextJustify::Center)
    .Font(FCoreStyle::GetDefaultFontStyle("Bold",22))
    .Value_UObject(this,&UCommandAmount::ReadAmount)
    .OnValueChanged_UObject(this,&UCommandAmount::WriteAmount)
    .OnValueCommitted_Lambda([this](int32 Number, ETextCommit::Type) { WriteAmount(Number); }) ];
  Step(TEXT("+"),1,0);
  auto Stack = SNew(SVerticalBox);
  Stack->AddSlot().AutoHeight()[ SNew(SBox).HeightOverride(56)[Row] ];
  if (Available >= 0) {
    Step(TEXT("Half"),0,FMath::Max(Minimum,Maximum / 2));
    Step(TEXT("Max"),0,Maximum);
    Stack->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0,14,0,4)
    [ SNew(STextBlock).Text_UObject(this,&UCommandAmount::Summary)
      .ColorAndOpacity(FLinearColor(.93f,.84f,.66f))
      .Font(FCoreStyle::GetDefaultFontStyle("Regular",16)) ];
  }
  return Stack;
}
