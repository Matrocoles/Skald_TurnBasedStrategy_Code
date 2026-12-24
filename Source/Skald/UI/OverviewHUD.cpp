#include "UI/SkaldMainHUDWidget.h"
#include "FourArmies.h"
#include "UI/FocusedDice.h"
#include "FateCatalogue.h"
#include "FighterDataLibrary.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "Skald_PlayerCharacter.h"
#include "PrintedAtlas.h"
#include "Maritime.h"
#include "CampaignEngineeringText.h"
#include "ArtifactCatalogue.h"
#include "Skald_PlayerController.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#include "Skald_PlayerState.h"
#include "Territory.h"
#include "Styling/CoreStyle.h"
#include "WorldMap.h"

void USkaldMapTokenButton::Inspect() {
  auto *PC = Cast<ASkaldPlayerController>(Viewer.Get());
  if (PC && Holding.IsValid()) PC->AcceptMapClick(Holding.Get());
}

namespace SkaldOverview {
// Route categories come from the printed graph. Never infer board links from
// marker distance or add the delayed crossing to immediate adjacency.
static FString Connections(const ATerritory *Site) {
  using namespace SkaldTotalWar;
  const int32 Here = SkaldPrint::Index(TCHAR_TO_UTF8(*Site->TerritoryName));
  if (Here < 0) return {};
  TArray<FString> Groups[4];
  for (const auto &Edge : Links) {
    if (Edge.A != Here && Edge.B != Here) continue;
    const auto &Other = Cards[Edge.A == Here ? Edge.B : Edge.A];
    Groups[int32(Edge.Kind)].Add(UTF8_TO_TCHAR(Other.Name));
  }
  const TCHAR *Types[] = {TEXT("Land"), TEXT("Bridge"), TEXT("Sea"), TEXT("Ocean (2 turns)")};
  TArray<FString> Lines;
  for (int32 I=0; I<4; ++I)
    if (Groups[I].Num()) Lines.Add(FString(Types[I]) + TEXT("   /   ") + FString::Join(Groups[I], TEXT(", ")));
  const int32 Boats = SkaldSea::Boats(Site);
  if (Boats > 0) Lines.Add(FString::Printf(TEXT("Boats   %d    /    Capacity   %lld"), Boats, 20LL*Boats));
  return FString::Join(Lines, TEXT("\n"));
}
}

namespace SkaldCouncil {
constexpr int AutoDeploy = -20, Chart = -21, West = -22, East = -23, Less = -24, More = -25;
constexpr int FullLoad = -26, Sail = -27, Scuttle = -28, Sink = -29, Five = -30;
constexpr int Browse = -10, Search = -11, Keep = -12, Surrender = -13, Cycle = -14, SelectBase = 100;
constexpr int Open = -2, Close = -3, Previous = -4, Next = -5, Confirm = -6, Reset = -7;
}

namespace SkaldOverview {
const FLinearColor Gold(1.f, .72f, .32f);
const FLinearColor Ivory(1.f, .94f, .82f);
const FLinearColor Gain(.46f, 1.f, .67f);
const FLinearColor Loss(1.f, .49f, .36f);
constexpr auto Passive = ESlateVisibility::HitTestInvisible;
constexpr auto ChildrenOnly = ESlateVisibility::SelfHitTestInvisible;
constexpr auto Hidden = ESlateVisibility::Collapsed;

void Style(UTextBlock *Line, int32 Size, FLinearColor Ink, float Width) {
  auto Font = FCoreStyle::GetDefaultFontStyle(Size >= 15 ? "Bold" : "Regular", Size);
  Font.OutlineSettings.OutlineSize = 1;
  Line->SetFont(Font);
  Line->SetColorAndOpacity(FSlateColor(Ink));
  Line->SetShadowColorAndOpacity(FLinearColor::Black);
  Line->SetShadowOffset(FVector2D(1, 1));
  Line->SetAutoWrapText(Width > 0.f);
  Line->SetWrapTextAt(Width);
  Line->SetJustification(ETextJustify::Center);
}

UTextBlock *LineFor(UWidgetTree *Tree, UVerticalBox *Box, const FString &Value,
                    int32 Size, FLinearColor Color, float Width) {
  auto *Line = Tree->ConstructWidget<UTextBlock>();
  Style(Line, Size, Color, Width);
  Line->SetText(FText::FromString(Value));
  Line->SetVisibility(Passive);
  Box->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, 2.f));
  return Line;
}

// Limit each group to its own fraction of the viewport. Small windows scale
// the entire group, including its hit targets, without stretching the artwork.
UScaleBox *Dock(UWidgetTree *Tree, UCanvasPanel *Layer, UWidget *Content,
                float Left, float Right, float Top, float Bottom,
                EHorizontalAlignment Horizontal, EVerticalAlignment Vertical) {
  auto *Scale = Tree->ConstructWidget<UScaleBox>();
  Scale->SetStretch(EStretch::ScaleToFit);
  Scale->SetStretchDirection(EStretchDirection::DownOnly);
  Scale->SetVisibility(ChildrenOnly);
  auto *Inside = CastChecked<UScaleBoxSlot>(Scale->AddChild(Content));
  Inside->SetHorizontalAlignment(Horizontal);
  Inside->SetVerticalAlignment(Vertical);
  auto *Place = Layer->AddChildToCanvas(Scale);
  Place->SetAnchors(FAnchors(Left, Top, Right, Bottom));
  Place->SetOffsets(FMargin(10.f));
  Place->SetZOrder(3);
  return Scale;
}
}

void USkaldMainHUDWidget::BuildOverviewLayout() {
  using namespace SkaldOverview;
  if (OverviewLayer || !WidgetTree || !PlayerListBox || !PhaseText) return;
  auto *Canvas = Cast<UCanvasPanel>(GetRootWidget());
  auto *Stack = Cast<UOverlay>(GetRootWidget());
  if (!Canvas && !Stack) return;

  // Only retire static edge artwork associated with the old side panels.
  // Preserve the dice board, dialogs, custom buttons and their bindings.
  if (Canvas) {
    for (int32 I = 0; I < Canvas->GetChildrenCount(); ++I) {
      auto *Image = Cast<UImage>(Canvas->GetChildAt(I));
      if (!Image || Image == InitiativeDiceBoardImage || Image == InitiativeDiceImage ||
          Image == TerritoryPanelpng || !Image->IsVisible()) continue;
      auto *Layout = CastChecked<UCanvasPanelSlot>(Image->Slot);
      const auto Anchors = Layout->GetAnchors();
      const auto Size = Layout->GetSize();
      const auto Position = Layout->GetPosition();
      if (Anchors.Minimum.X == Anchors.Maximum.X && Size.X >= 180 && Size.Y >= 90 &&
          (Anchors.Minimum.X >= .9f || (Anchors.Minimum.X <= .1f &&
           (Position.X < 120 || Position.X > 950)))) {
        Image->SetVisibility(Hidden);
      }
    }
  }
  PlayerListBox->ClearChildren();
  PlayerListBox->SetVisibility(Hidden);
  if (SelectionPromptText && SelectionPrompt) SelectionPrompt->SetVisibility(Hidden);
  PhaseText->SetVisibility(Hidden);
  if (TurnText) TurnText->SetVisibility(Hidden);
  // The existing MainHUD Blueprint has a separate static "Turn #:" caption.
  // Its value is now included in the native phase banner.
  if (auto *LegacyTurnCaption = Cast<UTextBlock>(WidgetTree->FindWidget(FName(TEXT("TextBlock_3"))))) {
    if (LegacyTurnCaption->GetText().ToString() == TEXT("Turn #:")) {
      LegacyTurnCaption->SetVisibility(Hidden);
    }
  }
  OverviewLayer = WidgetTree->ConstructWidget<UCanvasPanel>();
  OverviewLayer->SetVisibility(ChildrenOnly);
  if (Canvas) {
    auto *RootPlacement = Canvas->AddChildToCanvas(OverviewLayer);
    RootPlacement->SetAnchors(FAnchors(0, 0, 1, 1));
    RootPlacement->SetOffsets(FMargin(0));
    RootPlacement->SetZOrder(1);
  } else {
    auto *RootPlacement = Stack->AddChildToOverlay(OverviewLayer);
    RootPlacement->SetHorizontalAlignment(HAlign_Fill);
    RootPlacement->SetVerticalAlignment(VAlign_Fill);
  }

  OverviewTexture = FImageUtils::ImportFileAsTexture2D(
      FPaths::ProjectContentDir() / TEXT("SkaldHUD/Frame.jpg"));
  auto Panel = [this](float Width, UVerticalBox *&Lines) {
    auto *Frame = WidgetTree->ConstructWidget<UBorder>();
    Frame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Frame->SetPadding(FMargin(21, 14));
    if (OverviewTexture) {
      FSlateBrush Brush;
      Brush.SetResourceObject(OverviewTexture);
      Brush.DrawAs = ESlateBrushDrawType::Box;
      Brush.ImageSize = FVector2D(144, 144);
      Brush.Margin = FMargin(.15f);
      Frame->SetBrush(Brush);
    } else {
      Frame->SetBrushColor(FLinearColor(.024f, .014f, .009f, .98f));
    }
    auto *Box = WidgetTree->ConstructWidget<USizeBox>();
    Box->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Box->SetWidthOverride(Width);
    Frame->SetContent(Box);
    Lines = WidgetTree->ConstructWidget<UVerticalBox>();
    Lines->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Box->SetContent(Lines);
    return Frame;
  };
  auto Transfer = [](UVerticalBox *Box, UTextBlock *Text, int32 Points, FLinearColor Ink, float Width) {
    if (!Text) return;
    Text->RemoveFromParent();
    SkaldOverview::Style(Text, Points, Ink, Width);
    Box->AddChildToVerticalBox(Text)->SetPadding(FMargin(0, 2));
  };

  UVerticalBox *Side = nullptr;
  auto *Roster = Panel(256, Side);
  OrderHeading = LineFor(WidgetTree, Side, TEXT("PLAYERS"), 15, Gold, 248);
  OrderRows = WidgetTree->ConstructWidget<UVerticalBox>();
  Side->AddChild(OrderRows);
  Transfer(Side, ResourcesText, 17, Gold, 248);
  Transfer(Side, DeployableUnitsText, 16, Gain, 248);
  Dock(WidgetTree, OverviewLayer, Roster, 0, .235f, 0, .78f, HAlign_Left, VAlign_Top)->SetVisibility(Passive);

  UVerticalBox *Top = nullptr;
  auto *Banner = Panel(580, Top);
  PhaseHeading = LineFor(WidgetTree, Top, TEXT("Preparing the map"), 20, Gold, 572);
  Transfer(Top, EndingTurnText, 16, Ivory, 572);
  StatusLine = LineFor(WidgetTree, Top, TEXT(""), 16, Ivory, 572);
  StatusLine->SetVisibility(Hidden);
  Dock(WidgetTree, OverviewLayer, Banner, .235f, .735f, 0, .23f, HAlign_Center, VAlign_Top)->SetVisibility(Passive);

  auto *LogPanel = Panel(282, EventRows);
  EventFrame = Dock(WidgetTree, OverviewLayer, LogPanel, .735f, 1, .56f, .90f, HAlign_Right, VAlign_Bottom);
  EventFrame->SetVisibility(Hidden);

  UVerticalBox *Bottom = nullptr;
  auto *Tray = Panel(680, Bottom);
  Transfer(Bottom, GetSelectionPromptTextBlock(), 16, Ivory, 672);
  auto *Commands = WidgetTree->ConstructWidget<UHorizontalBox>();
  Commands->SetVisibility(ChildrenOnly);
  Bottom->AddChildToVerticalBox(Commands)->SetHorizontalAlignment(HAlign_Center);
  for (UButton *Button : {DeployButton, AttackButton, MoveButton, EndPhaseButton, EndTurnButton}) {
    if (!Button) continue;
    Button->RemoveFromParent();
    Button->SetBackgroundColor(Button == EndTurnButton ? FLinearColor(.42f,.12f,.055f) :
                                                       FLinearColor(.23f,.15f,.075f));
    if (auto *Text = Cast<UTextBlock>(Button->GetContent())) {
      Style(Text, 16, Ivory, 146);
    }
    Button->SetRenderTransform(FWidgetTransform());
    if (auto *Inner = Button->GetContent()) {
      if (auto *Cell = Cast<UButtonSlot>(Inner->Slot)) {
        Cell->SetPadding(FMargin(14.f, 10.f));
        Cell->SetHorizontalAlignment(HAlign_Center);
        Cell->SetVerticalAlignment(VAlign_Center);
      }
    }
    Commands->AddChildToHorizontalBox(Button)->SetPadding(FMargin(4.f, 3.f));
  }
  auto *Toggle = WidgetTree->ConstructWidget<USkaldCouncilButton>();
  Toggle->Host = this;
  Toggle->Command = SkaldCouncil::Open;
  Toggle->OnClicked.AddDynamic(Toggle, &USkaldCouncilButton::ChooseOrder);
  auto *Caption = WidgetTree->ConstructWidget<UTextBlock>();
  Style(Caption, 16, Gold, 0);
  Caption->SetText(FText::FromString(TEXT("War Council")));
  Toggle->SetContent(Caption);
  Toggle->SetBackgroundColor(FLinearColor(.23f,.15f,.075f));
  Commands->AddChildToHorizontalBox(Toggle)->SetPadding(FMargin(4,3));
  CouncilToggle = Toggle;
  CouncilToggle->SetVisibility(Hidden);
  auto AddOrder = [&](int32 Code, const TCHAR *Title, const TCHAR *Hint) {
    auto *Order = WidgetTree->ConstructWidget<USkaldCouncilButton>();
    Order->Host = this;
    Order->Command = Code;
    Order->OnClicked.AddDynamic(Order, &USkaldCouncilButton::ChooseOrder);
    auto *Label = WidgetTree->ConstructWidget<UTextBlock>();
    Style(Label, 16, Gold, 0);
    Label->SetText(FText::FromString(Title));
    Order->SetContent(Label);
    CastChecked<UButtonSlot>(Label->Slot)->SetPadding(FMargin(14,10));
    Order->SetToolTipText(FText::FromString(Hint));
    Order->SetBackgroundColor(FLinearColor(.075f,.19f,.19f));
    Commands->AddChildToHorizontalBox(Order)->SetPadding(FMargin(4,3));
    Order->SetVisibility(Hidden);
    return Order;
  };
  AutoToggle = AddOrder(SkaldCouncil::AutoDeploy, TEXT("Auto Deploy"),
      TEXT("Place all remaining points for this deployment, including later opening batches. Existing troops stay put."));
  VoyageToggle = AddOrder(SkaldCouncil::Chart, TEXT("Voyages"), TEXT("Chart a crossing and inspect boat capacity."));
  CouncilLayer = WidgetTree->ConstructWidget<UCanvasPanel>();
  auto *North = WidgetTree->ConstructWidget<USkaldCouncilButton>();
  North->Host = this;
  North->Command = -19;
  North->OnClicked.AddDynamic(North, &USkaldCouncilButton::ChooseOrder);
  North->SetBackgroundColor(FLinearColor(.10f,.067f,.037f));
  auto *Compass = WidgetTree->ConstructWidget<UTextBlock>();
  Style(Compass, 16, Gold, 0);
  Compass->SetText(FText::FromString(TEXT("North Up")));
  CastChecked<UButtonSlot>(North->AddChild(Compass))->SetPadding(FMargin(19,10));
  Dock(WidgetTree,OverviewLayer,North,0,.18f,.83f,1,HAlign_Left,VAlign_Bottom);
  NorthToggle = North;
  NorthToggle->SetVisibility(Hidden);
  auto* Seal = WidgetTree->ConstructWidget<USkaldCouncilButton>();
  Seal->Host=this;
  Seal->Command=-101;
  Seal->OnClicked.AddDynamic(Seal,&USkaldCouncilButton::ChooseOrder);
  Seal->SetBackgroundColor(FLinearColor(.11f,.05f,.023f));
  FateCaption=WidgetTree->ConstructWidget<UTextBlock>();
  Style(FateCaption,15,Gold,252);
  auto* SealRow=WidgetTree->ConstructWidget<UHorizontalBox>();
  CastChecked<UButtonSlot>(Seal->AddChild(SealRow))->SetPadding(FMargin(9,7));
  FateIcon=WidgetTree->ConstructWidget<UImage>();
  FateIcon->SetVisibility(Hidden);
  SealRow->AddChildToHorizontalBox(FateIcon)->SetVerticalAlignment(VAlign_Center);
  auto* CaptionSlot=SealRow->AddChildToHorizontalBox(FateCaption);
  CaptionSlot->SetVerticalAlignment(VAlign_Center);
  CaptionSlot->SetPadding(FMargin(10,0,3,0));
  Dock(WidgetTree,OverviewLayer,Seal,.748f,1,.76f,1,HAlign_Right,VAlign_Bottom);
  FateToggle=Seal;
  FateToggle->SetVisibility(Hidden);
  auto* CardFrame=Panel(364,FateRows);
  auto* CompanyButton=WidgetTree->ConstructWidget<USkaldCouncilButton>();
  CompanyButton->Host=this;
  CompanyButton->Command=-110;
  CompanyButton->OnClicked.AddDynamic(CompanyButton,&USkaldCouncilButton::ChooseOrder);
  CompanyButton->SetBackgroundColor(FLinearColor(.14f,.066f,.026f));
  auto* Muster=WidgetTree->ConstructWidget<UTextBlock>();
  Style(Muster,16,Gold,230);
  Muster->SetText(FText::FromString(TEXT("Warbands")));
  CastChecked<UButtonSlot>(CompanyButton->AddChild(Muster))->SetPadding(FMargin(14,9));
  Dock(WidgetTree,OverviewLayer,CompanyButton,.75f,1,.36f,.54f,HAlign_Right,VAlign_Bottom);
  CompanyToggle=CompanyButton;
  CompanyToggle->SetVisibility(Hidden);
  auto* HallButton=WidgetTree->ConstructWidget<USkaldCouncilButton>();
  HallButton->Host=this;
  HallButton->Command=-117;
  HallButton->OnClicked.AddDynamic(HallButton,&USkaldCouncilButton::ChooseOrder);
  HallButton->SetBackgroundColor(FLinearColor(.14f,.066f,.026f));
  auto* HallLabel=WidgetTree->ConstructWidget<UTextBlock>();
  Style(HallLabel,16,Gold,230);
  HallLabel->SetText(FText::FromString(TEXT("Hall of Legends")));
  CastChecked<UButtonSlot>(HallButton->AddChild(HallLabel))->SetPadding(FMargin(14,9));
  Dock(WidgetTree,OverviewLayer,HallButton,.75f,1,.25f,.46f,HAlign_Right,VAlign_Bottom);
  HallToggle=HallButton;
  HallToggle->SetVisibility(Hidden);
  DispatchLayer=WidgetTree->ConstructWidget<UCanvasPanel>();
  auto* Ledger=OverviewLayer->AddChildToCanvas(DispatchLayer);
  Ledger->SetAnchors(FAnchors(0,0,1,1));
  Ledger->SetOffsets(FMargin(0));
  Ledger->SetZOrder(110);
  auto* Scrim=WidgetTree->ConstructWidget<UButton>();
  Scrim->SetBackgroundColor(FLinearColor(0,0,0,.53f));
  auto* ShadeSlot=DispatchLayer->AddChildToCanvas(Scrim);
  ShadeSlot->SetAnchors(FAnchors(0,0,1,1));
  ShadeSlot->SetOffsets(FMargin(0));
  Dock(WidgetTree,DispatchLayer,Panel(520,DispatchRows),.06f,.94f,.04f,.96f,HAlign_Center,VAlign_Center);
  DispatchLayer->SetVisibility(Hidden);
  const FString RelicPath=FPaths::ProjectContentDir()/TEXT("SkaldHUD/SkaldRelics.png");
  if (FPaths::FileExists(RelicPath)) RelicAtlas=FImageUtils::ImportFileAsTexture2D(RelicPath);
  CompanyLayer=WidgetTree->ConstructWidget<UCanvasPanel>();
  auto* Surface=OverviewLayer->AddChildToCanvas(CompanyLayer);
  Surface->SetAnchors(FAnchors(0,0,1,1));
  Surface->SetOffsets(FMargin(0));
  Surface->SetZOrder(60);
  auto* Curtain=WidgetTree->ConstructWidget<UButton>();
  Curtain->SetBackgroundColor(FLinearColor(0,0,0,.54f));
  auto* Screen=CompanyLayer->AddChildToCanvas(Curtain);
  Screen->SetAnchors(FAnchors(0,0,1,1));
  Screen->SetOffsets(FMargin(0));
  auto* RollFrame=Panel(505,CompanyRows);
  Dock(WidgetTree,CompanyLayer,RollFrame,.06f,.94f,.04f,.96f,HAlign_Center,VAlign_Center);
  CompanyLayer->SetVisibility(Hidden);
  FatePanel=Dock(WidgetTree,OverviewLayer,CardFrame,.24f,.74f,.075f,.79f,HAlign_Center,VAlign_Center);
  UWidgetLayoutLibrary::SlotAsCanvasSlot(FatePanel)->SetZOrder(25);
  FatePanel->SetVisibility(Hidden);
  const FString AtlasPath=FPaths::ProjectContentDir() / TEXT("SkaldHUD/FateAtlas.png");
  if (FPaths::FileExists(AtlasPath)) {
    auto* Atlas = FImageUtils::ImportFileAsTexture2D(AtlasPath);
    if (Atlas && Atlas->GetSizeX() == SkaldFate::AtlasWidth && Atlas->GetSizeY() == SkaldFate::AtlasHeight) {
      FateArtwork = Atlas;
    } else {
      UE_LOG(LogTemp, Warning, TEXT("[Fate] Artwork unavailable or invalid dimensions; using text chronicle"));
    }
  }
  auto *Full = OverviewLayer->AddChildToCanvas(CouncilLayer);
  Full->SetAnchors(FAnchors(0,0,1,1));
  Full->SetOffsets(FMargin(0));
  Full->SetZOrder(50);
  auto *Veil = WidgetTree->ConstructWidget<UButton>();
  Veil->SetBackgroundColor(FLinearColor(0,0,0,.62f));
  auto *Shade = CouncilLayer->AddChildToCanvas(Veil);
  Shade->SetAnchors(FAnchors(0,0,1,1));
  Shade->SetOffsets(FMargin(0));
  auto *Council = Panel(748, CouncilRows);
  Dock(WidgetTree, CouncilLayer, Council, .03f, .97f, .025f, .975f, HAlign_Center, VAlign_Center);
  CouncilLayer->SetVisibility(Hidden);
  ActionFrame = Dock(WidgetTree, OverviewLayer, Tray, .20f, .735f, .79f, 1, HAlign_Center, VAlign_Bottom);
  EnsureOverviewCard();
  if (OverviewCard) {
    OverviewCard->RemoveFromParent();
    OverviewCard->SetVisibility(Hidden);
    Dock(WidgetTree, OverviewLayer, OverviewCard, .735f, 1, 0, .56f, HAlign_Right, VAlign_Top);
  }
}

