#include "UI/PrepareForBattleWidget.h"
#include "Skald_PlayerController.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Internationalization/Text.h"
#include "Math/UnrealMathUtility.h"
#include "Styling/SlateColor.h"
#include "Types/SlateEnums.h"
#include "Types/SlateStructs.h"
#include "Blueprint/WidgetTree.h"
#include "TimerManager.h"

void UPrepareForBattleWidget::NativeOnInitialized() {
  Super::NativeOnInitialized();

  if (WidgetTree && !IsDesignTime()) BuildBriefing();

  if (PrepareForBattleButton &&
      !PrepareForBattleButton->OnClicked.IsAlreadyBound(
          this, &UPrepareForBattleWidget::HandlePrepareButtonClicked)) {
    PrepareForBattleButton->OnClicked.AddDynamic(
        this, &UPrepareForBattleWidget::HandlePrepareButtonClicked);
  }

  if (RetreatButton &&
      !RetreatButton->OnClicked.IsAlreadyBound(
          this, &UPrepareForBattleWidget::HandleRetreatButtonClicked)) {
    RetreatButton->OnClicked.AddDynamic(
        this, &UPrepareForBattleWidget::HandleRetreatButtonClicked);
  }

  RefreshTextWidgets();
}

void UPrepareForBattleWidget::SynchronizeProperties() {
  Super::SynchronizeProperties();
  RefreshTextWidgets();
}

void UPrepareForBattleWidget::NativeDestruct() {
  ClearRetreatStatus();
  if (RetreatButton) {
    RetreatButton->OnClicked.RemoveAll(this);
  }
  if (PrepareForBattleButton) {
    PrepareForBattleButton->OnClicked.RemoveAll(this);
  }
  Super::NativeDestruct();
}

void UPrepareForBattleWidget::SetupBattleDetails(
    const FText &InAttackingPlayerName, const FText &InAttackingTerritoryName,
    UTexture2D *InAttackingFactionIcon, const FText &InDefendingPlayerName,
    const FText &InDefendingTerritoryName, UTexture2D *InDefendingFactionIcon,
    int32 InAttackingUnits, int32 InDefendingUnits) {

  AttackingPlayerNameText = InAttackingPlayerName;
  AttackingTerritoryNameText = InAttackingTerritoryName;
  DefendingPlayerNameText = InDefendingPlayerName;
  DefendingTerritoryNameText = InDefendingTerritoryName;
  AttackingFactionTexture = InAttackingFactionIcon;
  DefendingFactionTexture = InDefendingFactionIcon;
  AttackingUnits = FMath::Max(0, InAttackingUnits);
  DefendingUnits = FMath::Max(0, InDefendingUnits);
  RefreshTextWidgets();
}

void UPrepareForBattleWidget::HandlePrepareButtonClicked() {
  if (RoutesShown.IsValidIndex(RouteIndex))
    if (auto* OwnerPC=Cast<ASkaldPlayerController>(GetOwningPlayer()))
      OwnerPC->ServerChooseRefuge(DefendedSite,RoutesShown[RouteIndex].Site);
  OnPrepareButtonClicked.Broadcast();
}

void UPrepareForBattleWidget::HandleRetreatButtonClicked() {
  OnRetreatButtonClicked.Broadcast();
}

void UPrepareForBattleWidget::SetFactionColors(FLinearColor InAttackerColor,
                                               FLinearColor InDefenderColor) {
  AttackerFactionColor = InAttackerColor;
  DefenderFactionColor = InDefenderColor;
  ApplyFactionColors();
}

