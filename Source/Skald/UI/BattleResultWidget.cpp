#include "UI/BattleResultWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Kismet/GameplayStatics.h"
#include "Fonts/SlateFontInfo.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UBattleResultWidget::RebuildWidget() {
  EnsureLayout();
  return Super::RebuildWidget();
}

void UBattleResultWidget::NativeConstruct() {
  Super::NativeConstruct();
  EnsureLayout();

  if (CloseButton &&
      !CloseButton->OnClicked.IsAlreadyBound(this, &UBattleResultWidget::HandleCloseClicked)) {
    CloseButton->OnClicked.AddDynamic(this, &UBattleResultWidget::HandleCloseClicked);
  }
}

void UBattleResultWidget::NativeDestruct() {
  if (CloseButton) {
    CloseButton->OnClicked.RemoveAll(this);
  }

  Super::NativeDestruct();
}

void UBattleResultWidget::EnsureLayout() {
  if (!WidgetTree || bBuiltReport) return;
  SetIsFocusable(true);
  auto *Backdrop = WidgetTree->ConstructWidget<UBorder>();
  Backdrop->SetBrushColor(FLinearColor(.005f,.006f,.009f,.74f));
  Backdrop->SetPadding(FMargin(28.f));
  WidgetTree->RootWidget = Backdrop;
  auto *Scale = WidgetTree->ConstructWidget<UScaleBox>();
  Scale->SetStretch(EStretch::ScaleToFit);
  Scale->SetStretchDirection(EStretchDirection::DownOnly);
  Backdrop->SetContent(Scale);
  auto *Frame = WidgetTree->ConstructWidget<UBorder>();
  auto *Cell = CastChecked<UScaleBoxSlot>(Scale->AddChild(Frame));
  Cell->SetHorizontalAlignment(HAlign_Center);
  Cell->SetVerticalAlignment(VAlign_Center);
  Frame->SetPadding(FMargin(42.f,32.f));
  if (auto *Art = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir() / TEXT("SkaldHUD/Frame.jpg"))) {
    FSlateBrush Brush;
    Brush.SetResourceObject(Art);
    Brush.ImageSize = FVector2D(220,220);
    Brush.DrawAs = ESlateBrushDrawType::Box;
    Brush.Margin = FMargin(.15f);
    Frame->SetBrush(Brush);
  } else Frame->SetBrushColor(FLinearColor(.026f,.017f,.012f));
  auto *Body = WidgetTree->ConstructWidget<UVerticalBox>();
  Frame->SetContent(Body);
  const FLinearColor Gold(1.f,.72f,.31f), Ivory(1.f,.93f,.80f);
  auto Label = [this](UVerticalBox *Box, int32 Size, FLinearColor Color, float Width) {
    auto *Text = WidgetTree->ConstructWidget<UTextBlock>();
    Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Size));
    Text->SetColorAndOpacity(FSlateColor(Color));
    Text->SetShadowColorAndOpacity(FLinearColor::Black);
    Text->SetShadowOffset(FVector2D(1,2));
    Text->SetJustification(ETextJustify::Center);
    Text->SetWrapTextAt(Width);
    Box->AddChildToVerticalBox(Text)->SetPadding(FMargin(0,4));
    return Text;
  };
  ResultsText = Label(Body, 17, Ivory, 640);
  BattleResultText = Label(Body, 39, Gold, 640);
  auto *Sides = WidgetTree->ConstructWidget<UHorizontalBox>();
  Body->AddChildToVerticalBox(Sides)->SetPadding(FMargin(0,14));
  auto Side = [&](UTextBlock *&Role, UTextBlock *&Commander, UTextBlock *&Faction,
                  UTextBlock *&Losses) {
    auto *Panel = WidgetTree->ConstructWidget<UBorder>();
    Panel->SetPadding(FMargin(14,16));
    Panel->SetBrushColor(FLinearColor(.008f,.006f,.005f,.78f));
    Sides->AddChildToHorizontalBox(Panel)->SetPadding(FMargin(5,0));
    auto *WidthBox = WidgetTree->ConstructWidget<USizeBox>();
    WidthBox->SetWidthOverride(282);
    Panel->SetContent(WidthBox);
    auto *Lines = WidgetTree->ConstructWidget<UVerticalBox>();
    WidthBox->SetContent(Lines);
    Role = Label(Lines, 14, Gold, 280);
    Commander = Label(Lines, 21, Ivory, 280);
    Faction = Label(Lines, 16, Ivory, 280);
    Losses = Label(Lines, 17, FLinearColor(1.f,.72f,.59f), 280);
  };
  Side(LeftRole, PlayersName, PlayersFaction, Casualties);
  Side(RightRole, EnemyPlayersName, EnemyPlayersFaction, EnemyCasualties);
  Aftermath = Label(Body, 17, Ivory, 630);
  CloseButton = WidgetTree->ConstructWidget<UButton>();
  CloseButton->SetBackgroundColor(FLinearColor(.35f,.15f,.045f));
  auto *ButtonSlot = Body->AddChildToVerticalBox(CloseButton);
  ButtonSlot->SetHorizontalAlignment(HAlign_Center);
  ButtonSlot->SetPadding(FMargin(0,16,0,0));
  auto *ButtonBox = WidgetTree->ConstructWidget<UVerticalBox>();
  CloseButton->SetContent(ButtonBox);
  auto *Title = Label(ButtonBox, 18, Ivory, 400);
  Title->SetText(NSLOCTEXT("BattleReport","Continue","Continue"));
  CastChecked<UVerticalBoxSlot>(Title->Slot)->SetPadding(FMargin(54,10));
  bBuiltReport = true;
}