void USkaldMainHUDWidget::RefreshOverviewOrder() {
  using namespace SkaldOverview;
  if (!OrderRows) return;
  const int32 Active = GameState && GameState->ActivePlayerId != INDEX_NONE ?
      GameState->ActivePlayerId : CurrentPlayerID;
  const bool Ordered = GameState && GameState->OverviewTurnOrder.Num() > 0;
  TArray<int32> Ids;
  if (Ordered) Ids = GameState->OverviewTurnOrder;
  for (const auto &P : CachedPlayers) {
    if (!Ordered && !P.IsEliminated && P.PlayerID != INDEX_NONE) Ids.AddUnique(P.PlayerID);
  }
  Ids.RemoveAll([this](int32 Id) {
    const auto *P = FindPlayerDataById(Id);
    return !P || P->IsEliminated;
  });
  const auto *Current = FindPlayerDataById(Active);
  const FString Phase = StaticEnum<ETurnPhase>()->GetDisplayNameTextByValue(int64(CurrentPhase)).ToString();
  const FString Who = Current ? Current->PlayerName : FString(TEXT("Waiting for players"));
  const int32 DisplayTurn = GameState ? GameState->OverviewTurnNumber : TurnNumber;
  const auto *ActiveSeat = GameState ? GameState->GetCurrentPlayer() : nullptr;
  const FString Title = ActiveSeat && ActiveSeat->Campaign.Version == 1 && ActiveSeat->Campaign.Turn > 0
      ? FString::Printf(TEXT("Round %d    |    %s    |    %s"), ActiveSeat->Campaign.Turn, *Phase, *Who)
      : FString::Printf(TEXT("Turn %d    |    %s    |    %s"), DisplayTurn, *Phase, *Who);
  FString Key = FString::Printf(TEXT("%d/%d/%d/%d/"), Active, LocalPlayerID, Ordered, bAwaitingStrategicInitiative) + Title;
  for (int32 Id : Ids) {
    const auto *P = FindPlayerDataById(Id);
    Key += FString::Printf(TEXT("/%d/%d/%s"), Id, int32(P->Faction), *P->PlayerName);
  }
  if (Key == LastOrderKey) return;
  LastOrderKey = Key;
  PhaseHeading->SetText(FText::FromString(bAwaitingStrategicInitiative ? FString(TEXT("Rolling for initiative")) : Title));
  OrderHeading->SetText(FText::FromString(Ordered && !bAwaitingStrategicInitiative ? TEXT("TURN ORDER") : TEXT("PLAYERS")));
  OrderRows->ClearChildren();
  const int32 CurrentIndex = Ids.IndexOfByKey(Active);
  const int32 Next = Ordered && CurrentIndex != INDEX_NONE && Ids.Num() > 1 ?
      (CurrentIndex + 1) % Ids.Num() : INDEX_NONE;
  for (int32 I = 0; I < Ids.Num(); ++I) {
    const auto *P = FindPlayerDataById(Ids[I]);
    const bool Now = Ids[I] == Active && !bAwaitingStrategicInitiative;
    auto *Band = WidgetTree->ConstructWidget<UBorder>();
    Band->SetBrushColor(Now ? FLinearColor(.22f,.112f,.034f,.96f) : FLinearColor(.015f,.012f,.01f,.75f));
    Band->SetPadding(FMargin(7.f, 5.f));
    OrderRows->AddChildToVerticalBox(Band)->SetPadding(FMargin(0, 2));
    auto *Lines = WidgetTree->ConstructWidget<UVerticalBox>();
    Band->SetContent(Lines);
    const FString Name = P->PlayerName + (P->PlayerID == LocalPlayerID ? TEXT("  (You)") : TEXT(""));
    LineFor(WidgetTree, Lines, Name, 16, Ivory, 238);
    const FString Faction = SkaldArmies::Label(P->Faction, StaticEnum<ESkaldFaction>()->GetDisplayNameTextByValue(int64(P->Faction)).ToString());
    const FString State = Now ? TEXT("ACTIVE   /   ") : (I == Next && !bAwaitingStrategicInitiative ? TEXT("NEXT   /   ") : TEXT(""));
    LineFor(WidgetTree, Lines, State + Faction, 13, Now ? Gold : FLinearColor(.81f,.76f,.65f), 238);
  }
}

void USkaldMainHUDWidget::AddOverviewEvent(const FString &Message, FLinearColor Color) {
  if (!EventRows) return;
  while (EventRows->GetChildrenCount() >= 4) EventRows->RemoveChildAt(0);
  SkaldOverview::LineFor(WidgetTree, EventRows, Message, 15, Color, 274);
  ActivityRemaining = 7.f;
  EventFrame->SetVisibility(SkaldOverview::Passive);
}

void USkaldMainHUDWidget::ReportOverviewMove(const FString &FromName, const FString &ToName, int32 Units) {
  AddOverviewEvent(FString::Printf(TEXT("Moved %d   /   %s to %s"), Units, *FromName, *ToName), SkaldOverview::Gold);
}

void USkaldMainHUDWidget::InspectOverviewTerritory(ATerritory *Territory) {
  if (!IsValid(Territory) || bSelectingRetreatDestination) return;
  const FString Owner = IsValid(Territory->OwningPlayer) ?
      Territory->OwningPlayer->GetResolvedPlayerName(TEXT("OverviewCard")) : FString(TEXT("Neutral"));
  UpdateTerritoryInfo(Territory->TerritoryName, Owner, Territory->ArmyUnits);
  InspectedTerritory = Territory;
  if (auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer()); PC && PC->IsPrintedForeignDeploymentInspection(Territory) && DeployButton) {
    DeployButton->SetVisibility(ESlateVisibility::Collapsed);
    DeployButton->SetIsEnabled(false);
  }
}