void UPrepareForBattleWidget::RefreshTextWidgets() {
  if (AttackingPlayerName) {
    AttackingPlayerName->SetText(AttackingPlayerNameText);
  }
  if (AttackingTerritoryName) {
    AttackingTerritoryName->SetText(AttackingTerritoryNameText);
  }
  if (DefendingPlayerName) {
    DefendingPlayerName->SetText(DefendingPlayerNameText);
  }
  if (DefendingTerritoryName) {
    DefendingTerritoryName->SetText(DefendingTerritoryNameText);
  }

  auto BuildUnitsDisplayText = [](const FText &Label, int32 UnitCount) {
    const FText SanitisedLabel = Label.IsEmptyOrWhitespace()
                                     ? FText::FromString(TEXT("Units"))
                                     : Label;
    FFormatOrderedArguments OrderedArgs;
    OrderedArgs.Add(SanitisedLabel);
    OrderedArgs.Add(FText::AsNumber(UnitCount));
    static const FText FormatText = FText::FromString(TEXT("{0}: {1}"));
    return FText::Format(FormatText, OrderedArgs);
  };

  if (AttackingUnitsText) {
    AttackingUnitsText->SetText(
        BuildUnitsDisplayText(AttackingUnitsLabelText, AttackingUnits));
  }

  if (DefendingUnitsText) {
    DefendingUnitsText->SetText(
        BuildUnitsDisplayText(DefendingUnitsLabelText, DefendingUnits));
  }

  auto ApplyFactionEmblem = [](UImage *ImageWidget,
                               const TWeakObjectPtr<UTexture2D> &Texture) {
    if (!ImageWidget) {
      return;
    }

    if (Texture.IsValid()) {
      FSlateBrush Brush;
      Brush.SetResourceObject(Texture.Get());
      Brush.ImageSize = FVector2D(64,64);
      ImageWidget->SetBrush(Brush);
      ImageWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
    } else {
      ImageWidget->SetBrush(FSlateBrush());
      ImageWidget->SetVisibility(ESlateVisibility::Collapsed);
    }
  };

  ApplyFactionEmblem(AttackingFactionEmblem, AttackingFactionTexture);
  ApplyFactionEmblem(DefendingFactionEmblem, DefendingFactionTexture);

  ApplyFactionColors();
}

void UPrepareForBattleWidget::ShowRetreatStatus(const FText &StatusMessage,
                                                float DisplayDuration) {
  if (RetreatStatusText) {
    RetreatStatusText->SetText(StatusMessage);
    const bool bHasMessage = !StatusMessage.IsEmptyOrWhitespace();
    RetreatStatusText->SetVisibility(bHasMessage ? ESlateVisibility::Visible
                                                 : ESlateVisibility::Collapsed);
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(RetreatStatusTimerHandle);
    if (DisplayDuration > 0.f) {
      World->GetTimerManager().SetTimer(
          RetreatStatusTimerHandle, this,
          &UPrepareForBattleWidget::ClearRetreatStatus, DisplayDuration, false);
    }
  }
}

void UPrepareForBattleWidget::SetRetreatButtonVisibility(
    ESlateVisibility NewVisibility) {
  if (RetreatButton) {
    RetreatButton->SetVisibility(NewVisibility);
    const bool bVisible = NewVisibility == ESlateVisibility::Visible ||
                          NewVisibility == ESlateVisibility::HitTestInvisible ||
                          NewVisibility == ESlateVisibility::SelfHitTestInvisible;
    RetreatButton->SetIsEnabled(bVisible);
  }
}

void UPrepareForBattleWidget::ClearRetreatStatus() {
  if (RetreatStatusText) {
    RetreatStatusText->SetText(FText::GetEmpty());
    RetreatStatusText->SetVisibility(ESlateVisibility::Collapsed);
  }
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(RetreatStatusTimerHandle);
  }
}

void UPrepareForBattleWidget::ApplyFactionColors() {
  if (LeftAccent.IsValid()) LeftAccent->SetBrushColor(AttackerFactionColor);
  if (RightAccent.IsValid()) RightAccent->SetBrushColor(DefenderFactionColor);
}

void UPrepareForBattleWidget::SetBriefing(bool bAttack, bool bDefend,
    const FText &LeftFaction, const FText &RightFaction) {
  if (!Instructions.IsValid()) return;
  LeftRole->SetText(FText::FromString(bAttack ? TEXT("ATTACKER   /   YOU") : TEXT("ATTACKER")));
  RightRole->SetText(FText::FromString(bDefend ? TEXT("DEFENDER   /   YOU") : TEXT("DEFENDER")));
  LeftArmy->SetText(LeftFaction);
  RightArmy->SetText(RightFaction);
  Instructions->SetText(FText::FromString(bDefend ? TEXT("Defend your territory or choose a retreat destination.") :
      bAttack ? TEXT("Confirm when your army is ready to attack.") : TEXT("Waiting for the commanders to prepare.")));
}

