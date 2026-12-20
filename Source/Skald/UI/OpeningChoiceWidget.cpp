#include "UI/OpeningChoiceWidget.h"
#include "Skald_PlayerController.h"
#include "Skald_GameMode.h"
#include "UI/SkaldMainHUDWidget.h"
#include "Engine/World.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

FText ASkaldPlayerController::OpeningPrompt() const {
  if (OpeningRollPurpose == 0) return FText::FromString(TEXT("Roll for initiative"));
  const FString Stage = OpeningRollPurpose == 1 ? TEXT("Deployment order") : TEXT("Campaign order");
  return FText::FromString(Stage + (PendingStrategicInitiativeRound > 1 ?
      TEXT("    /    Tie! Roll again") : TEXT("    /    High roll chooses who starts")));
}

void ASkaldPlayerController::ClientOpeningMessage_Implementation(const FString &Message) {
  if (!IsLocalController()) return;
  if (OpeningChoice) {
    OpeningChoice->RemoveFromParent();
    OpeningChoice = nullptr;
  }
  if (!MainHUD) ShowMainHUD();
  if (MainHUD) MainHUD->UpdateInitiativeText(Message);
}

void ASkaldPlayerController::ClientOpeningChoice_Implementation(bool bCampaign, bool bWinner,
                                                              const FString &WinnerName) {
  if (!IsLocalController()) return;
  if (!bWinner) {
    ClientOpeningMessage_Implementation(WinnerName + TEXT(" chooses who goes first"));
    return;
  }
  if (OpeningChoice) OpeningChoice->RemoveFromParent();
  OpeningChoice = CreateWidget<UOpeningChoiceWidget>(this);
  if (!OpeningChoice) return;
  OpeningChoice->bCampaign = bCampaign;
  OpeningChoice->AddToPlayerScreen(150);
  bShowMouseCursor = true;
}

void ASkaldPlayerController::ServerChooseFirst_Implementation(bool bCampaign, bool bSelf) {
  if (auto *Mode = GetWorld()->GetAuthGameMode<ASkaldGameMode>())
    Mode->ChooseFirst(this, bCampaign, bSelf);
}

TSharedRef<SWidget> UOpeningChoiceWidget::RebuildWidget() {
  const FLinearColor Gold(1.f,.72f,.30f), Ivory(1.f,.93f,.77f);
  const auto *White = FCoreStyle::Get().GetBrush("WhiteBrush");
  auto Line = [](const TCHAR *Copy, int32 Size, FLinearColor Ink) {
    return SNew(STextBlock).Text(FText::FromString(Copy))
        .Font(FCoreStyle::GetDefaultFontStyle("Bold",Size)).ColorAndOpacity(Ink);
  };
  auto Option = [&](bool bSelf) {
    return SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(20,14))
        .ButtonColorAndOpacity(bSelf ? FLinearColor(.38f,.095f,.045f) : FLinearColor(.105f,.077f,.048f))
        .OnClicked_Lambda([this,bSelf] {
          if (auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer()))
            PC->ServerChooseFirst(bCampaign,bSelf);
          return FReply::Handled();
        })[Line(bSelf ? TEXT("I go first") : TEXT("Opponent goes first"),16,Ivory)];
  };
  return SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0,0,0,.48f))
      .Padding(16)
      [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
        [SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
          [SNew(SBorder).BorderImage(White).BorderBackgroundColor(Gold).Padding(2)
            [SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(.023f,.016f,.012f))
              .Padding(FMargin(38,28))
              [SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [Line(TEXT("YOU WON THE ROLL"),15,Gold)]
                + SVerticalBox::Slot().AutoHeight().Padding(0,10,0,24).HAlign(HAlign_Center)
                    [Line(bCampaign ? TEXT("Who opens the campaign?") : TEXT("Who deploys first?"),23,Ivory)]
                + SVerticalBox::Slot().AutoHeight()
                    [SNew(SHorizontalBox)
                      + SHorizontalBox::Slot().FillWidth(1).Padding(4,0)[Option(true)]
                      + SHorizontalBox::Slot().FillWidth(1).Padding(4,0)[Option(false)]]]]]]];
}