void USkaldMainHUDWidget::ReleaseOverviewTags() {
  for (auto &Tag : MapTags) {
    if (auto *Terr = Tag.Territory.Get()) Terr->SetOverviewTagActive(false);
    if (auto *Plate = Tag.Plate.Get()) Plate->RemoveFromParent();
  }
  MapTags.Reset();
  OverviewMap.Reset();
  bOverviewBaseline = false;
}

void USkaldMainHUDWidget::TickOverview(const FVector2D &Viewport, float Seconds) {
  using namespace SkaldOverview;
  auto *PC = GetOwningPlayer();
  if (!PC || !GetWorld() || GetWorld()->bIsTearingDown) return;
  TickDispatch(Seconds);
  TickFate(Seconds);
  TickCompany(Seconds);
  if (ActivityRemaining > 0.f) {
    ActivityRemaining -= Seconds;
    if (ActivityRemaining <= 0.f) {
      EventRows->ClearChildren();
      EventFrame->SetVisibility(Hidden);
    }
  }
  const auto *Prompt = GetSelectionPromptTextBlock();
  const auto *CouncilSeat = PC->GetPlayerState<ASkaldPlayerState>();
  const bool Offering = CouncilSeat && CurrentPhase == ETurnPhase::Revolt && CouncilSeat->Campaign.bChoosingRelics;
  const bool CanOpen = CouncilSeat && CouncilSeat->Campaign.Version == 1 && !CouncilSeat->IsEliminated &&
      (CurrentPhase == ETurnPhase::EndActions || Offering) && CurrentPlayerID == CouncilSeat->GetStablePlayerId() &&
      !bSelectingRetreatDestination && !bAwaitingStrategicInitiative &&
      !(GameInstance && (GameInstance->bIsInBattleMap || GameInstance->IsTravelPending()));
  if (CanOpen && Offering && CouncilLayer && !CouncilLayer->IsVisible() && OverviewMap.IsValid())
    CouncilCommand(SkaldCouncil::Open);
  if (CouncilToggle) CouncilToggle->SetVisibility(CanOpen && !Offering ? ESlateVisibility::Visible : Hidden);
  const auto *Commander = Cast<ASkaldPlayerController>(PC);
  const bool CanOrder = CouncilSeat && Commander && Commander->IsMyTurn() && !bSelectingRetreatDestination &&
      !bAwaitingStrategicInitiative &&
      !(GameInstance && (GameInstance->bIsInBattleMap || GameInstance->IsTravelPending()));
  const bool CanAuto = CanOrder && !HasTroopDialog() && CouncilSeat->DeployableUnits > 0 &&
      ((CouncilSeat->bTabletopSetup && CurrentPhase == ETurnPhase::ArmyPlacement) ||
       (CouncilSeat->Campaign.Version == 1 && CurrentPhase == ETurnPhase::Reinforcement));
  const bool CanChart = CanOrder && (!HasTroopDialog() || bChartOpen) && CouncilSeat->Campaign.Version == 1 &&
      (CurrentPhase == ETurnPhase::EndActions || CurrentPhase == ETurnPhase::Attack);
  if (AutoToggle) AutoToggle->SetVisibility(CanAuto ? ESlateVisibility::Visible : Hidden);
  if (VoyageToggle) VoyageToggle->SetVisibility(CanChart && !HasTroopDialog() ? ESlateVisibility::Visible : Hidden);
  if (!(bChartOpen ? CanChart : CanOpen) && CouncilLayer && CouncilLayer->IsVisible()) CouncilCommand(SkaldCouncil::Close);
  const bool ShowTray = CanAuto || CanChart || (CanOpen && !Offering) || (Prompt && Prompt->IsVisible() && !Prompt->GetText().IsEmpty()) ||
      (AttackButton && AttackButton->IsVisible()) || (MoveButton && MoveButton->IsVisible()) ||
      (DeployButton && DeployButton->IsVisible()) || (EndPhaseButton && EndPhaseButton->IsVisible()) ||
      (EndTurnButton && EndTurnButton->IsVisible());
  ActionFrame->SetVisibility(ShowTray ? ChildrenOnly : Hidden);
  if (GameInstance && (GameInstance->bIsInBattleMap || GameInstance->IsTravelPending())) {
    if (MapTags.Num()) ReleaseOverviewTags();
    return;
  }
  OverviewPoll -= Seconds;
  const bool Poll = OverviewPoll <= 0.f;
  if (Poll) {
    if (InspectedTerritory.IsStale()) ClearTerritoryInfo();
    if (auto *Local = PC->GetPlayerState<ASkaldPlayerState>()) {
      if (Local->bTabletopSetup && CurrentPhase == ETurnPhase::ArmyPlacement) {
        if (EndPhaseButton) EndPhaseButton->SetVisibility(Hidden);
        if (EndTurnButton) EndTurnButton->SetVisibility(Hidden);
      }

    }
    OverviewPoll = .12f;
    RefreshOverviewOrder();
    if (ResourcesText) {
      if (auto *LocalState = PC->GetPlayerState<ASkaldPlayerState>()) {
        if (LocalState->Campaign.Version == 1) {
          const auto &Seat = LocalState->Campaign;
          const bool Actions = CurrentPhase == ETurnPhase::EndActions;
          const int32 Left = Seat.LeftFor();
          if (MoveButton && MoveButton->IsVisible() && IsFortificationPhase(CurrentPhase)) {
            MoveButton->SetIsEnabled(!Actions || Seat.LeftFor(SkaldFate::Order::Move)>0);
            if (auto *Caption = Cast<UTextBlock>(MoveButton->GetContent())) {
              const FString Name = Actions ? TEXT("Fortify") : TEXT("Move");
              if (Caption->GetText().ToString() != Name) Caption->SetText(FText::FromString(Name));
            }
          }
          const FString Label = Offering ? FString(TEXT("Capital offerings")) : CurrentPhase == ETurnPhase::Revolt ?
              (CurrentPlayerID == LocalState->GetStablePlayerId() ? FString(TEXT("Select a marked site")) : FString(TEXT("Revolt checks"))) :
              Actions && CurrentPlayerID == LocalState->GetStablePlayerId() ?
              FString::Printf(TEXT("Actions left   %d / %d"), Left, SkaldCampaign::BaseActions + int32(SkaldFate::Grants(Seat.Fate(), SkaldFate::Order::Any))) :
              LocalState->bTabletopSetup ? FString(TEXT("Total War")) :
              (Seat.Turn == 1 && CurrentPhase == ETurnPhase::Attack ?
                FString::Printf(TEXT("Targets   %d / 2"), Seat.AttackTargets.Num()) :
                FString::Printf(TEXT("Campaign turns   %d"), Seat.Turn));
          if (ResourcesText->GetText().ToString() != Label) ResourcesText->SetText(FText::FromString(Label));
        } else {
          const FString Amount = FString::Printf(TEXT("Resources: %d"), LocalState->Resources);
          if (ResourcesText->GetText().ToString() != Amount) UpdateResources(LocalState->Resources);
        }
      }
    }
    if (TurnText && TurnText->IsVisible()) TurnText->SetVisibility(Hidden);
    if (PhaseText->IsVisible()) PhaseText->SetVisibility(Hidden);
    if (!OverviewMap.IsValid()) {
      ReleaseOverviewTags();
      OverviewMap = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
    }
  }
  auto *Map = OverviewMap.Get();
  if (NorthToggle) {
    const bool HasPrint = Map && Map->IsWorldActive() && !bAwaitingStrategicInitiative &&
        Map->Territories.ContainsByPredicate([](const TObjectPtr<ATerritory>& T) {
          return IsValid(T.Get()) && T->bPrintedAnchor;
        });
    NorthToggle->SetVisibility(HasPrint && !HasTroopDialog() ? ESlateVisibility::Visible : Hidden);
  }
  if (!Map || !Map->IsWorldActive() || bAwaitingStrategicInitiative) {
    for (auto &Tag : MapTags) {
      if (Tag.Plate.IsValid()) Tag.Plate->SetVisibility(Hidden);
    }
    bOverviewBaseline = false;
    return;
  }

  if (Poll) {
    for (int32 I = MapTags.Num() - 1; I >= 0; --I) {
      auto &Tag = MapTags[I];
      if (Tag.Territory.IsValid() && Map->Territories.Contains(Tag.Territory.Get())) continue;
      if (Tag.Territory.IsValid()) Tag.Territory->SetOverviewTagActive(false);
      if (Tag.Plate.IsValid()) Tag.Plate->RemoveFromParent();
      MapTags.RemoveAtSwap(I);
    }
    for (ATerritory *Terr : Map->Territories) {
      if (!IsValid(Terr) || MapTags.ContainsByPredicate([Terr](const FMapTag &Tag) {
            return Tag.Territory.Get() == Terr;
          })) continue;
      auto *Plate = WidgetTree->ConstructWidget<UBorder>();
      Plate->SetPadding(FMargin(5, 2));
      Plate->SetVisibility(Hidden);
      auto *Caption = WidgetTree->ConstructWidget<UTextBlock>();
      Style(Caption, 12, Ivory, 0);
      auto *Token = WidgetTree->ConstructWidget<USkaldMapTokenButton>();
      Token->Viewer = PC;
      Token->Holding = Terr;
      Token->OnClicked.AddDynamic(Token, &USkaldMapTokenButton::Inspect);
      Token->SetCursor(EMouseCursor::Hand);
      FButtonStyle ButtonStyle;
      ButtonStyle.Normal.TintColor = FSlateColor(FLinearColor::Transparent);
      ButtonStyle.Hovered.TintColor = FSlateColor(FLinearColor(1.f,.75f,.32f,.25f));
      ButtonStyle.Pressed.TintColor = FSlateColor(FLinearColor(1.f,.75f,.32f,.45f));
      ButtonStyle.NormalPadding = ButtonStyle.PressedPadding = FMargin(0);
      Token->SetStyle(ButtonStyle);
      CastChecked<UButtonSlot>(Token->AddChild(Caption))->SetPadding(FMargin(0));
      Plate->SetContent(Token);
      auto *Placement = OverviewLayer->AddChildToCanvas(Plate);
      Placement->SetAlignment(FVector2D(.5, 1));
      Placement->SetAutoSize(true);
      auto &Tag = MapTags.AddDefaulted_GetRef();
      Tag.Territory = Terr;
      Tag.Plate = Plate;
      Tag.Token = Token;
      Tag.Caption = Caption;
      Tag.Units = Terr->ArmyUnits;
      Terr->SetOverviewTagActive(true);
    }
  }

  // Reserve space for selected territories first. On a dense map fall back
  // to the count alone before omitting a label that cannot fit.
  TArray<FBox2D, TInlineAllocator<64>> Occupied;
  for (int32 Pass = 0; Pass < 2; ++Pass) {
    for (auto &Tag : MapTags) {
      auto *Terr = Tag.Territory.Get();
      auto *Plate = Tag.Plate.Get();
      auto *Caption = Tag.Caption.Get();
      if (!Terr || !Plate || !Caption) continue;
      const bool Marked = Terr->Unrest.DueTurn > 0;
      if (Pass == 0 && Poll) Tag.bHighlighted = Terr->IsSelectionVisibleToLocalPlayer() ||
          (bChartOpen && (Terr->TerritoryID == CouncilSite || Terr->TerritoryID == CouncilDestination)) ||
          (Marked && CurrentPhase == ETurnPhase::Revolt);
      if (Tag.bHighlighted != (Pass == 0)) continue;
      const int32 Change = Terr->ArmyUnits - Tag.Units;
      const FString Prefix = Marked ? FString(TEXT("!  ")) :
          Terr->Unrest.bNeutral ? FString(TEXT("N  ")) : FString();
      const FString LabelName = Prefix + Terr->TerritoryName;
      const bool Printed = Terr->bPrintedAnchor;
      const bool Dirty = Change != 0 || Tag.Name != LabelName || Tag.bPrinted != Printed;
      if (Dirty) {
        Tag.bPrinted = Printed;
        Style(Caption, Printed ? 15 : 12, Ivory, 0);
        Plate->SetPadding(Printed ? FMargin(1) : FMargin(5,2));
        if (auto *Token = Tag.Token.Get()) {
          CastChecked<UButtonSlot>(Caption->Slot)->SetPadding(Printed ? FMargin(8,3) : FMargin(0));
          Token->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s   /   %d troops"), *Terr->TerritoryName, Terr->ArmyUnits)));
        }
      }
      const FVector Anchor = Terr->GetActorLocation() + FVector(0, 0, Printed ? 0 : 105);
      FVector2D Point = FVector2D::ZeroVector;
      const bool Visible = !Terr->IsHidden() &&
          UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Anchor, Point, true) &&
          Point.X >= 15 && Point.Y >= 24 && Point.X < Viewport.X - 15 && Point.Y <= Viewport.Y;
      if (Change && bOverviewBaseline) {
        const FLinearColor Tint = Change > 0 ? Gain : Loss;
        const FString Delta = FString::Printf(TEXT("%+d"), Change);
        AddOverviewEvent(FString::Printf(TEXT("%s   %s   /   %d total"), *Delta,
                                         *Terr->TerritoryName, Terr->ArmyUnits), Tint);
        if (Visible) ShowFloatingTextAtLocation(Anchor, FText::FromString(Delta), Tint, 1.25f, 1.8f);
      }
      if (Dirty || Poll) {
        Tag.Units = Terr->ArmyUnits;
        Tag.Name = LabelName;
        if (OverviewCard && OverviewCard->IsVisible() && !bSelectingRetreatDestination &&
            InspectedTerritory.Get() == Terr) {
          if (OverviewLinks) {
            OverviewLinks->SetVisibility(Printed ? Passive : Hidden);
            if (Printed) {
              const FText Routes = FText::FromString(Connections(Terr));
              if (!OverviewLinks->GetText().EqualTo(Routes)) OverviewLinks->SetText(Routes);
            }
          }
          const FString Owner = IsValid(Terr->OwningPlayer) ?
              Terr->OwningPlayer->GetResolvedPlayerName(TEXT("OverviewCard")) : FString(TEXT("Neutral"));
          FText Army = FText::Format(NSLOCTEXT("SkaldHUD", "OverviewArmy", "Troops   {0}"), FText::AsNumber(Tag.Units));
          if (Terr->bAtlasRules && CouncilSeat && !CouncilSeat->bTabletopSetup) {
            FString Detail = Terr->bIsCapital && !Terr->Unrest.bNeutral ?
                FString::Printf(TEXT("%d mobile   /   %d garrison"), Terr->MobilePoints(), Terr->GarrisonPoints()) :
                Army.ToString();
            const auto Stores = Terr->Equipment.Read();
            if (Stores.LadderToken() >= 0) Detail += TEXT("\nScaling ladders ready");
            if (Stores.Qty[SkaldWorks::Gate]) Detail += TEXT("\nReinforced gate");
            if (Terr->Relics.Held) {
              Detail += TEXT("\n") + SkaldRelics::TitleFor(Terr->Relics.Held);
              if (Terr->Relics.Held & (Terr->Relics.Held - 1)) Detail += TEXT("  + more");
            }
            Army = FText::FromString(Detail);
          }
          const FText OwnerLine = FText::Format(NSLOCTEXT("SkaldHUD", "OverviewOwner", "Owner   {0}"), FText::FromString(Owner));
          if (!OverviewArmy->GetText().EqualTo(Army)) OverviewArmy->SetText(Army);
          if (!OverviewOwner->GetText().EqualTo(OwnerLine)) OverviewOwner->SetText(OwnerLine);
        }
        FLinearColor Base = IsValid(Terr->OwningPlayer) && GameInstance ?
            GameInstance->GetFactionColor(Terr->OwningPlayer->Faction) : FLinearColor(.18f,.17f,.14f);
        Base = Base.GetClamped() * (Printed ? .22f : .16f);
        if (Printed) Caption->SetColorAndOpacity(FSlateColor(Terr->bIsCapital ? Gold : Ivory));
        Base.A = .93f;
        Plate->SetBrushColor(Marked ? FLinearColor(.50f,.08f,.025f,.99f) : Tag.bHighlighted ? FLinearColor(.38f,.17f,.025f,.99f) : Base);
        CastChecked<UCanvasPanelSlot>(Plate->Slot)->SetZOrder(Tag.bHighlighted ? 2 : 0);
      }
      if (!Visible) {
        Plate->SetVisibility(Hidden);
        continue;
      }
      auto Fits = [&Occupied, &Viewport](const FBox2D &Rect) {
        return Rect.Min.X >= 0 && Rect.Max.X <= Viewport.X &&
            !Occupied.ContainsByPredicate([&Rect](const FBox2D &Other) { return Other.Intersect(Rect); });
      };
      if (Printed) Point.Y += 13.f;
      const float Half = Printed ? 36.f + Tag.Name.Len()*6.f : 23.f + Tag.Name.Len() * 4.8f;
      FBox2D Rect(Point - FVector2D(Half, 26), Point + FVector2D(Half, 2));
      // The print already names each site. Reserve long labels for focus.
      const bool Detailed = Tag.bHighlighted || (!Printed && Fits(Rect));
      if (!Detailed) {
        const float Extent = Printed ? 12.f + 6.f*(Prefix.Len()+FString::FromInt(Tag.Units).Len()) : 18.f;
        Rect = FBox2D(Point - FVector2D(Extent, Printed ? 32 : 26), Point + FVector2D(Extent, 2));
        if (!Fits(Rect)) {
          Plate->SetVisibility(Hidden);
          continue;
        }
      }
      Occupied.Add(Rect);
      if (Dirty || Tag.bDetailed != Detailed || !Plate->IsVisible()) {
        const FString Value = Detailed ? FString::Printf(TEXT("%s   %d"), *Tag.Name, Tag.Units) : Prefix + FString::FromInt(Tag.Units);
        Caption->SetText(FText::FromString(Value));
        Tag.bDetailed = Detailed;
      }
      Plate->SetVisibility(Printed && !HasTroopDialog() ? ChildrenOnly : Passive);
      CastChecked<UCanvasPanelSlot>(Plate->Slot)->SetPosition(Point);
    }
  }
  bOverviewBaseline = GameState && GameState->ActivePlayerId != INDEX_NONE;
}