void UPrepareForBattleWidget::SetRoutes(int32 Site,const TArray<FSkaldExitRoute>& Routes) {
  if (!RouteButton) return;
  const int32 Previous = DefendedSite==Site && RoutesShown.IsValidIndex(RouteIndex)
    ? RoutesShown[RouteIndex].Site : 0;
  DefendedSite=Site;
  RoutesShown=Routes;
  RouteButton->SetVisibility(Routes.IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::Visible);
  RouteButton->SetIsEnabled(true);
  RouteIndex=FMath::Max(0,Routes.IndexOfByPredicate([Previous](const FSkaldExitRoute& R){
    return R.Site==Previous;
  })) - 1;
  CycleRoute();
}

void UPrepareForBattleWidget::CycleRoute() {
  if (RoutesShown.IsEmpty()) return;
  RouteIndex=(RouteIndex+1)%RoutesShown.Num();
  const auto& Route=RoutesShown[RouteIndex];
  RouteLabel->SetText(FText::FromString(FString::Printf(TEXT("Exit: %s (%d pts)%s"),
    *Route.Name,Route.Capacity,RoutesShown.Num()>1?TEXT("  >"):TEXT(""))));
}

void UPrepareForBattleWidget::MarkReady() {
  if (RouteButton) RouteButton->SetIsEnabled(false);
  if (Instructions.IsValid()) Instructions->SetText(
      NSLOCTEXT("SkaldBrief","Ready","You are ready. Waiting for battle to begin."));
}