void UBattleResultWidget::SetBattleOutcome(bool bPlayerWon, bool bPlayerLost,
                                           int32 AttackerCasualties,
                                           int32 DefenderCasualties,
                                           const FLinearColor &PlayerColor,
                                           const FText &PlayerName,
                                           const FText &PlayerFaction,
                                           const FText &EnemyPlayerName,
                                           const FText &EnemyFaction,
                                           bool bPlayerWasAttacker) {
  EnsureLayout();

  if (!bBuiltReport) return;
  ResultsText->SetText(NSLOCTEXT("BattleReport","Heading","BATTLE REPORT"));
  BattleResultText->SetText(bPlayerWon ? NSLOCTEXT("BattleReport","Won","Victory") :
      bPlayerLost ? NSLOCTEXT("BattleReport","Lost","Defeat") :
                    NSLOCTEXT("BattleReport","Draw","Draw"));
  BattleResultText->SetColorAndOpacity(FSlateColor(bPlayerLost ?
      FLinearColor(1.f,.43f,.31f) : FLinearColor(1.f,.76f,.35f)));
  PlayersName->SetText(PlayerName);
  EnemyPlayersName->SetText(EnemyPlayerName);
  PlayersFaction->SetText(PlayerFaction);
  EnemyPlayersFaction->SetText(EnemyFaction);
  LeftRole->SetText(FText::FromString(bPlayerWasAttacker ? TEXT("ATTACKER") : TEXT("DEFENDER")));
  RightRole->SetText(FText::FromString(bPlayerWasAttacker ? TEXT("DEFENDER") : TEXT("ATTACKER")));
  const auto LossText = [](int32 Count) {
    return FText::Format(NSLOCTEXT("BattleReport","Losses","Casualties   {0}"), FText::AsNumber(Count));
  };
  Casualties->SetText(LossText(bPlayerWasAttacker ? AttackerCasualties : DefenderCasualties));
  EnemyCasualties->SetText(LossText(bPlayerWasAttacker ? DefenderCasualties : AttackerCasualties));
  Aftermath->SetVisibility(ESlateVisibility::Collapsed);

  if (bPlayerWon) {
    if (VictorySound) {
      UGameplayStatics::PlaySound2D(this, VictorySound);
    }
  } else if (bPlayerLost) {
    if (DefeatSound) {
      UGameplayStatics::PlaySound2D(this, DefeatSound);
    }
  }
}

void UBattleResultWidget::SetCampaignSummary(const FText &Territory, const FText &Disposition,
    int32 AttackerCommitted, int32 DefenderCommitted, bool bLocalAttacker, bool bObserver) {
  if (!bBuiltReport) return;
  if (!Territory.IsEmpty()) ResultsText->SetText(Territory);
  if (bObserver) BattleResultText->SetText(NSLOCTEXT("BattleReport","Complete","Battle concluded"));
  Aftermath->SetText(Disposition);
  Aftermath->SetVisibility(ESlateVisibility::HitTestInvisible);
  const auto Role = [](bool bAttack, int32 Count, bool bYou) {
    const FString Side = bAttack ? TEXT("Attacker") : TEXT("Defender");
    return FText::FromString(FString::Printf(TEXT("%s%s   /   %d committed"), *Side,
        bYou ? TEXT(" (You)") : TEXT(""), Count));
  };
  LeftRole->SetText(Role(bLocalAttacker, bLocalAttacker ? AttackerCommitted : DefenderCommitted, !bObserver));
  RightRole->SetText(Role(!bLocalAttacker, bLocalAttacker ? DefenderCommitted : AttackerCommitted, false));
}

FReply UBattleResultWidget::NativeOnKeyDown(const FGeometry &Geometry, const FKeyEvent &Event) {
  if (Event.GetKey() == EKeys::Enter || Event.GetKey() == EKeys::Escape ||
      Event.GetKey() == EKeys::Gamepad_FaceButton_Bottom) {
    if (!Event.IsRepeat()) HandleCloseClicked();
    return FReply::Handled();
  }
  return Super::NativeOnKeyDown(Geometry, Event);
}

void UBattleResultWidget::HandleCloseClicked() {
  if (bClosed) return;
  bClosed = true;
  OnBattleResultClosed.Broadcast();
  if (IsInViewport()) RemoveFromParent();
}