void USkaldCouncilButton::ChooseOrder() {
  if (Host.IsValid()) Host->CouncilCommand(Command);
}

bool USkaldMainHUDWidget::OfferCargo(int32 From, int32 To, int32 Troops) {
  const auto *Seat = GetOwningPlayer() ? GetOwningPlayer()->GetPlayerState<ASkaldPlayerState>() : nullptr;
  auto *Site = OverviewMap.IsValid() ? OverviewMap->GetTerritoryById(From) : nullptr;
  if (!CouncilLayer || CurrentPhase != ETurnPhase::EndActions || !Seat || Seat->Campaign.Version != 1 ||
      CurrentPlayerID != Seat->GetStablePlayerId() || !Site || Site->OwningPlayer != Seat || Troops <= 0) return false;
  const auto Available = SkaldWorks::Available(Site->Equipment.Read(), Seat->Campaign.EndActions, From);
  for (int I=0; I<SkaldWorks::FixedTrebuchet; ++I) {
    if (Available.Qty[I] <= 0 && !(Site->Relics.Held & ~SkaldRelics::Locked(Seat->Campaign.EndActions))) continue;
    RelicSelection = RelicIndex = 0;
    bReliquary = false;
    CouncilSite = From;
    CouncilDestination = To;
    CouncilPoints = Troops;
    Packed = {};
    DrawCouncil();
    return true;
  }
  return false;
}

void USkaldMainHUDWidget::CouncilCommand(int32 Command) {
  if (Command==-201) { CloseDispatch(); return; }
  if (Command==-202) { InspectHolding(InspectSite.Get(),true); return; }
  if (bDispatchModal) return;

  if (!CouncilLayer) return;
  auto *Controller = Cast<ASkaldPlayerController>(GetOwningPlayer());
  auto *Seat = Controller ? Controller->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (Command<=-117 && Command>=-119) {
    if (!Seat || Seat->Campaign.Version!=1 || Seat->Campaign.bPhysicians ||
        (Command!=-117 && !bHallOpen)) return;
    if (Command==-117) { bHallOpen=!bHallOpen; CompanyPage=0; }
    if (Command==-118) --CompanyPage;
    if (Command==-119) ++CompanyPage;
    bCompanyDirty=true;
    return;
  }
  if (Command<=-110 && Command>=-116) {
    if (!Seat || !Controller) return;
    const auto& Book=Seat->Campaign;
    if (Book.RecoveryId!=ShownCompany) return;
    if (Command==-110) bCompanyOpen=!bCompanyOpen;
    if (Command==-111) --CompanyPage;
    if (Command==-112) ++CompanyPage;
    if (Command==-113 && !Book.bPhysicians) { bCompanyReport=!bCompanyReport; CompanyPage=0; }
    if (Command==-114 && Book.bPhysicians)
      Controller->ServerWarbandOrder(ShownCompany,ShownMember,true,false);
    if (Command==-115 && Book.bPhysicians)
      Controller->ServerWarbandOrder(ShownCompany,FGuid(),true,false);
    if (Command==-116 && !Book.bPhysicians)
      Controller->ServerWarbandOrder(ShownCompany,ShownMember,false,!bShownHold);
    bCompanyDirty=true;
    return;
  }
  if (Command<=-101 && Command>=-105) {
    if (!Seat) return;
    const auto& Chronicle=Seat->Campaign;
    if (Command==-104 || Command==-105) {
      if (FateChoice && FateChoice==Chronicle.AmnestySite)
        Controller->ServerAmnesty(FateChoice,Chronicle.Turn,Command==-104);
    } else if (!Chronicle.AmnestySite) {
      if (Command==-101) {
        bFatePinned=!bFatePinned;
        FatePage=0;
        FateTimer=0.f;
      } else {
        bFatePinned=true;
        FatePage=FMath::Clamp(FatePage+(Command==-102 ? 1 : -1),0,FMath::Max(0,Chronicle.FateHistory.Num()-1));
      }
      FateShown=-1;
    }
    return;
  }
  if (Command == -19) {
    auto *Pawn = Controller ? Cast<ASkald_PlayerCharacter>(Controller->GetPawn()) : nullptr;
    if (!Pawn || !OverviewMap.IsValid() || HasTroopDialog()) return;
    // Infer printed north from three replicated markers. Eliminate the U
    // component so a non-square plane and arbitrary actor yaw both work.
    constexpr int A = SkaldPrint::Index("Howling Veil");
    constexpr int B = SkaldPrint::Index("Frayton");
    constexpr int C = SkaldPrint::Index("Killbrooke");
    ATerritory *Top = nullptr, *WestPort = nullptr, *EastPort = nullptr;
    for (ATerritory *T : OverviewMap->Territories) {
      if (!T || !T->bPrintedAnchor) continue;
      const int32 I = SkaldPrint::Index(TCHAR_TO_UTF8(*T->TerritoryName));
      if (I == A) Top = T;
      if (I == B) WestPort = T;
      if (I == C) EastPort = T;
    }
    if (Top && WestPort && EastPort) {
      constexpr double Alpha = (SkaldPrint::Pins[A].X-SkaldPrint::Pins[B].X) /
                               (SkaldPrint::Pins[C].X-SkaldPrint::Pins[B].X);
      Pawn->FacePrintedNorth(Top->GetActorLocation() -
          FMath::Lerp(WestPort->GetActorLocation(),EastPort->GetActorLocation(),Alpha));
    }
    return;
  }
  if (Command == SkaldCouncil::AutoDeploy && Seat && !HasTroopDialog()) {
    Controller->ServerAutoDeploy(Seat->Campaign.Turn, CurrentPhase == ETurnPhase::ArmyPlacement);
    return;
  }
  if (Command <= SkaldCouncil::Chart && Seat && OverviewMap.IsValid() &&
      (CurrentPhase == ETurnPhase::EndActions || CurrentPhase == ETurnPhase::Attack)) {
    using namespace SkaldCouncil;
    if (Command == Chart) {
      if (bSelectingForMove) CancelMoveSelection();
      bChartOpen = true;
      CouncilPoints = 0;
      SailingPoints = 1;
      CouncilSite = InspectedTerritory.IsValid() ? InspectedTerritory->TerritoryID : INDEX_NONE;
      CouncilDestination = INDEX_NONE;
    }
    if (!bChartOpen) return;
    TArray<FIntPoint> Routes;
    for (ATerritory *Origin : OverviewMap->Territories) {
      if (!Origin || Origin->OwningPlayer != Seat) continue;
      bool Coastal = false;
      for (ATerritory *End : OverviewMap->Territories) {
        if (SkaldSea::Between(Origin, End) == SkaldSea::Route::Inland) continue;
        Routes.Emplace(Origin->TerritoryID, End->TerritoryID);
        Coastal = true;
      }
      if (!Coastal && SkaldSea::Boats(Origin)) Routes.Emplace(Origin->TerritoryID, INDEX_NONE);
    }
    if (Routes.IsEmpty()) {
      AddOverviewEvent(TEXT("No coastal holdings or stationed boats."), SkaldOverview::Gold);
      CouncilCommand(Close);
      return;
    }
    int32 Index = Routes.IndexOfByPredicate([&](const FIntPoint& Link) {
      return Link.X == CouncilSite && (CouncilDestination == INDEX_NONE || Link.Y == CouncilDestination);
    });
    if (Index < 0) Index = 0;
    if (Command == East || Command == West) {
      Index = (Index + Routes.Num() + (Command == East ? 1 : -1)) % Routes.Num();
      SailingPoints = 1;
    }
    CouncilSite = Routes[Index].X;
    CouncilDestination = Routes[Index].Y;
    auto *From = OverviewMap->GetTerritoryById(CouncilSite);
    auto *To = CouncilDestination > 0 ? OverviewMap->GetTerritoryById(CouncilDestination) : nullptr;
    if (!From) { CouncilCommand(Close); return; }
    const int32 Available = Seat->Campaign.Fortifiable(CouncilSite, From->MobilePoints());
    const int32 Limit = FMath::Min(Available, FMath::Min(SkaldSea::Boats(From), MAX_int32/20)*20);
    if (Command == More || Command == Five || Command == Less)
      SailingPoints += Command == More ? 1 : (Command == Five ? 5 : -1);
    SailingPoints = FMath::Clamp(Command == FullLoad ? Limit : SailingPoints, 1, FMath::Max(1,Limit));
    if (Command == Sink && bConfirmScuttle) {
      Controller->ServerScuttle(CouncilSite, Seat->Campaign.Turn, SkaldSea::Boats(From));
      CouncilCommand(Close);
      return;
    }
    bConfirmScuttle = Command == Scuttle;
    if (Command == Sail && To && SailingPoints <= Limit) {
      const int32 A = CouncilSite, B = CouncilDestination, Amount = SailingPoints;
      CouncilCommand(Close);
      if (To->OwningPlayer != Seat) Controller->ServerHandleAttack(A,B,Amount,false);
      else if (!OfferCargo(A,B,Amount)) Controller->ServerHandleMove(A,B,Amount);
      return;
    }
    DrawCouncil();
    return;
  }
  const bool Offering = Seat && CurrentPhase == ETurnPhase::Revolt && Seat->Campaign.bChoosingRelics;
  if (Command == SkaldCouncil::Close || !Seat || (!Offering && CurrentPhase != ETurnPhase::EndActions) ||
      CurrentPlayerID != Seat->GetStablePlayerId() || !OverviewMap.IsValid()) {
    CouncilLayer->SetVisibility(ESlateVisibility::Collapsed);
    bChartOpen = bConfirmScuttle = false;
    CouncilOrder = CouncilSite = CouncilDestination = INDEX_NONE;
    bReliquary = false;
    RelicSelection = RelicIndex = 0;
    CouncilPoints = 0;
    Packed = {};
    return;
  }
  if (Command == SkaldCouncil::Browse) {
    bReliquary = !bReliquary;
    CouncilOrder = INDEX_NONE;
  } else if (Command == SkaldCouncil::Search && bReliquary && !Offering) {
    Controller->ServerSearchArtifact(CouncilSite, Seat->Campaign.Turn, Seat->Campaign.EndActions.Num());
    CouncilCommand(SkaldCouncil::Close);
    return;
  } else if (Offering && (Command == SkaldCouncil::Keep || Command == SkaldCouncil::Surrender)) {
    Controller->ServerOfferArtifacts(Seat->Campaign.Turn, Command == SkaldCouncil::Keep ? 0 : RelicSelection);
    return;
  } else if (Command >= SkaldCouncil::SelectBase && Command < SkaldCouncil::SelectBase + 10) {
    RelicSelection ^= SkaldRelics::Bit(Command - SkaldCouncil::SelectBase);
  } else if (Command == SkaldCouncil::Cycle) {
    RelicIndex = (RelicIndex + 1) % 10;
  } else if (Command == SkaldCouncil::Open || Command == SkaldCouncil::Next || Command == SkaldCouncil::Previous) {
    if (Command == SkaldCouncil::Open) {
      if (bSelectingForMove) CancelMoveSelection();
      auto *Selected = InspectedTerritory.Get();
      CouncilSite = Selected ? Selected->TerritoryID : INDEX_NONE;
      bReliquary = !Offering && Selected && Selected->OwningPlayer == Seat && !Selected->bIsCapital;
      RelicSelection = 0;
      CouncilPoints = 0;
    }
    TArray<int32> Sites;
    for (const ATerritory *Site : OverviewMap->Territories) {
      if (Site && Site->OwningPlayer == Seat &&
          (Offering || bReliquary || Site->bIsCapital || Site->TerritoryID == CouncilSite || !Site->Equipment.Read().Fits(0)))
        Sites.Add(Site->TerritoryID);
    }
    if (Sites.IsEmpty()) {
      if (Offering) return;
      bReliquary = true;
      for (const ATerritory* Site : OverviewMap->Territories)
        if (Site && Site->OwningPlayer == Seat) Sites.Add(Site->TerritoryID);
      if (Sites.IsEmpty()) return;
    }
    Sites.Sort();
    int32 Index = Sites.IndexOfByKey(CouncilSite);
    if (Index == INDEX_NONE) Index = 0;
    else if (Command != SkaldCouncil::Open)
      Index = (Index + Sites.Num() + (Command == SkaldCouncil::Next ? 1 : -1)) % Sites.Num();
    CouncilSite = Sites[Index];
    RelicIndex = 0;
    CouncilOrder = INDEX_NONE;
  } else if (Command == SkaldCouncil::Confirm) {
    if (CouncilPoints > 0) {
      FSkaldStores Cargo;
      Cargo.Artifacts = RelicSelection;
      Cargo.Write(Packed);
      Controller->ServerFortifyWithEquipment(CouncilSite, CouncilDestination, CouncilPoints, Cargo);
    } else if (CouncilOrder >= 0) {
      OnEngineeringRequested.Broadcast(CouncilSite, static_cast<uint8>(CouncilOrder));
    }
    CouncilCommand(SkaldCouncil::Close);
    return;
  } else if (Command == SkaldCouncil::Reset) {
    RelicSelection = 0;
    Packed = {};
  } else if (CouncilPoints > 0 && SkaldWorks::Mobile(Command)) {
    const auto *From = OverviewMap->GetTerritoryById(CouncilSite);
    if (!From) return;
    const auto Free = SkaldWorks::Available(From->Equipment.Read(), Seat->Campaign.EndActions, CouncilSite);
    int& Amount = Packed.Qty[Command];
    if (Amount >= Free.Qty[Command] || Amount >= CouncilPoints) Amount = 0;
    else {
      ++Amount;
      if (!Packed.Fits(CouncilPoints)) Amount = 0;
    }
  } else if (Command >= 0 && Command <= SkaldWorks::Mobilize) {
    CouncilOrder = Command;
  }
  DrawCouncil();
}