void UPrepareForBattleWidget::BuildBriefing() {
  // Construct before the main HUD assigns participant permissions and binds events.
  auto *Veil = WidgetTree->ConstructWidget<UBorder>();
  WidgetTree->RootWidget = Veil;
  Veil->SetBrushColor(FLinearColor(.005f,.004f,.003f,.46f));
  Veil->SetPadding(FMargin(24));
  auto *Scale = WidgetTree->ConstructWidget<UScaleBox>();
  Veil->SetContent(Scale);
  Scale->SetStretch(EStretch::ScaleToFit);
  Scale->SetStretchDirection(EStretchDirection::DownOnly);
  auto *Frame = WidgetTree->ConstructWidget<UBorder>();
  auto *Cell = CastChecked<UScaleBoxSlot>(Scale->AddChild(Frame));
  Cell->SetHorizontalAlignment(HAlign_Center);
  Cell->SetVerticalAlignment(VAlign_Center);
  Frame->SetPadding(FMargin(44,32));
  if (auto *Art = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir() / TEXT("SkaldHUD/Frame.jpg"))) {
    FSlateBrush Brush;
    Brush.SetResourceObject(Art);
    Brush.DrawAs = ESlateBrushDrawType::Box;
    Brush.Margin = FMargin(.15f);
    Brush.ImageSize = FVector2D(244,244);
    Frame->SetBrush(Brush);
  } else Frame->SetBrushColor(FLinearColor(.023f,.016f,.01f));

  auto *Body = WidgetTree->ConstructWidget<UVerticalBox>();
  Frame->SetContent(Body);
  const FLinearColor Gold(1,.72f,.31f), Ivory(1,.94f,.82f);
  auto Line = [&](UVerticalBox *Column, const TCHAR *Value, int32 Size, FLinearColor Ink) {
    auto *Label = WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Value));
    Label->SetColorAndOpacity(FSlateColor(Ink));
    Label->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",Size));
    Label->SetJustification(ETextJustify::Center);
    Label->SetWrapTextAt(Column == Body ? 686 : 292);
    Label->SetVisibility(ESlateVisibility::HitTestInvisible);
    Column->AddChildToVerticalBox(Label)->SetPadding(FMargin(0,4));
    return Label;
  };
  Line(Body,TEXT("Prepare for battle"),30,Gold);
  auto *Sides = WidgetTree->ConstructWidget<UHorizontalBox>();
  Body->AddChildToVerticalBox(Sides)->SetPadding(FMargin(0,14));
  auto Card = [&](bool bAttack) {
    auto *Tile = WidgetTree->ConstructWidget<UBorder>();
    Tile->SetBrushColor(bAttack ? FLinearColor(.087f,.019f,.009f,.95f)
                               : FLinearColor(.012f,.035f,.066f,.95f));
    Tile->SetPadding(FMargin(18,14));
    Sides->AddChildToHorizontalBox(Tile)->SetPadding(FMargin(6,0));
    auto *Width = WidgetTree->ConstructWidget<USizeBox>();
    Width->SetWidthOverride(300);
    Tile->SetContent(Width);
    auto *Stack = WidgetTree->ConstructWidget<UVerticalBox>();
    Width->SetContent(Stack);
    (bAttack ? LeftRole : RightRole) = Line(Stack,bAttack ? TEXT("ATTACKER") : TEXT("DEFENDER"),15,Gold);
    auto *Accent = WidgetTree->ConstructWidget<UBorder>();
    Accent->SetPadding(FMargin(0));
    auto *Rule = WidgetTree->ConstructWidget<USizeBox>();
    Rule->SetHeightOverride(3);
    Rule->SetContent(Accent);
    Stack->AddChildToVerticalBox(Rule)->SetPadding(FMargin(0,5,0,9));
    (bAttack ? LeftAccent : RightAccent) = Accent;
    auto *Icon = WidgetTree->ConstructWidget<UImage>();
    Stack->AddChildToVerticalBox(Icon)->SetHorizontalAlignment(HAlign_Center);
    (bAttack ? AttackingFactionEmblem : DefendingFactionEmblem) = Icon;
    (bAttack ? AttackingPlayerName : DefendingPlayerName) = Line(Stack,TEXT(""),20,Ivory);
    (bAttack ? LeftArmy : RightArmy) = Line(Stack,TEXT(""),15,Gold);
    Line(Stack,bAttack ? TEXT("Marching from") : TEXT("Defending"),13,FLinearColor(.78f,.74f,.67f));
    (bAttack ? AttackingTerritoryName : DefendingTerritoryName) = Line(Stack,TEXT(""),19,Ivory);
    (bAttack ? AttackingUnitsText : DefendingUnitsText) = Line(Stack,TEXT(""),18,Gold);
  };
  Card(true);
  Card(false);
  Instructions = Line(Body,TEXT(""),16,Ivory);
  RetreatStatusText = Line(Body,TEXT(""),16,Gold);
  RetreatStatusText->SetVisibility(ESlateVisibility::Collapsed);
  RouteButton=WidgetTree->ConstructWidget<UButton>();
  RouteButton->SetBackgroundColor(FLinearColor(.12f,.08f,.035f));
  RouteButton->SetToolTipText(FText::FromString(TEXT("Choose the in-battle exit before Ready. Fighters must reach an edge and spend one action. Retreat evacuates before battle.")));
  RouteButton->OnClicked.AddDynamic(this,&UPrepareForBattleWidget::CycleRoute);
  Body->AddChildToVerticalBox(RouteButton)->SetPadding(FMargin(14,6));
  auto* RouteBody=WidgetTree->ConstructWidget<UVerticalBox>();
  RouteButton->SetContent(RouteBody);
  RouteLabel=Line(RouteBody,TEXT(""),16,Gold);
  RouteButton->SetVisibility(ESlateVisibility::Collapsed);
  auto *Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
  Body->AddChildToVerticalBox(Actions)->SetHorizontalAlignment(HAlign_Center);
  auto Action = [&](UButton *&Button, const TCHAR *Caption, FLinearColor Tint) {
    if (!Button) Button = WidgetTree->ConstructWidget<UButton>();
    Button->RemoveFromParent();
    Button->SetRenderTransform(FWidgetTransform());
    Button->SetStyle(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"));
    Button->SetBackgroundColor(Tint);
    Button->SetColorAndOpacity(FLinearColor::White);
    auto *Box = WidgetTree->ConstructWidget<UVerticalBox>();
    Button->SetContent(Box);
    auto *Label = Line(Box,Caption,18,Ivory);
    CastChecked<UVerticalBoxSlot>(Label->Slot)->SetPadding(FMargin(38,12));
    Actions->AddChildToHorizontalBox(Button)->SetPadding(FMargin(8,14,8,0));
  };
  Action(RetreatButton,TEXT("Retreat"),FLinearColor(.16f,.11f,.07f));
  RetreatButton->SetVisibility(ESlateVisibility::Collapsed);
  Action(PrepareForBattleButton,TEXT("Ready for battle"),FLinearColor(.48f,.10f,.035f));
}
