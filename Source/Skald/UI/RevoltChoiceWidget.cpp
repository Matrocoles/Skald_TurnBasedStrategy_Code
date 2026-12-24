#include "UI/RevoltChoiceWidget.h"
#include "Skald_PlayerController.h"
#include "FourArmies.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

void ASkaldPlayerController::ClientRevolutionaries_Implementation(int32 Site, int32 Turn,
    const FString &Name, int32 Points, const TArray<ESkaldFaction> &Options) {
  if (RevoltChoice) {
    RevoltChoice->RemoveFromParent();
    RevoltChoice = nullptr;
  }
  if (!IsLocalController() || Site <= 0) return;
  RevoltChoice = CreateWidget<URevoltChoiceWidget>(this);
  if (!RevoltChoice) return;
  RevoltChoice->SiteId = Site;
  RevoltChoice->SeatTurn = Turn;
  RevoltChoice->SiteName = Name;
  RevoltChoice->Strength = Points;
  RevoltChoice->Choices = Options;
  RevoltChoice->AddToPlayerScreen(155);
  bShowMouseCursor = true;
}

TSharedRef<SWidget> URevoltChoiceWidget::RebuildWidget() {
  const FLinearColor Gold(1.f,.72f,.30f), Ivory(1.f,.93f,.77f);
  const auto *White = FCoreStyle::Get().GetBrush("WhiteBrush");
  auto List = SNew(SVerticalBox);
  List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(8)
    [SNew(STextBlock).Text(FText::FromString(TEXT("REVOLT   /   ") + SiteName))
      .Font(FCoreStyle::GetDefaultFontStyle("Bold",22)).ColorAndOpacity(Gold)];
  List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(8)
    [SNew(STextBlock).Text(FText::FromString(FString::Printf(
      TEXT("Choose the rebel faction you will command   /   %d points"), Strength)))
      .Font(FCoreStyle::GetDefaultFontStyle("Regular",16)).ColorAndOpacity(Ivory)];
  for (int32 I = 0; I < Choices.Num(); I += 2) {
    auto Row = SNew(SHorizontalBox);
    List->AddSlot().AutoHeight()[Row];
    for (int32 J = I; J < FMath::Min(I + 2, Choices.Num()); ++J) {
      const auto Pick = Choices[J];
      Row->AddSlot().FillWidth(1.f).Padding(4)
        [SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(12,10))
          .ButtonColorAndOpacity(FLinearColor(.24f,.095f,.055f))
          .OnClicked_Lambda([this,Pick] {
            if (auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer()))
              PC->ServerResolveRevolt(SiteId, SeatTurn, Pick);
            return FReply::Handled();
          })
          [SNew(STextBlock).Text(FText::FromString(SkaldArmies::Label(Pick, StaticEnum<ESkaldFaction>()->GetDisplayNameTextByValue(int64(Pick)).ToString())))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).ColorAndOpacity(Ivory)]];
    }
  }
  return SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0,0,0,.5f))
    .HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(18)
    [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
      [SNew(SBorder).BorderImage(White).BorderBackgroundColor(Gold).Padding(2)
        [SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(.03f,.019f,.013f))
          .Padding(20)[List]]]];
}