void USkaldMainHUDWidget::DrawCouncil() {
  using namespace SkaldOverview;
  const auto *Seat = GetOwningPlayer() ? GetOwningPlayer()->GetPlayerState<ASkaldPlayerState>() : nullptr;
  auto *Site = OverviewMap.IsValid() ? OverviewMap->GetTerritoryById(CouncilSite) : nullptr;
  const bool Loading = CouncilPoints > 0;
  auto *Destination = Loading && Site ? OverviewMap->GetTerritoryById(CouncilDestination) : nullptr;
  if (!Seat || !Site || Site->OwningPlayer != Seat || (Loading && !Destination)) {
    CouncilCommand(SkaldCouncil::Close);
    return;
  }
  CouncilRows->ClearChildren();
  CouncilLayer->SetVisibility(ChildrenOnly);
  auto Row = [&]() {
    auto *Box = WidgetTree->ConstructWidget<UHorizontalBox>();
    CouncilRows->AddChildToVerticalBox(Box)->SetHorizontalAlignment(HAlign_Center);
    return Box;
  };
  auto Choice = [&](UHorizontalBox *Box, int Command, const FString& Title, float Width,
                    bool Enabled, bool Selected = false) {
    auto *Cell = WidgetTree->ConstructWidget<USizeBox>();
    Cell->SetWidthOverride(Width);
    Box->AddChildToHorizontalBox(Cell)->SetPadding(FMargin(4,3));
    auto *Button = WidgetTree->ConstructWidget<USkaldCouncilButton>();
    Button->Host = this;
    Button->Command = Command;
    Button->OnClicked.AddDynamic(Button, &USkaldCouncilButton::ChooseOrder);
    Button->SetBackgroundColor(Selected ? FLinearColor(.52f,.23f,.055f) : FLinearColor(.14f,.095f,.06f));
    Button->SetIsEnabled(Enabled || (Selected && (Command == SkaldCouncil::FullLoad || Command == SkaldCouncil::Chart)));
    if (Selected && (Command == SkaldCouncil::Chart || Command == SkaldCouncil::FullLoad)) {
      Button->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    auto *Text = WidgetTree->ConstructWidget<UTextBlock>();
    Style(Text, 15, Selected ? Gold : Ivory, Width-20.f);
    Text->SetText(FText::FromString(Title));
    CastChecked<UButtonSlot>(Button->AddChild(Text))->SetPadding(FMargin(6,9));
    Cell->SetContent(Button);
  };
  const auto& History = Seat->Campaign.EndActions;
  const auto Stock = Site->Equipment.Read();
  const int32 Left = Seat->Campaign.LeftFor();
  auto Heading = [&](const FString& Label) { LineFor(WidgetTree, CouncilRows, Label, 20, Gold, 730); };
  auto Note = [&](const FString& Label) { LineFor(WidgetTree, CouncilRows, Label, 15, Ivory, 720); };
  if (bChartOpen) {
    using namespace SkaldCouncil;
    const auto *To = CouncilDestination > 0 ? OverviewMap->GetTerritoryById(CouncilDestination) : nullptr;
    const bool Ocean = SkaldSea::Between(Site, To) == SkaldSea::Route::Ocean;
    const bool Ally = To && To->OwningPlayer == Seat;
    const bool EndOrders = CurrentPhase == ETurnPhase::EndActions;
    const int32 Boats = SkaldSea::Boats(Site);
    const int32 Capacity = FMath::Min(Boats, MAX_int32/20)*20;
    const int32 Mobile = Seat->Campaign.Fortifiable(CouncilSite, Site->MobilePoints());
    const auto& Fleet = Seat->Campaign.Fleet;
    // Small gilt longship, drawn in logical pixels so it scales with the council.
    auto *Pennant = WidgetTree->ConstructWidget<UVerticalBox>();
    CouncilRows->AddChildToVerticalBox(Pennant)->SetHorizontalAlignment(HAlign_Center);
    auto Band = [&](float X, float Width, float Height, FLinearColor Tint) {
      auto *Stripe = WidgetTree->ConstructWidget<USizeBox>();
      Stripe->SetWidthOverride(Width);
      Stripe->SetHeightOverride(Height);
      auto *Paint = WidgetTree->ConstructWidget<UBorder>();
      Paint->SetPadding(FMargin(0));
      Paint->SetBrushColor(Tint);
      Stripe->SetContent(Paint);
      auto *Cell = Pennant->AddChildToVerticalBox(Stripe);
      Cell->SetHorizontalAlignment(HAlign_Left);
      Cell->SetPadding(FMargin(X,0,0,0));
    };
    Band(49,18,3,Gold);
    Band(49,3,3,Gold);
    for (int32 I=0; I<7; ++I) Band(47-I*3, 7+I*4, 3, I==5 ? Gold : Ivory);
    Band(49,3,4,Gold);
    Band(14,72,3,Gold);
    Band(21,58,4,FLinearColor(.59f,.27f,.07f));
    Band(28,44,2,Gold);
    Band(0,100,2,FLinearColor(.15f,.52f,.51f));
    Heading(Ocean ? TEXT("GREAT OCEAN    /    Two turns") : To ? TEXT("SEA PASSAGE    /    Immediate") : TEXT("INLAND STORES"));
    auto *Routes = Row();
    Choice(Routes, West, TEXT("Previous"), 124, true);
    Choice(Routes, Chart, To ? Site->TerritoryName + TEXT("   to   ") + To->TerritoryName : Site->TerritoryName, 428, true, true);
    Choice(Routes, East, TEXT("Next"), 124, true);
    Note(FString::Printf(TEXT("%d boats stationed     /     %d capacity     /     %d mobile troops"), Boats, Capacity, Mobile));
    if (Fleet.Points) {
      const auto *Landing = OverviewMap->GetTerritoryById(Fleet.To);
      if (Landing) Note(FString::Printf(TEXT("At sea    /    %d bound for %s    /    %d boats"),
          Fleet.Points, *Landing->TerritoryName, Fleet.Cargo.Read().Qty[SkaldWorks::Boat]));
    }
    if (bConfirmScuttle) {
      Note(TEXT("Permanently destroy one boat? No refund. No action spent."));
      Choice(Row(), Sink, TEXT("Destroy one boat"), 310, true, true);
    } else if (To) {
      Note(Ocean ? TEXT("Boats travel with the army. One D10 next turn costs 0 to 4 troops before landing.") :
          TEXT("Each boat ferries 20 points. Stationed boats stay here unless packed as baggage."));
      if (!Ally) Note(To->bIsCapital ? TEXT("Siege requires 20 points and ladders.") :
          Ocean ? TEXT("All local artifacts embark. The current owner defends on arrival.") :
                  TEXT("Hostile landing    /    Harbour battle"));
      auto *Amount = Row();
      Choice(Amount, Less, TEXT("-1"), 75, SailingPoints > 1);
      const int32 RequiredBoats = SkaldSea::Required(SailingPoints);
      Choice(Amount, FullLoad, FString::Printf(TEXT("%d point%s   /   %d boat%s"), SailingPoints,
          SailingPoints == 1 ? TEXT("") : TEXT("s"), RequiredBoats, RequiredBoats == 1 ? TEXT("") : TEXT("s")), 316, false, true);
      Choice(Amount, More, TEXT("+1"), 75, SailingPoints < FMath::Min(Mobile, Capacity));
      Choice(Amount, Five, TEXT("+5"), 75, SailingPoints < FMath::Min(Mobile, Capacity));
      Choice(Amount, FullLoad, TEXT("Max"), 95, Boats && Mobile);
      const bool Ready = Ally == EndOrders && (!Ally || Seat->Campaign.LeftFor(SkaldFate::Order::Move)>0) && (!Ocean || !Fleet.Points) &&
          SailingPoints <= FMath::Min(Mobile, Capacity) && (Ally || !To->bIsCapital || Stock.CanAssault(SailingPoints));
      if (!Boats) Note(TEXT("Build boats at a capital and escort them here with Fortification."));
      if (Ally != EndOrders) Note(Ally ? TEXT("Friendly transfers use an end action.") : TEXT("Hostile voyages depart during Attack."));
      Choice(Row(), Sail, Ally ? TEXT("Baggage (1 action)") : TEXT("Launch attack"), 390, Ready, Ready);
    }
    auto *Foot = Row();
    Choice(Foot, Close, TEXT("Close"), 180, true);
    if (Boats && EndOrders && !bConfirmScuttle) Choice(Foot, Scuttle, TEXT("Scuttle boat"), 205, true);
    return;
  }
  if (CurrentPhase == ETurnPhase::Revolt && Seat->Campaign.bChoosingRelics) {
    Heading(TEXT("RELIQUARY    /    Capital offerings"));
    Note(TEXT("Surrender selected artifacts permanently for troops at their capitals. Unselected items stay with you."));
    int32 Listed = 0;
    for (const ATerritory* Holding : OverviewMap->Territories) {
      if (!Holding || Holding->OwningPlayer != Seat || !Holding->bIsCapital) continue;
      const int32 Here = Holding->Relics.Held & Seat->Campaign.EligibleRelics;
      for (int I=0; I<10; ++I) {
        const int32 Flag = SkaldRelics::Bit(I);
        if (!(Here & Flag)) continue;
        Listed |= Flag;
        Choice(Row(), SkaldCouncil::SelectBase + I, FString::Printf(TEXT("%s%s    /    %s   +%d"),
            (RelicSelection & Flag) ? TEXT("Surrender   •   ") : TEXT(""), SkaldRelics::Catalogue[I].Title,
            *Holding->TerritoryName, SkaldRelics::Value(Flag, Seat->Campaign.Fate()==27)), 692, true, (RelicSelection & Flag) != 0);
      }
    }
    if (Listed != Seat->Campaign.EligibleRelics) {
      CouncilLayer->SetVisibility(Hidden); // Retry after the territory actors replicate.
      return;
    }
    auto* Options = Row();
    Choice(Options, SkaldCouncil::Keep, TEXT("Keep all"), 210, true);
    Choice(Options, SkaldCouncil::Surrender, FString::Printf(TEXT("Surrender selected   /   +%d troops"),
        SkaldRelics::Value(RelicSelection, Seat->Campaign.Fate()==27)), 436, RelicSelection != 0, true);
    return;
  }
  const int32 Locked = SkaldRelics::Locked(History);
  const int32 Inventory = Site->Relics.Held & (Loading ? ~Locked : SkaldRelics::All);
  auto ShowItem = [&]() {
    if (!Inventory) return;
    for (int I=0; I<10 && !(Inventory & SkaldRelics::Bit(RelicIndex)); ++I) RelicIndex = (RelicIndex+1)%10;
    const int32 Flag = SkaldRelics::Bit(RelicIndex);
    const auto& Item = SkaldRelics::Catalogue[RelicIndex];
    auto* ItemRow = Row();
    Choice(ItemRow, SkaldCouncil::Cycle, TEXT("Next artifact"), 178, (Inventory & ~Flag) != 0);
    const FString Label = FString::Printf(TEXT("%s    /    %s"), RelicIndex<3 ? TEXT("Major") : TEXT("Lesser"), Item.Title);
    if (Loading) {
      Choice(ItemRow, SkaldCouncil::SelectBase + RelicIndex,
          FString((RelicSelection & Flag) ? TEXT("Loaded   •   ") : TEXT("Load   •   ")) + Label,
          510, true, (RelicSelection & Flag) != 0);
      FString Manifest;
      for (int I=0; I<10; ++I)
        if (RelicSelection & SkaldRelics::Bit(I)) {
          if (!Manifest.IsEmpty()) Manifest += TEXT("   /   ");
          Manifest += SkaldRelics::Catalogue[I].Title;
        }
      if (!Manifest.IsEmpty()) Note(Manifest);
      return;
    }
    LineFor(WidgetTree, CouncilRows, Label, 17, RelicIndex<3 ? Gold : Gain, 720);
    Note(FString::Printf(TEXT("%s    /    +%d troops after a turn starts at a capital"),
        (Locked & Flag) ? TEXT("Travel locked this turn") : TEXT("Ready for transport"), SkaldRelics::Value(Flag, Seat->Campaign.Fate()==27)));
    Note(FString(TEXT("Active carrier    •    ")) + Item.Bonus);
    Note(Item.Ability);
  };
  if (bReliquary && !Loading) {
    Heading(TEXT("RELIQUARY    /    ") + Site->TerritoryName);
    auto* Tabs = Row();
    Choice(Tabs, SkaldCouncil::Previous, TEXT("Previous holding"), 214, true);
    Choice(Tabs, SkaldCouncil::Next, TEXT("Next holding"), 214, true);
    Choice(Tabs, SkaldCouncil::Browse, TEXT("Engineering"), 212, true);
    int32 Seen = 0;
    for (const ATerritory* T : OverviewMap->Territories)
      if (T) Seen |= T->Relics.Held | T->Relics.Retired;
    const int32 Searches = Site->bIsCapital ? 0 : 2-Site->Relics.Used();
    Note(FString::Printf(TEXT("%d troop point%s    /    %d action%s left    /    %d search%s left"),
        Site->ArmyUnits, Site->ArmyUnits == 1 ? TEXT("") : TEXT("s"), Left, Left == 1 ? TEXT("") : TEXT("s"),
        Searches, Searches == 1 ? TEXT("") : TEXT("es")));
    using Why = SkaldRelics::Reason;
    const auto Status = SkaldRelics::Check(History, CouncilSite, Site->ArmyUnits,
        Site->bIsCapital, Site->Relics.Used(), Seen, Seat->Campaign.LeftFor(SkaldFate::Order::Search));
    const TCHAR* Hint = Seat->Campaign.Fate()==22 ? TEXT("Discover on 3 or 4. Leave at least four points here.") : TEXT("Find an artifact on a 4. Leave at least four points here after searching.");
    switch (Status) {
      case Why::NoActions: Hint = TEXT("No searches left this turn."); break;
      case Why::Exhausted: Hint = TEXT("All ten artifacts have been discovered."); break;
      case Why::Capital: Hint = TEXT("Capitals accept offerings. Search outside the capital."); break;
      case Why::Spent: Hint = TEXT("Searches exhausted under current ownership."); break;
      case Why::Weak: Hint = TEXT("Searching requires at least five troop points."); break;
      case Why::Reinforced: Hint = TEXT("This holding had fewer than four points before fortification."); break;
      case Why::Ready: break;
    }
    Note(Hint);
    for (const auto& Order : History)
      if (Order.SearchDie && Order.TerritoryID == CouncilSite) Note(SkaldRelics::Recap(Order));
    ShowItem();
    auto* Commands = Row();
    Choice(Commands, SkaldCouncil::Close, TEXT("Back to map"), 220, true);
    Choice(Commands, SkaldCouncil::Search, TEXT("Search   /   1 action"), 360, Status == Why::Ready, true);
    return;
  }
  LineFor(WidgetTree, CouncilRows, Loading ? TEXT("FORTIFY   /   BAGGAGE") : TEXT("WAR COUNCIL"), 22, Gold, 730);
  LineFor(WidgetTree, CouncilRows, Loading ? Site->TerritoryName + TEXT("   to   ") + Destination->TerritoryName :
      FString::Printf(TEXT("%s    /    %d actions left"), *Site->TerritoryName, Left), 18, Ivory, 730);
  auto *Nav = Row();
  if (Loading) {
    int Used = 0;
    if (SkaldSea::Between(Site, Destination) == SkaldSea::Route::Ocean)
      Note(FString::Printf(TEXT("At least %d boats embark automatically. Reserve one escort each."), SkaldSea::Required(CouncilPoints)));
    ShowItem();
    for (int N : Packed.Qty) Used += N;
    LineFor(WidgetTree, CouncilRows, FString::Printf(TEXT("Equipment escorts   %d / %d    •    One mobile point per equipment token"), Used, CouncilPoints), 16, Gold, 730);
    if (Inventory) Note(TEXT("One moving troop point may carry multiple artifacts."));
    LineFor(WidgetTree, CouncilRows, TEXT("Click to add equipment. Click again at the limit to clear that type."), 14, Ivory, 730);
    const auto Free = SkaldWorks::Available(Stock, History, CouncilSite);
    UHorizontalBox *PairRow = nullptr;
    int32 Index = 0;
    for (int I=0; I<SkaldWorks::FixedTrebuchet; ++I) {
      if (!Free.Qty[I]) continue;
      if (Index++ % 2 == 0) PairRow = Row();
      Choice(PairRow, I, FString::Printf(TEXT("%s\n%d / %d"), SkaldWorks::Label(I), Packed.Qty[I], Free.Qty[I]),
          356, Used < CouncilPoints || Packed.Qty[I] > 0, Packed.Qty[I] > 0);
    }
    auto *Footer = Row();
    Choice(Footer, SkaldCouncil::Close, TEXT("Cancel"), 142, true);
    Choice(Footer, SkaldCouncil::Reset, TEXT("Clear cargo"), 172, Used > 0 || RelicSelection != 0);
    int32 Artifacts = 0;
    for (int32 I = 0; I < 10; ++I) if (RelicSelection & SkaldRelics::Bit(I)) ++Artifacts;
    Choice(Footer, SkaldCouncil::Confirm, FString::Printf(TEXT("Move %d point%s   /   %d equipment   /   %d artifact%s"),
        CouncilPoints, CouncilPoints == 1 ? TEXT("") : TEXT("s"), Used, Artifacts, Artifacts == 1 ? TEXT("") : TEXT("s")), 348, Seat->Campaign.LeftFor(SkaldFate::Order::Move)>0, true);
    return;
  }
  Choice(Nav, SkaldCouncil::Previous, TEXT("Previous holding"), 220, true);
  Choice(Nav, SkaldCouncil::Next, TEXT("Next holding"), 220, true);
  Choice(Nav, SkaldCouncil::Browse, TEXT("Reliquary"), 210, true);
  const bool CanBuild = SkaldCampaign::CanEngineer(History, CouncilSite, Site->bIsCapital, Seat->Campaign.LeftFor(SkaldFate::Order::Ladders));
  const FString Reason = !Site->bIsCapital ? TEXT("Storage only. Build at a capital.") :
      !Seat->Campaign.LeftFor(SkaldFate::Order::Ladders) ? TEXT("No construction actions left.") : !CanBuild ? TEXT("This capital has already built this turn.") :
      TEXT("One action per order. No troop cost. Numbers show current stock.");
  LineFor(WidgetTree, CouncilRows, Reason, 15, CanBuild ? Gain : Gold, 732);
  auto *Headers = Row();
  for (const TCHAR *Header : {TEXT("MOBILE EQUIPMENT"), TEXT("DEFENCES & CONVERSION")}) {
    auto *ColumnHeading = WidgetTree->ConstructWidget<UTextBlock>();
    Style(ColumnHeading, 15, Gold, 344);
    ColumnHeading->SetText(FText::FromString(Header));
    auto *Cell = WidgetTree->ConstructWidget<USizeBox>();
    Cell->SetWidthOverride(364);
    Cell->SetContent(ColumnHeading);
    Headers->AddChild(Cell);
  }
  const int32 Orders[] = {SkaldWorks::Ladders,SkaldWorks::FixedTrebuchet,SkaldWorks::Ram,SkaldWorks::Ballista,
      SkaldWorks::Tower,SkaldWorks::Gate,SkaldWorks::Trebuchet,SkaldWorks::Emplace,SkaldWorks::Boat,SkaldWorks::Mobilize};
  UHorizontalBox *OrderRow = nullptr;
  bool ValidOrder = false;
  for (int32 I=0; I<10; ++I) {
    const int32 Code = Orders[I];
    if (I%2 == 0) OrderRow = Row();
    auto Preview = Stock;
    const auto Issue = SkaldWorks::Construct(Preview, Code);
    FString Name = SkaldWorks::Label(Code);
    if (Code < SkaldWorks::Count) Name += FString::Printf(TEXT("\nStock %d"), Stock.Qty[Code]);
    if (Code >= SkaldWorks::FixedTrebuchet && Code < SkaldWorks::Count)
      Name += FString::Printf(TEXT(" / %d"), SkaldWorks::Limit(Code));
    if (Issue != SkaldWorks::Issue::Ok) Name += FString(TEXT("\n")) + SkaldWorks::Blocked(Issue);
    const bool Enabled = CanBuild && Seat->Campaign.LeftFor(Code==SkaldWorks::Ladders ? SkaldFate::Order::Ladders : SkaldFate::Order::Build)>0 && Issue == SkaldWorks::Issue::Ok;
    Choice(OrderRow, Code, Name, 356, Enabled, CouncilOrder == Code);
    if (CouncilOrder == Code && Enabled) ValidOrder = true;
  }
  if (ValidOrder) {
    const TCHAR *Tip = TEXT("This order takes effect immediately.");
    switch (CouncilOrder) {
      case SkaldWorks::Ladders: Tip = TEXT("One token with three ladders. A capital assault requires ladders and 20 points."); break;
      case SkaldWorks::Ram: Tip = TEXT("Up to two rams may accompany one assault."); break;
      case SkaldWorks::Trebuchet: Tip = TEXT("Up to three mobile trebuchets may accompany one assault."); break;
      case SkaldWorks::Boat: Tip = TEXT("Stores one boat for future naval transport. Capacity   20 troop points."); break;
      case SkaldWorks::Emplace: Tip = TEXT("Convert one mobile trebuchet into a permanent defence here."); break;
      case SkaldWorks::Mobilize: Tip = TEXT("Remove one defensive trebuchet and add it to your mobile equipment."); break;
      case SkaldWorks::FixedTrebuchet:
      case SkaldWorks::Gate:
      case SkaldWorks::Ballista: Tip = TEXT("This defence stays at the capital when control changes."); break;
      default: break;
    }
    LineFor(WidgetTree, CouncilRows, Tip, 14, Ivory, 730);
  }
  if (Stock.Qty[SkaldWorks::Pair] || Stock.Qty[SkaldWorks::Single])
    LineFor(WidgetTree, CouncilRows, FString::Printf(TEXT("Recovered sets   /   Two ladders × %d     Single × %d"),
        Stock.Qty[SkaldWorks::Pair], Stock.Qty[SkaldWorks::Single]), 14, Ivory, 730);
  auto *Footer = Row();
  Choice(Footer, SkaldCouncil::Close, TEXT("Close"), 162, true);
  Choice(Footer, SkaldCouncil::Confirm, ValidOrder ?
      FString::Printf(TEXT("Confirm   /   %s"), SkaldWorks::Label(CouncilOrder)) : FString(TEXT("Select an order")), 472, ValidOrder, true);
}

namespace SkaldOverview {
void RingFate(UObject* Context) {
  // Short plucked fifth. Stop the streaming source after its release tail.
  auto* Wave=NewObject<USoundWaveProcedural>();
  Wave->SetSampleRate(24000);
  Wave->NumChannels=1;
  Wave->Duration=.85f;
  TArray<int16> PCM;
  PCM.Reserve(20400);
  for (int32 I=0; I<20400; ++I) {
    const float T=float(I)/24000.f;
    const float A=FMath::Min(T*100.f,1.f)*FMath::Exp(-6.f*T);
    PCM.Add(int16(9400.f*A*(FMath::Sin(2.f*PI*392.f*T)+.6f*FMath::Sin(2.f*PI*587.f*T))));
  }
  Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()),PCM.Num()*sizeof(int16));
  if (auto* Sound=UGameplayStatics::SpawnSound2D(Context,Wave,.45f)) {
    Sound->FadeOut(.84f,0.f);
    UE_LOG(LogTemp, Display, TEXT("[Fate] Reveal audio component started"));
  }
}
}

void USkaldMainHUDWidget::TickFate(float Seconds) {
  using namespace SkaldOverview;
  if (!FatePanel || !FateToggle) return;
  const auto* Side=GetOwningPlayer()->GetPlayerState<ASkaldPlayerState>();
  if (!Side || Side->Campaign.Version!=1 || !Side->Campaign.Fate()) {
    FateToggle->SetVisibility(Hidden);
    FatePanel->SetVisibility(Hidden);
    FateSeen=0;
    FateShown=-1;
    bFatePinned=false;
    return;
  }
  const auto& Book=Side->Campaign;
  const bool Choice=Book.AmnestySite!=0;
  const bool Fresh=Book.FateRound!=FateSeen;
  if (Fresh || FateChoice!=Book.AmnestySite) {
    FateSeen=Book.FateRound;
    FateChoice=Book.AmnestySite;
    FatePage=0;
    FateTimer=Fresh ? 4.5f : 0.f;
    bFatePinned=false;
    FateShown=-1;
    if (Fresh) RingFate(this);
    const auto& Current=SkaldFate::Lookup(Book.Fate());
    auto* Tip=WidgetTree->ConstructWidget<UBorder>();
    Tip->SetBrushColor(FLinearColor(.035f,.019f,.012f,.99f));
    Tip->SetPadding(FMargin(18,12));
    auto* Description=WidgetTree->ConstructWidget<UVerticalBox>();
    Tip->SetContent(Description);
    LineFor(WidgetTree,Description,Current.Name,18,Gold,370);
    LineFor(WidgetTree,Description,Current.Rule,15,Ivory,370);
    if (Current.Reference) LineFor(WidgetTree,Description,TEXT("Tabletop reference only"),14,Gold,370);
    FateToggle->SetToolTip(Tip);
    if (FateArtwork) {
      FSlateBrush Thumb;
      Thumb.SetResourceObject(FateArtwork);
      Thumb.ImageSize=FVector2D(74,58);
      Thumb.SetUVRegion(SkaldFate::ArtworkUV(Book.Fate()));
      FateIcon->SetBrush(Thumb);
      FateIcon->SetVisibility(Passive);
    }
    FateCaption->SetText(FText::FromString(FString::Printf(TEXT("FATE   /   %d\n%s"),
        FateSeen,SkaldFate::Lookup(Book.Fate()).Name)));
  }
  const bool Blocked=!Choice && (HasTroopDialog() || (CouncilLayer && CouncilLayer->IsVisible()));
  FateToggle->SetVisibility(Blocked || Choice ? Hidden : ESlateVisibility::Visible);
  if (Blocked || (!Choice && !bFatePinned && FateTimer<=0)) {
    FatePanel->SetVisibility(Hidden);
    return;
  }
  const bool Interactive=Choice || bFatePinned;
  FatePanel->SetVisibility(Interactive ? ChildrenOnly : Passive);
  if (!Interactive) FateTimer-=Seconds;
  const float Reveal=Interactive ? 1.f : FMath::Clamp(FMath::Min(4.5f-FateTimer,FateTimer)*5.f,0.f,1.f);
  FatePanel->SetRenderOpacity(Reveal);
  FatePanel->SetRenderTranslation(FVector2D(0,(1.f-Reveal)*14.f));
  const int32 Index=Book.FateHistory.Num()-1-FatePage;
  if (!Book.FateHistory.IsValidIndex(Index) || FateShown==Index) return;
  FateShown=Index;
  FateRows->ClearChildren();
  const int32 Id=Book.FateHistory[Index];
  const auto& Face=SkaldFate::Lookup(Id);
  LineFor(WidgetTree,FateRows,FString::Printf(TEXT("%s   /   ROUND %d   /   %02d"),Face.Category,FateSeen-FatePage,Id),14,Gold,358);
  if (FateArtwork && !Choice) {
    auto* Art=WidgetTree->ConstructWidget<UImage>();
    FSlateBrush Brush;
    Brush.SetResourceObject(FateArtwork);
    Brush.ImageSize=FVector2D(220,220);
    Brush.DrawAs=ESlateBrushDrawType::Image;
    Brush.SetUVRegion(SkaldFate::ArtworkUV(Id));
    Art->SetBrush(Brush);
    Art->SetVisibility(Passive);
    auto* Mount = WidgetTree->ConstructWidget<UBorder>();
    Mount->SetBrushColor(FLinearColor(.40f,.24f,.10f));
    Mount->SetPadding(FMargin(2.f));
    Mount->SetVisibility(Passive);
    Mount->AddChild(Art);
    auto* ArtSlot = FateRows->AddChildToVerticalBox(Mount);
    ArtSlot->SetHorizontalAlignment(HAlign_Center);
    ArtSlot->SetPadding(FMargin(0.f,4.f));
  }
  LineFor(WidgetTree,FateRows,Face.Name,21,Gold,358);
  if (FatePage) LineFor(WidgetTree,FateRows,TEXT("Past event / no longer active"),14,Gold,350);
  LineFor(WidgetTree,FateRows,Face.Rule,15,Ivory,352);
  if (Face.Reference) LineFor(WidgetTree,FateRows,TEXT("Tabletop reference only"),14,Loss,350);
  if (Id==11 && !FatePage) LineFor(WidgetTree,FateRows,
    !Book.GuildRecipient ? TEXT("Tied holdings") : Book.GuildRecipient==Side->GetStablePlayerId() ?
    TEXT("Your faction receives the guilds' aid") : TEXT("Your opponent receives the guilds' aid"),14,Gain,350);
  auto Option=[&](int32 Code,const TCHAR* Label) {
    auto* Button=WidgetTree->ConstructWidget<USkaldCouncilButton>();
    Button->Host=this;
    Button->Command=Code;
    Button->OnClicked.AddDynamic(Button,&USkaldCouncilButton::ChooseOrder);
    Button->SetBackgroundColor(FLinearColor(.16f,.075f,.026f));
    auto* Text=WidgetTree->ConstructWidget<UTextBlock>();
    Style(Text,15,Gold,328);
    Text->SetText(FText::FromString(Label));
    CastChecked<UButtonSlot>(Button->AddChild(Text))->SetPadding(FMargin(6,6));
    FateRows->AddChildToVerticalBox(Button)->SetPadding(FMargin(2,2));
  };
  if (Choice) {
    if (auto* Site=OverviewMap.IsValid() ? OverviewMap->GetTerritoryById(FateChoice) : nullptr)
      LineFor(WidgetTree,FateRows,FString::Printf(TEXT("%s   /   D6 %d   %+d"),*Site->TerritoryName,
        Site->Unrest.Die,Site->Unrest.Adjustment),16,Loss,352);
    Option(-104,TEXT("Reroll loyalty"));
    Option(-105,TEXT("Accept revolt"));
  } else if (bFatePinned) {
    if (Index>0) Option(-102,TEXT("Earlier round"));
    if (FatePage) Option(-103,TEXT("Later round"));
    Option(-101,TEXT("Close chronicle"));
  }
}

void USkaldMainHUDWidget::TickCompany(float Seconds) {
  using namespace SkaldOverview;
  auto* PC=Cast<ASkaldPlayerController>(GetOwningPlayer());
  const auto* Side=PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (!CompanyLayer || !CompanyToggle || !HallToggle) return;
  const bool bOverviewAvailable=Side && !PC->HasCompanyReportOverlay() && !HasTroopDialog(false) &&
      !(GameInstance && (GameInstance->bIsInBattleMap || GameInstance->IsTravelPending()));
  const bool bCompanyAvailable=bOverviewAvailable && Side->Campaign.RecoveryId.IsValid() &&
      CurrentPhase==ETurnPhase::Attack && CurrentPlayerID==Side->GetStablePlayerId();
  const bool bHallAvailable=bOverviewAvailable && Side->Campaign.Version==1 &&
      !Side->bTabletopSetup && !Side->Campaign.bPhysicians;
  HallToggle->SetVisibility(bHallAvailable && !bHallOpen && !(bCompanyAvailable && bCompanyOpen) ?
      ESlateVisibility::Visible : Hidden);
  if (bHallOpen && bHallAvailable) {
    CompanyToggle->SetVisibility(Hidden);
    CompanyLayer->SetVisibility(ChildrenOnly);
    DrawLegendHall(Side->Campaign,*PC);
    return;
  }
  if (bHallOpen) { bHallOpen=false; bCompanyDirty=true; }
  if (!bCompanyAvailable) {
    CompanyLayer->SetVisibility(Hidden);
    CompanyToggle->SetVisibility(Hidden);
    return;
  }
  const auto& Book=Side->Campaign;
  if (ShownCompany!=Book.RecoveryId) {
    ShownCompany=Book.RecoveryId;
    bCompanyOpen=false;
    bCompanyReport=true;
    bCompanyDirty=true;
    CompanyPage=0;
    AddOverviewEvent(TEXT("Battle settled    /    Review Warbands"),Gold);
  }
  if (Book.bPhysicians) {
    if (!bCompanyOpen) {
      const int32 Eligible=Book.LastBattle.IndexOfByPredicate([](const FSkaldWarrior& R){return R.FirstRoll!=0;});
      if (Eligible!=INDEX_NONE) CompanyPage=Eligible;
    }
    bCompanyOpen=true;
    bCompanyReport=true;
  }
  CompanyToggle->SetVisibility(bCompanyOpen ? Hidden : ESlateVisibility::Visible);
  CompanyLayer->SetVisibility(bCompanyOpen ? ChildrenOnly : Hidden);
  if (!bCompanyOpen) return;
  const auto& List=bCompanyReport ? Book.LastBattle : Book.Warband;
  if (List.IsEmpty()) { bCompanyOpen=false; return; }
  CompanyPage=(CompanyPage+List.Num())%List.Num();
  const auto& Row=List[CompanyPage];
  const auto* Site=OverviewMap.IsValid() ? OverviewMap->GetTerritoryById(Row.Site) : nullptr;
  // On battle return the roster may replicate before its map actor. Wait for
  // the holding so the cached report uses the actual name and artifact custody.
  if (!Site) { bCompanyDirty=true; return; }
  if (!bCompanyDirty && ShownMember==Row.Identity && bShownHold==Row.bHold && bShownDecision==Book.bPhysicians) {
    if (CompanyHealth && CompanyTime<1.f) {
      CompanyTime=FMath::Min(1.f,CompanyTime+Seconds*2.f);
      CompanyHealth->SetPercent(FMath::InterpEaseOut(CompanyFrom,CompanyTo,CompanyTime,2.f));
    }
    return;
  }
  ShownMember=Row.Identity;
  bShownDecision=Book.bPhysicians;
  bShownHold=Row.bHold;
  bCompanyDirty=false;
  CompanyRows->ClearChildren();
  auto Line=[&](const FString& Value,int32 Points,FLinearColor Ink) {
    LineFor(WidgetTree,CompanyRows,Value,Points,Ink,490);
  };
  auto Order=[&](int32 Code,const FString& Label) {
    auto* Action=WidgetTree->ConstructWidget<USkaldCouncilButton>();
    Action->Command=Code;
    Action->Host=this;
    Action->OnClicked.AddDynamic(Action,&USkaldCouncilButton::ChooseOrder);
    Action->SetBackgroundColor(FLinearColor(.15f,.076f,.038f));
    auto* Caption=WidgetTree->ConstructWidget<UTextBlock>();
    Style(Caption,15,Gold,460);
    Caption->SetText(FText::FromString(Label));
    CastChecked<UButtonSlot>(Action->AddChild(Caption))->SetPadding(FMargin(6,7));
    CompanyRows->AddChildToVerticalBox(Action)->SetPadding(FMargin(8,2));
  };
  Line(Book.bPhysicians ? TEXT("THE FIELD PHYSICIANS") :
       bCompanyReport ? TEXT("WARBAND RECOVERY") : TEXT("MARCHING ORDERS"),21,Gold);
  int32 Living=0,Fallen=0,Ready=0;
  for (const auto& Member : List) {
    if (!bCompanyReport && Member.Site!=Row.Site) continue;
    if (Member.HP) Living+=Member.Cost;
    else Fallen+=Member.Cost;
    if (Member.HP && !Member.bHold) Ready+=Member.Cost;
  }
  Line(FString::Printf(TEXT("%s    /    %d points    /    %d %s"),
    Site ? *Site->TerritoryName : TEXT("Battlefield"),Living,bCompanyReport ? Fallen : Ready,
    bCompanyReport ? TEXT("lost") : TEXT("available before garrison")),15,Ivory);
  const auto Profiles=UFighterDataLibrary::GetFightersForFaction(PC,Side->Faction);
  for (const auto& Def : Profiles) if (Def.Id==Row.Profile) {
    if (auto* Texture=Def.Portrait.LoadSynchronous()) {
      auto* Medallion=WidgetTree->ConstructWidget<UImage>();
      FSlateBrush Icon;
      Icon.SetResourceObject(Texture);
      Icon.ImageSize=FVector2D(86,86);
      Icon.DrawAs=ESlateBrushDrawType::Image;
      Medallion->SetBrush(Icon);
      CompanyRows->AddChildToVerticalBox(Medallion)->SetHorizontalAlignment(HAlign_Center);
    }
    break;
  }
  Line(FString::Printf(TEXT("%s   /   %s   /   Cost %d"),*(SkaldArmies::Enabled() ? SkaldArmies::Name(Row.Profile).ToString() : FName::NameToDisplayString(Row.Profile.ToString(),false)),
      *Row.Identity.ToString().Left(5),Row.Cost),17,Ivory);
  if (bCompanyReport && Row.Deeds) {
    TArray<FString> Titles;
    for (int32 I=0; I<8; ++I)
      if (Row.Deeds & (1<<I)) Titles.Add(UTF8_TO_TCHAR(SkaldLegend::Names[I]));
    Line(FString::Join(Titles,TEXT("   /   ")),15,Gold);
  }
  const int32 Die=Row.Replacement ? Row.Replacement : Row.FirstRoll;
  const int32 End=bCompanyReport && !Book.bPhysicians ? SkaldMarch::Recover(Row.HP,Row.Maximum,Die) : Row.HP;
  CompanyFrom=float(Row.HP)/FMath::Max(1,Row.Maximum);
  CompanyTo=float(End)/FMath::Max(1,Row.Maximum);
  CompanyTime=0.f;
  CompanyHealth=WidgetTree->ConstructWidget<UProgressBar>();
  CompanyHealth->SetFillColorAndOpacity(FLinearColor(.65f,.08f,.04f));
  CompanyHealth->SetPercent(CompanyFrom);
  auto* Track=WidgetTree->ConstructWidget<USizeBox>();
  Track->SetHeightOverride(15);
  Track->SetContent(CompanyHealth);
  CompanyRows->AddChildToVerticalBox(Track)->SetPadding(FMargin(35,6));
  const TCHAR* HealthLabel=Row.bAtSea ? TEXT("RETURN VOYAGE") : Row.bWithdrew ? TEXT("WITHDREW") :
      End>Row.HP ? TEXT("RECOVERED") : End<Row.Maximum ? TEXT("WOUNDED") : TEXT("READY");
  Line(Row.HP ? FString::Printf(TEXT("%s    %d / %d HP"),HealthLabel,End,Row.Maximum) :
      FString(TEXT("FALLEN")),18,Row.HP ? Ivory : Loss);
  if (Row.Kit) Line(SkaldRelics::TitleFor(Row.Kit),14,Gold);
  if (bCompanyReport && Site && Site->OwningPlayer==Side) {
    int32 Unassigned=Site->Relics.Held;
    for (const auto& Carrier : Book.Warband) if (Carrier.Site==Row.Site) Unassigned &= ~Carrier.Kit;
    if (Unassigned) Line(FString(TEXT("At holding   /   "))+SkaldRelics::TitleFor(Unassigned),14,Gold);
  }
  if (bCompanyReport) {
    if (Die) {
      FString Roll=FString::Printf(TEXT("D10   %d"),Row.FirstRoll);
      if (Row.Replacement) Roll+=FString::Printf(TEXT("    /    Replacement   %d"),Row.Replacement);
      Line(Roll+FString::Printf(TEXT("    /    +%d HP%s"),SkaldMarch::Recover(Row.HP,Row.Maximum,Die)-Row.HP,
           Book.bPhysicians ? TEXT(" pending") : TEXT("")),16,Gain);
    } else Line(Row.HP ? TEXT("No recovery roll needed") : TEXT("Cost removed from the army"),14,Gold);
  } else {
    Line(TEXT("Hold fighters here to exclude them from the next attack. Leave 10 points at a capital or 1 elsewhere."),14,Ivory);
    if (Row.bStationed) Line(TEXT("Stationed until end of turn"),15,Gold);
    else Order(-116,Row.bHold ? TEXT("Return to marching force") : TEXT("Hold at this territory"));
  }
  if (List.Num()>1) {
    Order(-111,TEXT("Previous fighter"));
    Order(-112,FString::Printf(TEXT("Next fighter (%d/%d)"),CompanyPage+1,List.Num()));
  }
  if (Book.bPhysicians) {
    Line(TEXT("Reroll one die or keep all rolls. The new result is final."),14,Ivory);
    if (Row.FirstRoll) Order(-114,TEXT("Reroll selected D10"));
    Order(-115,TEXT("Keep all rolls"));
  } else {
    if (!Book.Warband.IsEmpty()) Order(-113,bCompanyReport ? TEXT("Marching orders") : TEXT("Last battle"));
    Order(-110,TEXT("Return to campaign"));
  }
}

void USkaldMainHUDWidget::DrawLegendHall(const FSkaldCampaignSeat& Book, ASkaldPlayerController& Controller) {
  using namespace SkaldOverview;
  if (!bCompanyDirty) return;
  bCompanyDirty=false;
  CompanyRows->ClearChildren();
  auto Line=[&](const FString& Text,int32 Size,FLinearColor Ink) {
    LineFor(WidgetTree,CompanyRows,Text,Size,Ink,490);
  };
  auto Button=[&](int32 Command,const FString& Text) {
    auto* Action=WidgetTree->ConstructWidget<USkaldCouncilButton>();
    Action->Host=this;
    Action->Command=Command;
    Action->OnClicked.AddDynamic(Action,&USkaldCouncilButton::ChooseOrder);
    Action->SetBackgroundColor(FLinearColor(.15f,.076f,.038f));
    auto* Caption=WidgetTree->ConstructWidget<UTextBlock>();
    Style(Caption,15,Gold,460);
    Caption->SetText(FText::FromString(Text));
    CastChecked<UButtonSlot>(Action->AddChild(Caption))->SetPadding(FMargin(6,7));
    CompanyRows->AddChildToVerticalBox(Action)->SetPadding(FMargin(8,2));
  };
  Line(TEXT("HALL OF LEGENDS"),23,Gold);
  int32 Active=0;
  for (const auto& Record : Book.Legends) if (!Record.bArchived) ++Active;
  Line(FString::Printf(TEXT("%d / 5 active    /    %d fallen"),Active,Book.Legends.Num()-Active),15,Ivory);
  if (Book.Legends.IsEmpty()) {
    Line(TEXT("No Legendary Warriors have been recorded."),16,Ivory);
  } else {
    const int32 Count=Book.Legends.Num();
    CompanyPage=(CompanyPage+Count)%Count;
    const auto& Record=Book.Legends[CompanyPage];
    const auto* Site=OverviewMap.IsValid() ? OverviewMap->GetTerritoryById(Record.Site) : nullptr;
    const auto Profiles=UFighterDataLibrary::GetFightersForFaction(&Controller,Record.Faction);
    for (const auto& Def : Profiles) if (Def.Id==Record.Profile) {
      if (auto* Portrait=Def.Portrait.LoadSynchronous()) {
        auto* Frame=WidgetTree->ConstructWidget<UBorder>();
        Frame->SetBrushColor(Gold);
        Frame->SetPadding(FMargin(2));
        auto* Image=WidgetTree->ConstructWidget<UImage>();
        Image->SetBrushFromTexture(Portrait);
        Image->SetDesiredSizeOverride(FVector2D(80,80));
        Frame->SetContent(Image);
        CompanyRows->AddChildToVerticalBox(Frame)->SetHorizontalAlignment(HAlign_Center);
      }
      break;
    }
    Line(Record.bArchived ? Record.WarriorName+TEXT("  /  Fallen") :
        FString::Printf(TEXT("L%d  /  %s"),Record.Marker,*Record.WarriorName),20,Gold);
    Line(FString::Printf(TEXT("%s  /  Cost %d  /  %s"),
        *(SkaldArmies::Enabled() ? SkaldArmies::Name(Record.Profile).ToString() : FName::NameToDisplayString(Record.Profile.ToString(),false)),Record.Cost,
        Record.bAtSea ? TEXT("At sea") : Site ? *Site->TerritoryName : TEXT("Location unavailable")),15,Ivory);
    TArray<FString> Titles;
    for (int32 I=0; I<8; ++I) if (Record.Titles & (1<<I)) Titles.Add(UTF8_TO_TCHAR(SkaldLegend::Names[I]));
    Line(FString::Join(Titles,TEXT("  /  ")),15,Gold);
    Line(FString::Printf(TEXT("%d personal %s  /  %d %s survived"),
        Record.Slain,Record.Slain==1 ? TEXT("kill") : TEXT("kills"),
        Record.Survived,Record.Survived==1 ? TEXT("battle") : TEXT("battles")),15,Ivory);
    if (!Record.bArchived) Line(Record.bGuard ? TEXT("Reserved in the immobile garrison") :
        TEXT("Reserved at full Cost within the army"),14,Ivory);
    for (int32 I=Record.History.Num()-1; I>=FMath::Max(0,Record.History.Num()-3); --I) {
      const auto& Entry=Record.History[I];
      const auto* Location=OverviewMap.IsValid() ? OverviewMap->GetTerritoryById(Entry.Site) : nullptr;
      Line(FString::Printf(TEXT("%s  /  %d kills  /  %s"),Location ? *Location->TerritoryName : TEXT("Battle"),
          Entry.PersonalKills,Entry.bSurvived ? TEXT("Survived") : TEXT("Fell")),14,Ivory);
    }
    if (Count>1) {
      Button(-118,TEXT("Previous record"));
      Button(-119,FString::Printf(TEXT("Next record (%d/%d)"),CompanyPage+1,Count));
    }
  }
  Button(-117,TEXT("Return to campaign"));
}


void USkaldMainHUDWidget::DispatchButton(int32 Code,const FString& Caption) {
  auto* Button=WidgetTree->ConstructWidget<USkaldCouncilButton>();
  Button->Host=this;
  Button->Command=Code;
  Button->OnClicked.AddDynamic(Button,&USkaldCouncilButton::ChooseOrder);
  Button->SetBackgroundColor(Code==-202 ? FLinearColor(.34f,.09f,.035f) : FLinearColor(.16f,.095f,.04f));
  auto* Title=WidgetTree->ConstructWidget<UTextBlock>();
  SkaldOverview::Style(Title,17,SkaldOverview::Ivory,460);
  Title->SetText(FText::FromString(Caption));
  CastChecked<UButtonSlot>(Button->AddChild(Title))->SetPadding(FMargin(24,8));
  DispatchRows->AddChildToVerticalBox(Button)->SetPadding(FMargin(60,9,60,0));
}

bool USkaldMainHUDWidget::CloseDispatch() {
  if (!DispatchLayer || !DispatchLayer->IsVisible()) return false;
  if (bShowingRoll && bDispatchModal && !bRollFinished) {
    DispatchAge=10000.f;
    TickDispatch(0);
    return true;
  }
  if (bShowingRoll && !CouncilRolls.IsEmpty()) CouncilRolls.RemoveAt(0);
  InspectSite.Reset();
  DispatchLayer->SetVisibility(SkaldOverview::Hidden);
  DispatchRows->ClearChildren();
  DispatchDice=nullptr;
  DispatchLabel=DispatchNumber=nullptr;
  bShowingRoll=bDispatchModal=bRollFinished=false;
  return true;
}

ATerritory* USkaldMainHUDWidget::HoveredHolding() const {
  for (const auto& Tag : MapTags)
    if (Tag.Token.IsValid() && Tag.Token->IsHovered()) return Tag.Territory.Get();
  return nullptr;
}

void USkaldMainHUDWidget::InspectHolding(ATerritory* Site,bool bExpanded) {
  using namespace SkaldOverview;
  if (!Site || !DispatchLayer || bShowingRoll) return;
  InspectSite=Site;
  bDispatchModal=true;
  DispatchLayer->SetVisibility(ChildrenOnly);
  DispatchRows->ClearChildren();
  LineFor(WidgetTree,DispatchRows,Site->TerritoryName,26,Gold,490);
  if (!bExpanded) DispatchButton(-202,TEXT("Inspect territory"));
  else {
    const FString OwnerName=IsValid(Site->OwningPlayer)
        ? Site->OwningPlayer->GetResolvedPlayerName(TEXT("Inspection")) : FString(TEXT("Neutral"));
    LineFor(WidgetTree,DispatchRows,(Site->bIsCapital ? FString(TEXT("Capital   /   ")) : FString(TEXT("Territory   /   ")))+OwnerName,18,Ivory,490);
    LineFor(WidgetTree,DispatchRows,FString::Printf(TEXT("%d troops    /    %d mobile    /    %d garrison"),
        Site->ArmyUnits,Site->MobilePoints(),Site->GarrisonPoints()),17,Gold,490);
    LineFor(WidgetTree,DispatchRows,TEXT("Crossings and borders"),17,Gold,490);
    LineFor(WidgetTree,DispatchRows,Connections(Site),15,Ivory,490);
    const auto Stores=Site->Equipment.Read();
    TArray<FString> Items;
    for (int I=0;I<SkaldWorks::Count;++I)
      if (Stores.Qty[I]) Items.Add(FString::Printf(TEXT("%s × %d"),SkaldWorks::Label(I),Stores.Qty[I]));
    for (int I=0;I<10;++I)
      if (Site->Relics.Held & SkaldRelics::Bit(I)) Items.Add(SkaldRelics::Catalogue[I].Title);
    if (Items.Num()) {
      LineFor(WidgetTree,DispatchRows,TEXT("Equipment and relics"),17,Gold,490);
      LineFor(WidgetTree,DispatchRows,FString::Join(Items,TEXT("   /   ")),15,Ivory,490);
    }
  }
  DispatchButton(-201,TEXT("Close"));
}

void USkaldMainHUDWidget::QueueCouncilRoll(const FString& Heading,const FString& Detail,
    const TArray<int32>& Pairs,int32 Discovery) {
  if (Pairs.Num()<2 || Pairs.Num()%2) return;
  CouncilRolls.Add(FCouncilRoll{Heading,Detail,Pairs,Discovery});
}

void USkaldMainHUDWidget::TickDispatch(float Seconds) {
  using namespace SkaldOverview;
  if (!DispatchLayer || CouncilRolls.IsEmpty() || (bDispatchModal && !bShowingRoll)) return;
  const auto& Roll=CouncilRolls[0];
  if (!bShowingRoll) {
    bShowingRoll=true;
    DispatchAge=0;
    DispatchRows->ClearChildren();
    bDispatchModal=Roll.Discovery!=0;
    DispatchLayer->SetVisibility(bDispatchModal ? ChildrenOnly : Passive);
    LineFor(WidgetTree,DispatchRows,Roll.Heading,21,Gold,490);
    DispatchLabel=LineFor(WidgetTree,DispatchRows,TEXT("Rolling"),17,Ivory,490);
    auto* Mount=WidgetTree->ConstructWidget<USizeBox>();
    Mount->SetHeightOverride(160);
    auto* Stack=WidgetTree->ConstructWidget<UOverlay>();
    Mount->SetContent(Stack);
    DispatchDice=CreateWidget<UFocusedDice>(GetOwningPlayer(),UFocusedDice::StaticClass());
    auto* DieSlot=Stack->AddChildToOverlay(DispatchDice);
    DieSlot->SetHorizontalAlignment(HAlign_Fill);
    DieSlot->SetVerticalAlignment(VAlign_Fill);
    DispatchNumber=WidgetTree->ConstructWidget<UTextBlock>();
    Style(DispatchNumber,27,Ivory,0);
    auto* NumberSlot=Stack->AddChildToOverlay(DispatchNumber);
    NumberSlot->SetHorizontalAlignment(HAlign_Center);
    NumberSlot->SetVerticalAlignment(VAlign_Center);
    DispatchRows->AddChildToVerticalBox(Mount);
  }
  DispatchAge+=Seconds;
  const int32 Count=Roll.Pairs.Num()/2;
  const float Step=Count>1 ? .77f : .93f;
  if (DispatchAge<Step*Count) {
    const int32 Index=FMath::Min(Count-1,int32(DispatchAge/Step));
    const int32 Sides=Roll.Pairs[2*Index], Face=Roll.Pairs[2*Index+1];
    const float Age=DispatchAge-Step*Index;
    DispatchDice->PreviewCampaign(Sides,Face,Age);
    DispatchNumber->SetText(Sides!=6 && Age>=.48f ? FText::AsNumber(Face) : FText::GetEmpty());
    DispatchLabel->SetText(FText::FromString(Age<.48f ? FString::Printf(TEXT("Rolling D%d"),Sides) :
        FString::Printf(TEXT("D%d   /   %d"),Sides,Face)));
    return;
  }
  if (bRollFinished) {
    if (!bDispatchModal && DispatchAge>Step*Count+1.85f) CloseDispatch();
    return;
  }
  bRollFinished=true;
  DispatchDice->PreviewCampaign(Roll.Pairs[2*Count-2],Roll.Pairs.Last(),1.f);
  DispatchNumber->SetText(Roll.Pairs[2*Count-2]==6 ? FText::GetEmpty() : FText::AsNumber(Roll.Pairs.Last()));
  DispatchLabel->SetText(FText::FromString(FString::Printf(TEXT("D%d   /   %d"),Roll.Pairs[2*Count-2],Roll.Pairs.Last())));
  if (!Roll.Discovery) {
    LineFor(WidgetTree,DispatchRows,Roll.Detail,17,Ivory,490);
    return;
  }
  bDispatchModal=true;
  DispatchLayer->SetVisibility(ChildrenOnly);
  DispatchRows->ClearChildren();
  LineFor(WidgetTree,DispatchRows,TEXT("ARTIFACT DISCOVERED"),16,Gold,490);
  for (int I=0;I<10;++I) if (Roll.Discovery & SkaldRelics::Bit(I)) {
    if (RelicAtlas) {
      auto* Art=WidgetTree->ConstructWidget<UImage>();
      FSlateBrush Brush;
      Brush.SetResourceObject(RelicAtlas);
      Brush.ImageSize=FVector2D(188,235);
      const FVector2D UV((I%5)*.2,(I/5)*.5);
      Brush.SetUVRegion(FBox2D(UV+FVector2D(.002,.004),UV+FVector2D(.198,.496)));
      Art->SetBrush(Brush);
      DispatchRows->AddChildToVerticalBox(Art)->SetHorizontalAlignment(HAlign_Center);
    }
    const auto& Item=SkaldRelics::Catalogue[I];
    LineFor(WidgetTree,DispatchRows,Item.Title,23,Gold,490);
    LineFor(WidgetTree,DispatchRows,Item.Bonus,17,Gain,490);
    LineFor(WidgetTree,DispatchRows,Item.Ability,16,Ivory,480);
  }
  LineFor(WidgetTree,DispatchRows,Roll.Detail,14,Gold,490);
  DispatchButton(-201,TEXT("Close"));
}
