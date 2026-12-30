#include "UI/BattleHUDWidget.h"
#include "Rendering/DrawElements.h"
#include "ArtOfWar.h"
#include "FourArmies.h"
#include "ArtifactCatalogue.h"
#include "TacticalArtifacts.h"
#include "FateCatalogue.h"
#include "Skald_GameState.h"
#include "Skald_PlayerState.h"
#include "GridOverlayComponent.h"
#include "EngineUtils.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Components/CapsuleComponent.h"
#include "UI/LockedInFighterEntryWidget.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "FighterPawn.h"
#include "Skald_PlayerController.h"
#include "Styling/CoreStyle.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "UI/W_DiceResolutionPanel.h"

namespace SkaldCompact {
static TAutoConsoleVariable<int32> LayoutMode(
    TEXT("skald.CompactBattleHUD"), -1,
    TEXT("On next HUD creation: -1 automatic, 0 designer layout, 1 compact."));
constexpr auto Passive = ESlateVisibility::HitTestInvisible;
constexpr auto Children = ESlateVisibility::SelfHitTestInvisible;
constexpr auto Gone = ESlateVisibility::Collapsed;

// The short axis sets the scale. Expand the other axis instead of
// centering the controls in a letterboxed 16:9 rectangle.
struct FViewportLayout {
  float Width = 1440.f;
  float Height = 810.f;
  float DockOffset = 0.f;

  FViewportLayout(float ViewWidth, float ViewHeight, bool bInspecting) {
    if (ViewWidth > 0.f && ViewHeight > 0.f) {
      const float Scale = FMath::Min(ViewWidth / Width, ViewHeight / Height);
      Width = ViewWidth / Scale;
      Height = ViewHeight / Scale;
    }
    // Reserve the right sheet and opponent portrait when inspecting.
    // On ultrawide displays the dock can remain centered.
    DockOffset = bInspecting ? FMath::Min(0.f, Width * .5f - 869.f) : 0.f;
  }
};

static void AnchorControl(UWidget *Widget, float X, float Y, float OffsetX, float OffsetY) {
  if (!Widget) return;
  auto *Cell = Cast<UCanvasPanelSlot>(Widget->Slot);
  if (!Cell) return;
  Cell->SetAnchors(FAnchors(X, Y));
  Cell->SetAlignment(FVector2D(X, Y));
  Cell->SetPosition(FVector2D(OffsetX, OffsetY));
}

struct FLayout {
  UWidgetTree *Tree;
  FSlateBrush Leather;
  FSlateFontInfo Font;
  UTexture2D *Symbols;

  void FillButton(UButton *Button, UWidget *Content) const {
    Button->SetContent(Content);
    if (auto *Cell = Cast<UButtonSlot>(Content->Slot)) {
      Cell->SetHorizontalAlignment(HAlign_Fill);
      Cell->SetVerticalAlignment(VAlign_Fill);
      Cell->SetPadding(FMargin(0));
    }
  }

  template <typename T> T *Make() const {
    return Tree->ConstructWidget<T>(T::StaticClass());
  }

  UCanvasPanelSlot *Place(UCanvasPanel *Parent, UWidget *Child, float X,
                          float Y, float W, float H, int32 Z = 0) const {
    if (!Child) return nullptr;
    Child->RemoveFromParent();
    Child->SetRenderTransform(FWidgetTransform());
    auto *Cell = Parent->AddChildToCanvas(Child);
    Cell->SetPosition(FVector2D(X, Y));
    Cell->SetSize(FVector2D(W, H));
    Cell->SetZOrder(Z);
    return Cell;
  }

  // Keep the normal type size for short strings. Only shrink when a
  // fighter name, localized command or value exceeds its own rectangle.
  void Fit(UCanvasPanel *Parent, UWidget *Child, float X, float Y,
           float W, float H) const {
    if (!Child) return;
    Child->RemoveFromParent();
    Child->SetRenderTransform(FWidgetTransform());
    auto *Box = Make<UScaleBox>();
    Box->SetVisibility(Children);
    Box->SetStretch(EStretch::ScaleToFit);
    Box->SetStretchDirection(EStretchDirection::DownOnly);
    Box->SetContent(Child);
    if (auto *Inner = Cast<UScaleBoxSlot>(Child->Slot)) {
      Inner->SetHorizontalAlignment(HAlign_Center);
      Inner->SetVerticalAlignment(VAlign_Center);
    }
    Place(Parent, Box, X, Y, W, H);
  }

  void Rule(UCanvasPanel *Parent, float X, float Y, float W, float H,
            FLinearColor Tint = FLinearColor(.49f, .27f, .08f, .85f)) const {
    auto *Line = Make<UImage>();
    Line->SetVisibility(Passive);
    Line->SetColorAndOpacity(Tint);
    Place(Parent, Line, X, Y, W, H);
  }

  UTextBlock *Text(const TCHAR *Value, int32 Size) const {
    auto *Label = Make<UTextBlock>();
    Label->SetText(FText::FromString(Value));
    Label->SetVisibility(Passive);
    StyleText(Label, Size);
    return Label;
  }

  void StyleText(UTextBlock *Label, int32 Size) const {
    if (!Label) return;
    auto Face = Font;
    Face.Size = Size;
    Label->SetFont(Face);
    Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, .91f, .73f)));
    Label->SetJustification(ETextJustify::Center);
    Label->SetAutoWrapText(false);
    Label->SetClipping(EWidgetClipping::ClipToBounds);
    Label->SetShadowOffset(FVector2D(1, 1));
    Label->SetShadowColorAndOpacity(FLinearColor::Black);
  }

  void Skin(UButton *Button, float Scale = 80, bool Attack = false) const {
    auto Tile = Leather;
    Tile.ImageSize = FVector2D(Scale, Scale);
    Tile.TintColor = FSlateColor(Attack ? FLinearColor(3.f,.32f,.21f) : FLinearColor::White);
    auto Hot = Tile;
    Hot.TintColor = FSlateColor(FLinearColor(2.4f,1.7f,1.1f));
    auto Down = Tile;
    Down.TintColor = FSlateColor(FLinearColor(.65f,.55f,.45f));
    FButtonStyle Look;
    Look.SetNormal(Tile).SetHovered(Hot).SetPressed(Down);
    Look.SetNormalPadding(FMargin(3)).SetPressedPadding(FMargin(3,4,3,2));
    Button->SetStyle(Look);
    Button->SetBackgroundColor(FLinearColor::White);
    Button->SetColorAndOpacity(FLinearColor::White);
  }

  UButton *Command(UCanvasPanel *Parent, UButton *Button, const TCHAR *Title,
                   float X, float Y, float W, float H, bool Attack = false, int32 Symbol = -1) const {
    if (!Button) return nullptr;
    Place(Parent, Button, X, Y, W, H);
    Skin(Button, 78, Attack);
    if (Symbol < 0 || !Symbols) {
      auto *Face = Make<UCanvasPanel>();
      Face->SetVisibility(Passive);
      FillButton(Button, Face);
      Fit(Face, Text(Title, 16), 4, 0, W - 14, H - 6);
    } else {
      auto *Face = Make<UCanvasPanel>();
      Face->SetVisibility(Passive);
      FillButton(Button, Face);
      auto *Glyph = Make<UImage>();
      FSlateBrush Art;
      Art.SetResourceObject(Symbols);
      Art.DrawAs = ESlateBrushDrawType::Image;
      const FVector2D UV((Symbol % 2) * .5, (Symbol / 2) * .5);
      Art.SetUVRegion(FBox2D(UV, UV + FVector2D(.5, .5)));
      Glyph->SetBrush(Art);
      Place(Face, Glyph, W / 2 - 24, 1, 42, 42);
      Fit(Face, Text(Title, 17), 4, 43, W - 14, H - 50);
    }
    return Button;
  }

  UCanvasPanel *Panel(UCanvasPanel *Parent, float X, float Y, float W, float H,
                      int32 Z = 0) const {
    auto *Box = Make<UCanvasPanel>();
    Box->SetVisibility(Children);
    Place(Parent, Box, X, Y, W, H, Z);
    // A button underneath the controls absorbs blank-area clicks before
    // they reach HandleBattleHudWorldClick.
    auto *Backing = Make<UButton>();
    Skin(Backing, 144);
    auto Look = Backing->GetStyle();
    Look.SetHovered(Look.Normal).SetPressed(Look.Normal);
    Backing->SetStyle(Look);
    Place(Box, Backing, 0, 0, W, H, -1);
    return Box;
  }
};
} // namespace SkaldCompact

void UBattleHUDWidget::NativeOnInitialized() {
  Super::NativeOnInitialized();
  const int32 Mode = SkaldCompact::LayoutMode.GetValueOnGameThread();
  const bool Selected = Mode > 0 || (Mode < 0 && (bUseCompactBattleLayout ||
      GetClass()->GetName().Contains(TEXT("SmallerUI"))));
  if (Selected && !IsDesignTime() && WidgetTree && WidgetTree->RootWidget && MoveButton &&
      AttackButton && HealthText && TerritoryText) {
    BuildCompactLayout();
  }
}

void UBattleHUDWidget::BuildCompactLayout() {
  using namespace SkaldCompact;
  auto *FrameTexture = FImageUtils::ImportFileAsTexture2D(
      FPaths::ProjectContentDir() / TEXT("SkaldHUD/Frame.jpg"));
  if (!FrameTexture) {
    UE_LOG(LogTemp, Warning, TEXT("Missing SkaldHUD/Frame.jpg. Keeping the designer HUD."));
    return;
  }
  FSlateBrush Frame;
  Frame.SetResourceObject(FrameTexture);
  Frame.DrawAs = ESlateBrushDrawType::Box;
  Frame.Margin = FMargin(.15f);
  // A sheet uses only its own faction atlas. Keep the slot available
  // without decoding all three full-resolution sheets at deployment.
  const bool HasIllustrations = SkaldChampions::Enabled() &&
      (FPaths::FileExists(FPaths::ProjectContentDir()/TEXT("SkaldHUD/SkaldLionIron.png")) ||
       FPaths::FileExists(FPaths::ProjectContentDir()/TEXT("SkaldHUD/SkaldRunebound.png")) ||
       FPaths::FileExists(FPaths::ProjectContentDir()/TEXT("SkaldHUD/SkaldOmenwood.png")));
  auto *Symbols = FImageUtils::ImportFileAsTexture2D(
      FPaths::ProjectContentDir() / TEXT("SkaldHUD/Commands.jpg"));
  SkaldCompact::FLayout L{WidgetTree, Frame, HealthText->GetFont(), Symbols};

  // Keep the designer tree alive for Blueprint references. Only move bound
  // controls, retaining their delegates, command state and multiplayer logic.
  UWidget *Original = WidgetTree->RootWidget;
  auto *Root = L.Make<UCanvasPanel>();
  Root->SetVisibility(Children);
  WidgetTree->RootWidget = Root;
  Original->SetVisibility(Gone);
  L.Place(Root, Original, 0, 0, 1440, 810);

  auto *Scale = L.Make<UScaleBox>();
  Scale->SetStretch(EStretch::ScaleToFit);
  Scale->SetVisibility(Children);
  auto *Full = L.Place(Root, Scale, 0, 0, 0, 0);
  Full->SetAnchors(FAnchors(0,0,1,1));
  Full->SetOffsets(FMargin(0));
  auto *Size = L.Make<USizeBox>();
  Size->SetWidthOverride(1440);
  Size->SetHeightOverride(810);
  Size->SetVisibility(Children);
  Scale->SetContent(Size);
  auto *Board = L.Make<UCanvasPanel>();
  Board->SetVisibility(Children);
  Size->SetContent(Board);

  // Only unoccupied battlefield pixels can start an orbit. UI panels and
  // scroll boxes stay above this transparent surface in the hit-test grid.
  auto *Surface = L.Make<UBorder>();
  Surface->SetBrushColor(FLinearColor::Transparent);
  Surface->SetVisibility(ESlateVisibility::Visible);
  auto *SurfaceSlot = L.Place(Root, Surface, 0, 0, 0, 0, -1);
  SurfaceSlot->SetAnchors(FAnchors(0, 0, 1, 1));
  SurfaceSlot->SetOffsets(FMargin(0));
  BattleSurface = Surface;

  auto *Marker = L.Make<UCanvasPanel>();
  Marker->SetVisibility(Gone);
  L.Place(Root, Marker, 0, 0, 220, 34, -1)->SetAlignment(FVector2D(.5f, 1.f));
  L.Rule(Marker, 0, 0, 220, 34, FLinearColor(.16f,.009f,.004f,.96f));
  L.Rule(Marker, 0, 32, 220, 2);
  TargetLabel = L.Text(TEXT(""), 15);
  L.Fit(Marker, TargetLabel.Get(), 6, 0, 208, 32);
  TargetMarker = Marker;

  // Dice positions are expressed in viewport units by the existing HUD.
  auto MoveDice = [&](UWidget *Part, int32 Z) {
    if (!Part) return;
    auto *Old = Cast<UCanvasPanelSlot>(Part->Slot);
    const auto Layout = Old ? Old->GetLayout() : FAnchorData();
    const bool Auto = Old && Old->GetAutoSize();
    auto *Cell = L.Place(Root, Part, -240, -120, 480, 240, Z);
    if (Old) {
      Cell->SetLayout(Layout);
      Cell->SetAutoSize(Auto);
    } else {
      Cell->SetAnchors(FAnchors(.5f,.5f));
    }
  };
  MoveDice(DiceBoardImage, 2);
  MoveDice(DiceRollerImage, 3);
  MoveDice(DiceResolutionPanel, 4);
  if (SkaldChampions::Enabled()) {
    auto* ChoiceBox=L.Panel(Root,-260,-92,520,184,100);
    CastChecked<UCanvasPanelSlot>(ChoiceBox->Slot)->SetAnchors(FAnchors(.5f,.5f));
    SupportKey=L.Command(Board,L.Make<UButton>(),TEXT("Support"),485,526,220,48);
    FuryKey=L.Command(Board,L.Make<UButton>(),TEXT("Blood Fury"),735,526,220,48,true);
    SupportKey->OnClicked.AddDynamic(this,&UBattleHUDWidget::OpenSupportOrders);
    FuryKey->OnClicked.AddDynamic(this,&UBattleHUDWidget::OpenFuryOrders);
    PursuitKey=L.Command(Board,L.Make<UButton>(),TEXT("Savage Pursuit"),485,526,220,48);
    PursuitKey->OnClicked.AddDynamic(this,&UBattleHUDWidget::StartPursuit);
    PursuitKey->SetVisibility(Gone);
    SupportKey->SetVisibility(Gone);
    FuryKey->SetVisibility(Gone);
    auto* Orders=L.Panel(Board,412,260,616,260,60);
    OrderWindow=Orders;
    Orders->SetVisibility(Gone);
    OrderTitle=L.Text(TEXT(""),18);
    OrderPrimary=L.Text(TEXT(""),16);
    OrderSecondary=L.Text(TEXT(""),16);
    OrderDetail=L.Text(TEXT(""),15);
    L.Fit(Orders,OrderTitle.Get(),22,14,572,28);
    L.Rule(Orders,28,46,560,1);
    L.Fit(Orders,OrderPrimary.Get(),24,53,404,44);
    L.Fit(Orders,OrderSecondary.Get(),24,102,404,44);
    L.Fit(Orders,OrderDetail.Get(),20,149,576,30);
    OrderCycle=L.Command(Orders,L.Make<UButton>(),TEXT("Next target"),435,53,154,44);
    OrderPair=L.Command(Orders,L.Make<UButton>(),TEXT("Cycle second"),435,102,154,44);
    OrderApply=L.Command(Orders,L.Make<UButton>(),TEXT("Confirm"),24,189,180,50);
    OrderSpecial=L.Command(Orders,L.Make<UButton>(),TEXT("Enhance"),218,189,180,50,true);
    OrderCycle->OnClicked.AddDynamic(this,&UBattleHUDWidget::NextOrderFirst);
    OrderPair->OnClicked.AddDynamic(this,&UBattleHUDWidget::NextOrderSecond);
    OrderApply->OnClicked.AddDynamic(this,&UBattleHUDWidget::ConfirmOrder);
    OrderSpecial->OnClicked.AddDynamic(this,&UBattleHUDWidget::EnhanceOrder);
    L.Command(Orders,L.Make<UButton>(),TEXT("Cancel"),412,189,180,50)
       ->OnClicked.AddDynamic(this,&UBattleHUDWidget::CloseOrders);
    auto* Pulse=L.Panel(Board,450,184,540,56,40);
    PulsePanel=Pulse;
    PulseText=L.Text(TEXT(""),18);
    L.Fit(Pulse,PulseText.Get(),20,8,500,40);
    Pulse->SetVisibility(Gone);
    BattlePulses.Reset();
    PulseStart=-1.;
    ClashPanel=ChoiceBox;
    ChoiceBox->SetVisibility(Gone);
    L.Fit(ChoiceBox,L.Text(TEXT("CHAMPION'S CHOICE"),16),20,14,480,26);
    L.Rule(ChoiceBox,40,45,440,1);
    ClashLine=L.Text(TEXT(""),19);
    L.Fit(ChoiceBox,ClashLine.Get(),18,50,484,40);
    L.Command(ChoiceBox,L.Make<UButton>(),TEXT("Use ability"),60,96,190,51,true)
        ->OnClicked.AddDynamic(this,&UBattleHUDWidget::AcceptClash);
    L.Command(ChoiceBox,L.Make<UButton>(),TEXT("Pass"),270,96,190,51)
        ->OnClicked.AddDynamic(this,&UBattleHUDWidget::DeclineClash);
    L.Fit(ChoiceBox,L.Text(TEXT("Pass automatically after 45 seconds"),12),20,149,480,22);
  }

  // Fill optional presentation slots before NativeConstruct initializes them.
  if (!RoundText) RoundText = L.Text(TEXT(""), 15);
  if (!PlayersTurnText) PlayersTurnText = L.Text(TEXT(""), 15);
  if (!FighterNameText) FighterNameText = L.Text(TEXT(""), 16);
  if (!EnemyFighterNameText) EnemyFighterNameText = L.Text(TEXT(""), 16);
  if (!FighterImage) FighterImage = L.Make<UImage>();
  if (!EnemyFighterImage) EnemyFighterImage = L.Make<UImage>();

  auto *Strip = L.Panel(Board, 0, 0, 770, 56);
  AnchorControl(Strip, .5f, 0, 0, 4);
  L.StyleText(RoundText, 18);
  L.Fit(Strip, RoundText, 22, 7, 154, 42);
  L.Rule(Strip, 186, 14, 1, 28);
  auto TitleFont = TerritoryText->GetFont();
  TitleFont.Size = 20;
  L.StyleText(TerritoryText, 20);
  TerritoryText->SetFont(TitleFont);
  L.Fit(Strip, TerritoryText, 198, 6, 318, 44);
  auto* FateLabel = L.Text(TEXT(""),14);
  FateRibbon = FateLabel;
  FateLabel->SetColorAndOpacity(FSlateColor(FLinearColor(1.f,.78f,.38f)));
  L.Fit(Strip,FateLabel,198,33,318,18);
  FateLabel->SetVisibility(Gone);
  L.Rule(Strip, 528, 14, 1, 28);
  L.StyleText(PlayersTurnText, 18);
  PlayersTurnText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 17));
  PlayersTurnText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f,.76f,.35f)));
  PlayersTurnText->SetVisibility(Passive);
  L.Fit(Strip, PlayersTurnText, 540, 7, 208, 42);

  auto *Notices = L.Make<UCanvasPanel>();
  Notices->SetVisibility(Passive);
  L.Place(Board, Notices, 0, 0, 770, 120);
  AnchorControl(Notices, .5f, 0, 0, 64);
  L.StyleText(InitiativeText, 20);
  L.Fit(Notices, InitiativeText, 0, 0, 770, 40);
  L.StyleText(InitiativePromptText, 18);
  L.Fit(Notices, InitiativePromptText, 0, 40, 770, 40);
  L.StyleText(AbilityTriggeredText, 18);
  L.Fit(Notices, AbilityTriggeredText, 0, 80, 770, 40);

  auto *Hint = L.Panel(Notices, 42, 39, 686, 44);
  CommandHintPanel = Hint;
  CommandHintText = L.Text(TEXT(""),18);
  CommandHintText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",18));
  CommandHintText->SetColorAndOpacity(FSlateColor(FLinearColor(1,.81f,.42f)));
  L.Fit(Hint, CommandHintText.Get(), 28, 3, 630, 38);
  Hint->SetVisibility(Gone);

  auto *DockAnchor = L.Make<UCanvasPanel>();
  DockAnchor->SetVisibility(Children);
  L.Place(Board, DockAnchor, 0, 0, 976, 224);
  AnchorControl(DockAnchor, .5f, 1, -48, -6);
  auto *Commands = L.Make<UCanvasPanel>();
  Commands->SetVisibility(Children);
  L.Place(DockAnchor, Commands, 0, 0, 976, 224);
  auto *Dock = L.Panel(Commands, 0, 68, 880, 112);
  auto *Rail = L.Panel(Commands, 0, 180, 880, 44);
  StatRail = Rail;
  QuickStatValues.Reset();
  const TCHAR *StatNames[] = {TEXT("STR"), TEXT("DEF"), TEXT("MOVE"), TEXT("RANGE"),
                              TEXT("DICE"), TEXT("DMG"), TEXT("CRIT")};
  for (int32 I = 0; I < UE_ARRAY_COUNT(StatNames); ++I) {
    const float Left = 20.f + I * 120.f;
    if (I) L.Rule(Rail, Left, 11, 1, 22);
    auto *Caption = L.Text(StatNames[I], 13);
    Caption->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 13));
    Caption->SetColorAndOpacity(FSlateColor(FLinearColor(.91f,.66f,.31f)));
    L.Fit(Rail, Caption, Left + 6, 4, 68, 36);
    auto *Number = L.Text(TEXT(""), 17);
    Number->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 17));
    L.Fit(Rail, Number, Left + 75, 4, 38, 36);
    QuickStatValues.Add(Number);
  }
  Rail->SetVisibility(Gone);
  HoverDescription = L.Text(TEXT(""), 16);
  L.Fit(Notices, HoverDescription.Get(), 0, 80, 770, 40);
  HoverDescription->SetVisibility(Gone);
  auto *Summary = L.Make<UCanvasPanel>();
  L.Place(Dock, Summary, 418, 14, 292, 84);
  auto TacticalField = [&](UCanvasPanel *Parent, int32 Size, float X, float Y, float Width, FLinearColor Ink) {
    auto *Label = L.Text(TEXT(""), Size);
    Label->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Size));
    Label->SetColorAndOpacity(FSlateColor(Ink));
    L.Fit(Parent, Label, X, Y, Width, 36);
    return Label;
  };
  const FLinearColor Gold(1.f,.73f,.32f), Ivory(1.f,.94f,.80f);
  L.Rule(Summary, 9, 41, 274, 1);
  TacticalTitle = TacticalField(Summary, 16, 4, 3, 284, Gold);
  TacticalDetail = TacticalField(Summary, 15, 4, 44, 284, Ivory);
  Summary->SetVisibility(Gone);
  TacticalSummary = Summary;
  auto *Badge = L.Make<UCanvasPanel>();
  L.Place(Dock, Badge, 722, 15, 138, 82);
  L.Rule(Badge, 0, 7, 1, 68);
  BadgeLabel = TacticalField(Badge, 13, 7, 1, 126, Gold);
  BadgeValue = TacticalField(Badge, 20, 7, 36, 126, Ivory);
  Badge->SetVisibility(Gone);
  TacticalBadge = Badge;
  auto MakePortrait = [&](UButton *Button, TWeakObjectPtr<UImage> &Image,
                          const TCHAR *Hint) {
    L.Skin(Button);
    auto *Pic = L.Make<UImage>();
    Pic->SetVisibility(Passive);
    L.FillButton(Button, Pic);
    Button->SetToolTipText(FText::FromString(Hint));
    Image = Pic;
  };
  auto *Ally = L.Make<UButton>();
  L.Place(Dock, Ally, 14, 8, 96, 96);
  MakePortrait(Ally, CompactPortrait, TEXT("Inspect fighter"));
  Ally->OnClicked.AddDynamic(this, &UBattleHUDWidget::ToggleFriendlySheet);
  CompactFriendlyButton = Ally;
  auto *Enemy = L.Make<UButton>();
  L.Place(Commands, Enemy, 892, 82, 84, 84);
  MakePortrait(Enemy, CompactEnemyPortrait, TEXT("Inspect opponent"));
  Enemy->OnClicked.AddDynamic(this, &UBattleHUDWidget::ToggleEnemySheet);
  CompactEnemyButton = Enemy;

  CompactName = L.Text(TEXT(""), 20);
  CompactName->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 19));
  L.Fit(Dock, CompactName.Get(), 118, 11, 280, 42);
  L.Rule(Dock, 120, 60, 151, 34);
  L.Rule(Dock, 121, 61, 149, 32, FLinearColor(.04f, .004f, .002f));
  auto *Blood = L.Make<UImage>();
  Blood->SetColorAndOpacity(FLinearColor(.46f,.015f,.009f));
  Blood->SetVisibility(Passive);
  Blood->SetRenderTransformPivot(FVector2D(0,.5));
  L.Place(Dock, Blood, 121, 61, 149, 32);
  CompactHealthFill = Blood;
  CompactHealth = L.Text(TEXT(""), 16);
  CompactHealth->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 16));
  L.Fit(Dock, CompactHealth.Get(), 124, 61, 143, 32);
  CompactActions = L.Text(TEXT(""), 16);
  CompactActions->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 15));
  L.Fit(Dock, CompactActions.Get(), 277, 60, 120, 34);
  L.Rule(Dock, 405, 18, 1, 76);

  L.Command(Dock, MoveButton, TEXT("Move"), 418, 15, 142, 82, false, 0);
  L.Command(Dock, DisengageButton, TEXT("Disengage"), 418, 15, 142, 82, false, 3);
  L.Command(Dock, AttackButton, TEXT("Attack"), 570, 15, 142, 82, true, 1);
  // A locked fighter may still need End Turn after the selection is cleared.
  L.Command(DockAnchor, EndTurnButton, TEXT("End Turn"), 722, 83, 142, 82, false, 2);
  WithdrawCommand=L.Command(Commands,L.Make<UButton>(),TEXT("Withdraw"),0,0,156,60);
  WithdrawCommand->SetToolTipText(FText::FromString(TEXT("Leave at any edge for 1 action. Disengage first.")));
  WithdrawCommand->OnClicked.AddDynamic(this,&UBattleHUDWidget::WithdrawActive);
  L.Command(Commands, ActivateButton, TEXT("Activate"), 0, 0, 156, 60, true);
  L.Command(Board, RollInitiativeButton, TEXT("Roll Initiative"), 0, 0, 216, 60);
  L.Command(Board, AttackRollButton, TEXT("Roll Attack"), 0, 0, 216, 60, true);
  AnchorControl(RollInitiativeButton, .5f, 1, 0, -240);
  AnchorControl(AttackRollButton, .5f, 1, 0, -240);

  auto Ability = [&](UButton *Button, UImage *Icon, UTextBlock *Label, int32 X) {
    if (!Button) return;
    L.Place(Commands, Button, X, 0, 232, 60);
    L.Skin(Button);
    auto *Content = L.Make<UCanvasPanel>();
    Content->SetVisibility(Passive);
    L.FillButton(Button, Content);
    L.Place(Content, Icon, 6, 5, 44, 44);
    L.StyleText(Label, 15);
    L.Fit(Content, Label, 54, 4, 166, 46);
  };
  Ability(AbilityButton1, AbilityIcon1, AbilityLabel1, 168);
  Ability(AbilityButton2, AbilityIcon2, AbilityLabel2, 408);
  Ability(AbilityButton3, AbilityIcon3, AbilityLabel3, 648);

  // Use the original stat fields so damage holds, deltas and tooltips stay live.
  auto Sheet = [&](bool bEnemy) {
    auto *Card = L.Panel(Board, 0, 0, 324, 802, 5);
    AnchorControl(Card, 1, .5f, -4, 0);
    Card->SetVisibility(Gone);
    auto *Close = L.Command(Card, L.Make<UButton>(), TEXT("X"), 266, 10, 46, 46);
    Close->OnClicked.AddDynamic(this, &UBattleHUDWidget::CloseCompactSheet);
    L.Place(Card, L.Text(bEnemy ? TEXT("OPPONENT") : TEXT("FIGHTER"), 16),
            58, 20, 200, 32);
    const int32 Lift=SkaldChampions::Enabled() ? 110 : 0;
    L.Place(Card, bEnemy ? EnemyFighterImage : FighterImage, 34+Lift/2, 58, 256-Lift, 256-Lift);
    auto *NameField = bEnemy ? EnemyFighterNameText : FighterNameText;
    L.StyleText(NameField, 21);
    L.Fit(Card, NameField, 14, 316-Lift, 296, 42);
    L.Rule(Card, 16, 359-Lift, 292, 1);
    int32 Y = 364-Lift;
    auto Row = [&](const TCHAR *Caption, UTextBlock *Field, UImage *Icon) {
      if (!Field) return;
      if (Field == HealthText || Field == EnemyHealthText) {
        L.Rule(Card, 16, Y, 292, 31, FLinearColor(.23f,.009f,.005f));
      }
      L.Place(Card, Icon, 22, Y + 2, 26, 26);
      auto *Title = L.Text(Caption, 16);
      Title->SetJustification(ETextJustify::Left);
      L.Place(Card, Title, 56, Y + 1, 192, 31);
      L.StyleText(Field, 16);
      L.Fit(Card, Field, 248, Y, 56, 32);
      Y += 33;
    };
    Row(TEXT("Health"), bEnemy ? EnemyHealthText : HealthText,
        bEnemy ? nullptr : HealthImage);
    Row(TEXT("Actions"), bEnemy ? EnemyActionsText : ActionsText, nullptr);
    Row(TEXT("Damage"), bEnemy ? EnemyAttackText : AttackText,
        bEnemy ? EnemyAttackDamageImage : AttackDamageImage);
    Row(TEXT("Crit damage"), bEnemy ? EnemyCriticalDamageText : CriticalDamageText, nullptr);
    Row(TEXT("Attack dice"), bEnemy ? EnemyAttackDiceText : AttackDiceText,
        bEnemy ? EnemyAttackDiceImage : AttackDiceImage);
    Row(TEXT("Range"), bEnemy ? EnemyAttackRangeText : AttackRangeText,
        bEnemy ? EnemyAttackRangeImage : AttackRangeImage);
    Row(TEXT("Strength"), bEnemy ? EnemyStrengthText : StrengthText,
        bEnemy ? EnemyStrengthImage : StrengthImage);
    Row(TEXT("Defence"), bEnemy ? EnemyDefenceText : DefenceText,
        bEnemy ? EnemyDefenceImage : DefenceImage);
    Row(TEXT("Movement"), bEnemy ? EnemyMoveText : MoveText,
        bEnemy ? EnemyMovementImage : MovementImage);
    L.Rule(Card, 16, 665-Lift, 292, 1);
    if (SkaldChampions::Enabled()) {
      const int32 Side=bEnemy ? 1 : 0;
      ChampionName[Side]=L.Text(TEXT(""),16);
      if (HasIllustrations) {
        auto* Icon=L.Make<UImage>();
        LionIcon[Side]=Icon;
        L.Place(Card,Icon,16,557,34,34);
        Icon->SetVisibility(ESlateVisibility::Hidden);
      }
      L.Fit(Card,ChampionName[Side].Get(),(HasIllustrations) ? 54 : 15,559,(HasIllustrations) ? 255 : 294,32);
      auto* Scroll=L.Make<UScrollBox>();
      Scroll->SetAllowRightClickDragScrolling(false);
      Scroll->SetAlwaysShowScrollbar(true);
      L.Place(Card,Scroll,20,594,284,145);
      auto* Copy=L.Text(TEXT(""),14);
      Copy->SetJustification(ETextJustify::Left);
      Copy->SetAutoWrapText(true);
      Scroll->AddChild(Copy);
      ChampionScroll[Side]=Scroll;
      ChampionText[Side]=Copy;
      ChampionMask[Side]=-1;
    } else {
      L.Place(Card, bEnemy ? EnemyPassiveAbilityIcon : PassiveAbilityIcon, 18, 680, 48, 48);
    }
    if (!SkaldChampions::Enabled() && bEnemy) {
      L.StyleText(EnemyAbilityText, 15);
      L.Fit(Card, EnemyAbilityText, 72, 673, 234, 64);
    } else if (!SkaldChampions::Enabled()) {
      CompactAbilities = L.Text(TEXT(""), 15);
      CompactAbilities->SetAutoWrapText(true);
      auto *AbilityList = L.Make<UScrollBox>();
      AbilityList->SetAllowRightClickDragScrolling(false);
      L.Place(Card, AbilityList, 72, 670, 234, 76);
      AbilityList->AddChild(CompactAbilities.Get());
    }
    auto *Dismiss = L.Command(Card, L.Make<UButton>(), TEXT("Esc   Close"),
                              80, 750, 164, 44);
    Dismiss->OnClicked.AddDynamic(this, &UBattleHUDWidget::CloseCompactSheet);
    return Card;
  };
  CompactFriendlySheet = Sheet(false);
  CompactEnemySheet = Sheet(true);

  // The native row has a known width and no fixed-size designer backdrop.
  LockedInFighterEntryClass = ULockedInFighterEntryWidget::StaticClass();
  auto RosterPanel = [&](bool bEnemy, UScrollBox *&List) {
    if (!List) List = L.Make<UScrollBox>();
    List->SetOrientation(Orient_Vertical);
    List->SetAllowRightClickDragScrolling(false);
    List->SetVisibility(ESlateVisibility::Visible);
    auto *Panel = L.Panel(Board, 0, 0, 326, 548, 2);
    AnchorControl(Panel, bEnemy ? 1.f : 0.f, 0.f, bEnemy ? -6.f : 6.f, 68);
    L.Rule(Panel, 16, 12, 294, 38, bEnemy ? FLinearColor(.22f,.013f,.007f)
                                         : FLinearColor(.012f,.055f,.16f));
    L.Fit(Panel, L.Text(bEnemy ? TEXT("OPPONENTS") : TEXT("ALLIES"), 17),
          24, 13, 278, 36);
    L.Place(Panel, List, 13, 58, 300, 474);
    Panel->SetVisibility(Gone);
    return Panel;
  };
  CompactRoster = RosterPanel(false, ScrollBox_LockedInFightersList);
  OpponentRoster = RosterPanel(true, ScrollBox_EnemyLockedInFightersList);
  auto *Toggle = L.Command(Board, L.Make<UButton>(), TEXT("Rosters"), 0, 0, 116, 54);
  AnchorControl(Toggle, 0, 1, 10, -34);
  Toggle->OnClicked.AddDynamic(this, &UBattleHUDWidget::ToggleCompactRoster);
  auto* Tray = L.Panel(Board,0,0,654,125,5);
  KitPanel = Tray;
  AnchorControl(Tray,.5f,0,0,143);
  KitTitle = L.Text(TEXT(""),17);
  KitDetail = L.Text(TEXT(""),14);
  KitHint = L.Text(TEXT(""),13);
  KitDetail->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",14));
  KitHint->SetFont(FCoreStyle::GetDefaultFontStyle("Regular",13));
  L.Fit(Tray,KitTitle.Get(),79,7,551,25);
  L.Fit(Tray,KitDetail.Get(),79,32,551,21);
  L.Fit(Tray,KitHint.Get(),79,53,551,20);
  // Seven by seven heraldic silhouettes, in discovery-table order.
  static const uint8 Marks[][7] = {
    {8,73,107,127,62,34,62},{3,7,14,92,56,20,34},{54,127,127,62,28,8,0},
    {42,106,126,127,62,28,28},{65,34,20,8,28,42,8},{65,34,28,34,42,34,28},
    {8,28,62,34,34,34,28},{99,119,127,62,54,28,28},{12,108,111,99,120,30,0},
    {65,34,20,8,20,42,20}
  };
  for (int32 I=0; I<10; ++I) {
    auto* Glyph = L.Make<UCanvasPanel>();
    L.Place(Tray,Glyph,25,16,49,49);
    KitGlyphs.Add(Glyph);
    const FLinearColor Ink = I<3 ? FLinearColor(1,.62f,.14f) : FLinearColor(.72f,.82f,.91f);
    for (int32 Y=0; Y<7; ++Y)
      for (int32 X=0; X<7; ++X)
        if (Marks[I][Y] & (64>>X)) L.Rule(Glyph,X*6,Y*6,6,6,Ink);
    auto* DropLabel = L.Text(TEXT(""),14);
    DropLabel->SetColorAndOpacity(FSlateColor(Ink));
    auto* Pin = L.Place(Root,DropLabel,0,0,190,26,1);
    Pin->SetAlignment(FVector2D(.5f,1.f));
    DropLabel->SetVisibility(Gone);
    KitMarkers.Add(DropLabel);
  }
  for (int32 I=0; I<6; ++I) {
    auto* Action = L.Make<UButton>();
    L.Skin(Action,60);
    L.Place(Tray,Action,12+I*105,76,102,39);
    auto* Caption = L.Text(TEXT(""),12);
    Caption->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",13));
    L.FillButton(Action,Caption);
    KitButtons.Add(Action);
    KitCaptions.Add(Caption);
  }
  KitButtons[0]->OnClicked.AddDynamic(this,&UBattleHUDWidget::NextKit);
  KitButtons[1]->OnClicked.AddDynamic(this,&UBattleHUDWidget::MoveKit);
  KitButtons[2]->OnClicked.AddDynamic(this,&UBattleHUDWidget::EnableKit);
  KitButtons[3]->OnClicked.AddDynamic(this,&UBattleHUDWidget::ConfirmKit);
  KitButtons[4]->OnClicked.AddDynamic(this,&UBattleHUDWidget::HoldKit);
  KitButtons[5]->OnClicked.AddDynamic(this,&UBattleHUDWidget::ReserveKit);
  Tray->SetVisibility(Gone);
  SyncCompactLayout();
}

void UBattleHUDWidget::WithdrawActive() {
  if (IsBattleOrderPickerOpen()) return;
  auto* Unit=ActiveLockedInFighter.Get();
  auto* PC=Cast<ASkaldPlayerController>(GetOwningPlayer());
  if (Unit && PC) PC->ServerExecuteTacticalCommand(Unit,EBattleCommandMode::Withdraw,FIntPoint::ZeroValue,nullptr);
}

void UBattleHUDWidget::SyncCompactLayout() {
  using namespace SkaldCompact;
  AFighterPawn *Friendly = DisplayedFriendlyStatFighter.Get();
  AFighterPawn *Opponent = DisplayedEnemyStatFighter.Get();
  const bool bInspectEnemy = Opponent && Opponent == BoundFighter &&
                             !bBoundFighterIsFriendly && Opponent->IsAlive();
  AFighterPawn *Unit = bInspectEnemy ? Opponent : Friendly;
  if (SupportKey.IsValid() && FuryKey.IsValid()) {
    auto* ActorUnit=ActiveLockedInFighter.Get();
    const auto* LocalPC=Cast<ASkaldPlayerController>(GetOwningPlayer());
    const bool Ready=ActorUnit && ActorUnit->IsAlive() && ActorUnit->IsCurrentlyActive() &&
        ActorUnit->OrderStamp.IsValid() && LocalPC && LocalPC->IsFriendlyFighter(ActorUnit) &&
        !OpenClash.IsValid() && !LocalPC->IsRollOnScreen() && !ActorUnit->IsResolvingQueuedAttack();
    const bool Viewing=Ready && OrderSource.Get()==ActorUnit && ShownOrderStamp==ActorUnit->OrderStamp;
    if (!Viewing && ShownOrderStamp.IsValid()) CloseOrders();
    SupportKey->SetVisibility(Ready && !Viewing && ActorUnit->SupportOrder()!=SkaldOrders::Kind::None ?
        ESlateVisibility::Visible : Gone);
    PursuitKey->SetVisibility(Ready && !Viewing && !ActorUnit->IsEngaged() &&
        (ActorUnit->LionFlags & SkaldOrders::Pursuit) ? ESlateVisibility::Visible : Gone);
    FuryKey->SetVisibility(Ready && !Viewing && (ActorUnit->LionFlags & SkaldOrders::FuryReady) ?
        ESlateVisibility::Visible : Gone);
  }
  FString ExitHint;
  if (WithdrawCommand) {
    auto* State=GetWorld()?GetWorld()->GetGameState<ASkaldGameState>():nullptr;
    const auto* Payload=State?&State->GetActiveBattlePayload():nullptr;
    const bool Show=Payload && (!ActivateButton || !ActivateButton->IsVisible()) && IsValid(Unit) && !bInspectEnemy && Unit==ActiveLockedInFighter.Get() &&
      Unit->IsCurrentlyActive() && Unit->GetActionsRemaining()>0 && Unit->AtBattleEdge() &&
      (Unit->bIsAttacker ? !Payload->bRevolt : Payload->Refuge.Site>0 && !Unit->bCapitalGarrison);
    WithdrawCommand->SetVisibility(Show ? ESlateVisibility::Visible : Gone);
    if (Show) {
      const int32 Free=Payload->Refuge.Capacity-State->RetreatPointsUsed;
      const bool Full=!Unit->bIsAttacker && Free<Unit->Stats.ArmyCost;
      WithdrawCommand->SetIsEnabled(!Full && !Unit->IsMoving() && Unit->CanBreakAway() && !Unit->ActorHasTag(TEXT("KnockedDown")) && !Unit->IsResolvingQueuedAttack());
      if (Unit->ActorHasTag(TEXT("KnockedDown"))) ExitHint=TEXT("Stand up before withdrawing");
      else if (!Unit->CanBreakAway()) ExitHint=TEXT("Disengage before withdrawing");
      else if (Full) ExitHint=TEXT("Not enough capacity for this fighter");
      else if (!Unit->bIsAttacker) ExitHint=FString::Printf(TEXT("Withdraw to %s   /   %d pts available   /   1 action"),
          *Payload->Refuge.Name,Free);
      else ExitHint=Payload->bOceanLanding ? TEXT("Withdraw to fleet   /   1 action") :
          TEXT("Return to origin   /   1 action");
    }
  }
  SyncKit(Unit);
  // Preserve the live command slots. Inspection and idle states use the
  // same space for tactical information instead of repeating the stat rail.
  auto Visible = [](const UWidget *Control) {
    return Control && Control->GetVisibility() != Gone &&
           Control->GetVisibility() != ESlateVisibility::Hidden;
  };
  const bool bInspect = IsValid(Unit) && Unit->IsAlive() &&
      !Visible(MoveButton) && !Visible(DisengageButton) && !Visible(AttackButton);
  TacticalSummary->SetVisibility(bInspect ? Passive : Gone);
  TacticalBadge->SetVisibility(bInspect && !Visible(EndTurnButton) ? Passive : Gone);

  const bool bAsyncPortraits = SkaldArmies::Enabled();
  auto ReadyPortrait = [](AFighterPawn *Pawn) -> UTexture2D* {
      auto* Texture = Pawn ? Pawn->FighterPortrait.Get() : nullptr;
#if WITH_EDITOR
      if (Texture && Texture->IsCompiling()) Texture=nullptr;
#endif
      return Texture && Texture->GetResource() ? Texture : nullptr;
  };
  auto PaintPortrait = [](UImage *Dest, UTexture2D *Texture) {
    if (!Dest) return;
    if (Dest->GetBrush().GetResourceObject() != Texture) {
      Dest->SetBrushFromTexture(Texture);
    }
    Dest->SetColorAndOpacity(Texture ? FLinearColor::White : FLinearColor(.44f,.27f,.10f));
    Dest->SetVisibility(Passive);
  };
  auto SyncPortrait = [&](UButton *Button, UImage *Dest, UImage *Source, AFighterPawn *Pawn) {
    Button->SetVisibility(Pawn ? ESlateVisibility::Visible : Gone);
    if (!Pawn) return;
    auto *Texture = bAsyncPortraits ? ReadyPortrait(Pawn) : Source && Source->IsVisible()
        ? Cast<UTexture2D>(Source->GetBrush().GetResourceObject()) : nullptr;
    PaintPortrait(Dest, Texture);
  };
  if (bAsyncPortraits) {
    PaintPortrait(FighterImage, ReadyPortrait(DisplayedFriendlyStatFighter.Get()));
    PaintPortrait(EnemyFighterImage, ReadyPortrait(DisplayedEnemyStatFighter.Get()));
  }
  SyncPortrait(CompactFriendlyButton.Get(), CompactPortrait.Get(), bInspectEnemy ? EnemyFighterImage : FighterImage, Unit);
  SyncPortrait(CompactEnemyButton.Get(), CompactEnemyPortrait.Get(), EnemyFighterImage, bInspectEnemy ? nullptr : Opponent);
  if (!Opponent) CompactEnemySheet->SetVisibility(Gone);
  if (!Friendly || bInspectEnemy) CompactFriendlySheet->SetVisibility(Gone);
  const bool bSheet = CompactFriendlySheet->IsVisible() || CompactEnemySheet->IsVisible();
  OpponentRoster->SetVisibility(CompactRoster->IsVisible() && !bSheet ? Children : Gone);
  UpdateRangePreview(Unit, bInspectEnemy ? nullptr : Opponent);

  // Use the existing HUD refresh after layout and on window/DPI changes.
  // The opponent portrait stays in the commands group even when collapsed.
  auto *Commands = CompactEnemyButton->GetParent();
  auto *Board = CompactFriendlySheet->GetParent();
  auto *Size = Board ? Cast<USizeBox>(Board->GetParent()) : nullptr;
  // Stat caches can still hold the last combatants after deselection.
  // The roll prompts and roster toggle are siblings and stay available.
  if (Commands) {
    const bool bSelected = IsValid(BoundFighter) && BoundFighter->IsAlive();
    Commands->SetVisibility(bSelected ? Children : Gone);
    if (!bSelected && bSheet) CloseCompactSheet();
  }
  auto *DockAnchor = Commands ? Commands->GetParent() : nullptr;
  if (Size && DockAnchor) {
    const FVector2D Extent = GetCachedGeometry().GetLocalSize();
    const FViewportLayout Layout(Extent.X, Extent.Y,
        CompactFriendlySheet->IsVisible() || CompactEnemySheet->IsVisible());
    if (!FMath::IsNearlyEqual(Size->GetWidthOverride(), Layout.Width, .01f))
      Size->SetWidthOverride(Layout.Width);
    if (!FMath::IsNearlyEqual(Size->GetHeightOverride(), Layout.Height, .01f))
      Size->SetHeightOverride(Layout.Height);
    if (auto *Cell = Cast<UCanvasPanelSlot>(DockAnchor->Slot)) {
      // Extra 96 units at the right hold the opposing portrait.
      const FVector2D Position(Layout.DockOffset - 48.f, -6.f);
      if (!Cell->GetPosition().Equals(Position, .01)) Cell->SetPosition(Position);
    }
  }

  auto Write = [](UTextBlock *Field, const FString &Value) {
    if (Field->GetText().ToString() != Value) Field->SetText(FText::FromString(Value));
  };
  const bool bHasUnit = IsValid(Unit) && Unit->IsAlive();
  StatRail->SetVisibility(bHasUnit ? Passive : Gone);
  if (bHasUnit) {
    if (bInspect) {
      AFighterPawn *Source = ActiveLockedInFighter.Get();
      const bool bMatch = bInspectEnemy && IsValid(Source) && Source->IsAlive() &&
          Source->bIsAttacker != Unit->bIsAttacker && Source->Stats.AttackDice > 0;
      const bool bActive = Unit == Source || Unit == ActiveEnemyLockedInFighter.Get();
      const bool bSpent = !bActive && Unit->HasActivatedThisRound();
      FString Title = bInspectEnemy ? TEXT("ENEMY") : TEXT("ALLY");
      Title += bActive ? TEXT("    /    ACTIVE") : bSpent ? TEXT("    /    SPENT") : TEXT("    /    READY");
      TacticalTitle->SetColorAndOpacity(FSlateColor(bInspectEnemy ?
          FLinearColor(1.f,.49f,.32f) : FLinearColor(.49f,.80f,1.f)));
      FString Detail = Unit->GetBattleEffectSummary();
      FString BadgeText = TEXT("CRITICAL");
      FString Value = FString::Printf(TEXT("%d+"), FMath::Clamp(Unit->GetCriticalHitThreshold(),1,6));
      if (bMatch && SkaldWar::Enabled()) {
        const auto Order=SkaldWar::Resolve(Source,Unit);
        Detail=Order.Describe();
        const auto Attack=Order.Apply(Source->KitDisplayStats(),Source->GetFighterId());
        const auto Guard=Order.Guard(Unit->KitDisplayStats(Order.Melee()));
        Title=FString::Printf(TEXT("POW %d   /   ARM %d   /   %d DICE"), Attack.Strength,Guard.Defence,Attack.AttackDice);
        BadgeText=Order.Legal() ? TEXT("TO HIT") : TEXT("ATTACK");
        Value=Order.Legal() ? FString::Printf(TEXT("%d+"), AFighterPawn::HitTarget(Attack,Guard,Source->GetCriticalHitThreshold())) : FString(TEXT("Blocked"));
      } else if (bMatch) {
        const int32 Distance = Source->GetFootprintDistanceToFighter(Unit);
        const auto AttackStats = Source->KitDisplayStats();
        const auto GuardStats = Unit->KitDisplayStats(Source->GetAttackType()==EFighterAttackType::Melee);
        const int32 Hit = AFighterPawn::HitTarget(AttackStats, GuardStats, Source->GetCriticalHitThreshold());
        auto *Grid = FindGridOverlay();
        const bool bTooFar = Distance > Source->FateRange();
        const bool bBlocked = !bTooFar && Grid &&
            !Source->HasLineOfSightToFighter(Unit, Source->FateRange(), Grid);
        BadgeText = bTooFar ? TEXT("TOO FAR") : bBlocked ? TEXT("SIGHT") : TEXT("HIT / DIE");
        Value = bTooFar ? FString::Printf(TEXT("%d tiles"), Distance) :
            bBlocked ? FString(TEXT("Blocked")) :
            FString::Printf(TEXT("%d+   %d%%"), Hit, FMath::RoundToInt((7-Hit)*100.f/6.f));
        if (Visible(EndTurnButton)) Title = FString(TEXT("ENEMY    /    ")) + BadgeText + TEXT("  ") + Value;
        if (Detail.IsEmpty()) Detail = FString::Printf(TEXT("%s    /    %d tiles"),
            *SkaldArmies::Name(Source->GetFighterId()).ToString(), Distance);
      }
      if (Detail.IsEmpty()) {
        if (Unit->IsEngaged()) Detail = TEXT("Engaged in melee");
        else if (Unit->IsAwaitingPhysicalAttackRoll()) Detail = TEXT("Attack roll pending");
        else if (bSpent) Detail = TEXT("Acts again next round");
        else if (!bInspectEnemy && Visible(ActivateButton)) Detail = TEXT("Activate to give orders");
        else Detail = Unit->FateRange() > 1 ? TEXT("Ranged    /    Unengaged") : TEXT("Melee    /    Unengaged");
      }
      if (SkaldChampions::Enabled() && !bMatch) {
        if (const auto* Profile=SkaldChampions::Find(TCHAR_TO_UTF8(*Unit->GetFighterId().ToString())))
          Title=FString::Printf(TEXT("%s   /   %s"),Unit->ChampionAwards ? TEXT("UNLOCKED") : TEXT("LOCKED"),UTF8_TO_TCHAR(Profile->Name));
      }
      Write(TacticalTitle.Get(), Title);
      Write(TacticalDetail.Get(), Detail);
      Write(BadgeLabel.Get(), BadgeText);
      Write(BadgeValue.Get(), Value);
    }
    const auto Values = Unit->KitDisplayStats();
    const int32 Stats[] = {int32(Values.Strength), int32(Values.Defence), SkaldChampions::Enabled() ? Unit->NormalAllowance() : int32(Values.Movement),
                           int32(Values.AttackRange), int32(Values.AttackDice), int32(Values.AttackDamage),
                           int32(Values.AttackDamage + Values.CriticalBonusDamage)};
    for (int32 I = 0; I < QuickStatValues.Num(); ++I)
      if (auto *Number = QuickStatValues[I].Get()) Write(Number, FString::FromInt(Stats[I]));
  }
  FString Hint;
  MoveRibbon.Reset();
  MarchBase.Reset();
  if (!IsBattleOrderPickerOpen() && !bOrbitPressed && CanUseBattlePointer()) {
    if (auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer())) {
      Hint = PC->GetBattleCommandHint(BattleSurface.IsValid() && BattleSurface->IsHovered(),MoveRibbon,MarchBase);
    }
  }
  if (const auto* OwnerPC=Cast<ASkaldPlayerController>(GetOwningPlayer()); OwnerPC && GetWorld()) {
    const double Now=GetWorld()->GetTimeSeconds();
    const bool Busy=OwnerPC->IsRollOnScreen() || bDiceResolutionActive || OpenClash.IsValid() ||
        IsBattleOrderPickerOpen();
    if (Busy) { MoveRibbon.Reset(); MarchBase.Reset(); }
    if (PulsePanel.IsValid() && PulseText.IsValid()) {
      if (Busy) PulseStart=-1.;
      if (PulseStart>=0. && Now-PulseStart>=2. && BattlePulses.Num()) {
        BattlePulses.RemoveAt(0);
        PulseStart=-1.;
      }
      const bool ShowPulse=!Busy && !BattlePulses.IsEmpty();
      PulsePanel->SetVisibility(ShowPulse ? Passive : Gone);
      if (ShowPulse) {
        if (PulseStart<0.) PulseStart=Now;
        const auto& Item=BattlePulses[0];
        const double Age=Now-PulseStart;
        if (Item.Value && Age<.32)
          Write(PulseText.Get(),FString::Printf(TEXT("D6    %d"),1+int32(Age*26.)%6));
        else Write(PulseText.Get(),Item.Value ? FString::Printf(TEXT("D6   %d     |     %s"),Item.Value,*Item.Key) : Item.Key);
      }
    }
    if (OpenClash.IsValid() && !ClashSource.IsValid()) DismissClash(OpenClash);
    if (ClashPanel.IsValid() && OpenClash.IsValid()) {
      ClashPanel->SetVisibility(OwnerPC->IsRollOnScreen() ? Gone : Children);
#if WITH_DEV_AUTOMATION_TESTS
      FString CapturePrefix;
      if (!OwnerPC->IsRollOnScreen() && FParse::Param(FCommandLine::Get(),TEXT("SkaldCaptureClash")) &&
          FParse::Value(FCommandLine::Get(),TEXT("SkaldDiceCapture="),CapturePrefix)) {
        const FString Capture=CapturePrefix+TEXT("-Clash.png");
        if (IFileManager::Get().FileExists(*Capture)) AcceptClash();
        else if (!FScreenshotRequest::IsScreenshotRequested())
          FScreenshotRequest::RequestScreenshot(Capture,true,false);
      }
#endif
    }
    if (!Busy && Hint.IsEmpty()) {
      if (!UnlockQueue.IsEmpty() && Now>=ChampionNoticeUntil) {
        ChampionNotice=UnlockQueue[0];
        UnlockQueue.RemoveAt(0);
        ChampionNoticeUntil=Now+3.5;
      }
      if (Now<ChampionNoticeUntil) Hint=ChampionNotice;
    }
  }
  if (Hint.IsEmpty() && GetWorld() && GetWorld()->GetTimeSeconds()<KitNoticeUntil)
    Hint = LastKitNotice;
  if (!IsBattleOrderPickerOpen() && !ExitHint.IsEmpty() && (Hint.IsEmpty() || WithdrawCommand->IsHovered())) Hint=ExitHint;
  CommandHintPanel->SetVisibility(Hint.IsEmpty() ? Gone : Passive);
  if (!Hint.IsEmpty()) Write(CommandHintText.Get(), Hint);
  UTextBlock *NameSource = bInspectEnemy ? EnemyFighterNameText : FighterNameText;
  Write(CompactName.Get(), !Unit ? FString() : NameSource && !NameSource->GetText().IsEmpty()
      ? NameSource->GetText().ToString() : SkaldArmies::Name(Unit->GetFighterId()).ToString());
  UTextBlock *HPSource = bInspectEnemy ? EnemyHealthText : HealthText;
  const FString HP = HPSource ? HPSource->GetText().ToString()
                             : Unit ? FString::FromInt(Unit->Stats.Health) : FString();
  const int32 MaxHP = Unit ? Unit->GetMaxHealth() : 0;
  Write(CompactHealth.Get(), !Unit ? FString() : MaxHP > 0
          ? FString::Printf(TEXT("%s / %d HP"), *HP, MaxHP) : HP + TEXT(" HP"));
  const float Ratio = MaxHP > 0 ? FMath::Clamp(FCString::Atof(*HP) / MaxHP, 0.f, 1.f) : 0.f;
  if (CompactHealthFill->GetRenderTransform().Scale.X != Ratio) {
    CompactHealthFill->SetRenderScale(FVector2D(Ratio, 1));
  }
  const int32 Remaining = Unit ? Unit->ActionsRemaining : 0;
  Write(CompactActions.Get(), !Unit ? FString() : Remaining == 1
      ? FString(TEXT("1 Action")) : FString::Printf(TEXT("%d Actions"), Remaining));
  if (SkaldChampions::Enabled() && bSheet) {
    const int32 Side=CompactEnemySheet->IsVisible() ? 1 : 0;
    AFighterPawn* Subject=Side ? Opponent : Friendly;
    if (!IsValid(Subject) || !ChampionName[Side].IsValid() || !ChampionText[Side].IsValid() ||
        !ChampionScroll[Side].IsValid()) return;
    const int32 Mask=Subject->ChampionAwards;
    const bool Same=ChampionSubject[Side].Get()==Subject && ChampionMask[Side]==Mask;
    if (Same && LionStatus[Side]==Subject->LionFlags) return;
    LionStatus[Side]=Subject->LionFlags;
    ChampionSubject[Side]=Subject;
    ChampionMask[Side]=Mask;
    const FString Key=Subject->GetFighterId().ToString();
    const auto* Profile=SkaldChampions::Find(TCHAR_TO_UTF8(*Key));
    const int32 Tile=SkaldWood::Profile(TCHAR_TO_UTF8(*Key));
    if (auto* Icon=LionIcon[Side].Get()) {
      Icon->SetVisibility(ESlateVisibility::Hidden);
      if (Profile && Tile >= 0) {
        const bool Lion = Tile < 24;
        auto& Atlas = Lion ? LionAtlas : (Tile >= 37 ? WoodAtlas : RuneAtlas);
        if (!Atlas) {
          const TCHAR* File = Lion ? TEXT("SkaldLionIron.png") :
              (Tile >= 37 ? TEXT("SkaldOmenwood.png") : TEXT("SkaldRunebound.png"));
          const FString Path = FPaths::ProjectContentDir()/TEXT("SkaldHUD")/File;
          if (FPaths::FileExists(Path)) {
            auto* Texture = FImageUtils::ImportFileAsTexture2D(Path);
            if (Texture && (Lion ? Texture->GetSizeX()==1536 && Texture->GetSizeY()==1024 :
                                  Texture->GetSizeX()==Texture->GetSizeY())) {
              Atlas = Texture;
              UE_LOG(LogTemp, Log, TEXT("[CombatArt] Loaded %s for %s"), File, *Key);
            }
          }
        }
      }
      auto* SquareAtlas=Tile>=37 ? WoodAtlas.Get() : RuneAtlas.Get();
      if (SquareAtlas && Tile>=25 && Profile) {
        const int32 Index=Tile-(Tile>=37 ? 37 : 25);
        FSlateBrush IconBrush;
        IconBrush.SetResourceObject(SquareAtlas);
        const FVector2D UV((Index%4)*.25,(Index/4)*.25);
        IconBrush.SetUVRegion(FBox2D(UV+FVector2D(.003,.003),UV+FVector2D(.247,.247)));
        Icon->SetBrush(IconBrush);
        Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
      } else if (LionAtlas && Tile>=0 && Tile<24 && Profile) {
        FSlateBrush ImageBrush;
        ImageBrush.SetResourceObject(LionAtlas.Get());
        const FVector2D UV((Tile%6)/6.,(Tile/6)/4.);
        const FVector2D Inset(5./1536.,5./1024.);
        ImageBrush.SetUVRegion(FBox2D(UV+Inset,UV+FVector2D(1./6.,.25)-Inset));
        Icon->SetBrush(ImageBrush);
        Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
      }
    }
    if (!Profile) {
      ChampionMask[Side]=-1;
      Write(ChampionName[Side].Get(),TEXT("Awaiting fighter"));
      Write(ChampionText[Side].Get(),FString());
      return;
    }
    auto* Header=ChampionName[Side].Get();
    Header->SetColorAndOpacity(FSlateColor(Mask ? FLinearColor(.49f,1.f,.7f) : FLinearColor(1.f,.81f,.46f)));
    Write(Header,UTF8_TO_TCHAR(Profile->Name));
    TArray<FString> Earned;
    for (int32 I=0;I<9;++I)
      if (Mask & (1<<I)) Earned.Add(UTF8_TO_TCHAR(SkaldChampions::Names[I]));
    FString Body=Mask ? TEXT("Unlocked.") : TEXT("Locked. Earn one eligible feat.");
    if (!Earned.IsEmpty()) Body+=TEXT("\n")+FString::Join(Earned,TEXT("  /  "));
    const int32 Flags=Subject->LionFlags;
    if (Flags & SkaldLion::Broken) Body+=TEXT("\nBreak Line   -1 ARM until round end");
    if (Tile>0 && Tile<=11) Body+=(Flags & SkaldClash::DisciplineSpent)
      ? TEXT("\nSteadfast Discipline   /   Spent") : TEXT("\nSteadfast Discipline   /   Ready");
    if (Tile>=37) {
      Body+=(Flags&SkaldClash::DisciplineSpent) ? TEXT("\nElven Precision   /   Spent") : TEXT("\nElven Precision   /   Ready");
      if (SkaldWood::Agile(Tile)) Body+=TEXT("\nElven Agility   /   Disengage 3+");
    }
    if (Flags&SkaldWood::Guard) Body+=TEXT("\nFlowing Guard   +1 melee ARM");
    if (Flags&SkaldWood::Veil) Body+=TEXT("\nVeil of Stars   ranged cover");
    if (Flags&SkaldWood::Roots) Body+=TEXT("\nGrasping Roots   -2 MOV");
    if (Flags&SkaldWood::Wind) Body+=TEXT("\nLifewind   +2 normal Move");
    if (Flags&SkaldWood::Momentum) Body+=TEXT("\nMounted Momentum   +1 melee die");
    if (Flags&SkaldWood::Song) Body+=TEXT("\nSong of the Hunt   reroll ready");
    if (Tile>=25 && Tile<37) Body+=(Flags&SkaldRune::Fortitude) ? TEXT("\nAncestral Fortitude   /   Spent") : TEXT("\nAncestral Fortitude   /   Ready");
    if (Flags&SkaldRune::Stance) Body+=TEXT("\nIron Stance   +1 ARM");
    if (Flags&SkaldRune::Aegis) Body+=TEXT("\nRune of Aegis   +1 ARM");
    if (Flags&SkaldRune::Stone) Body+=TEXT("\nWardstone   next hit reduced");
    if (Flags&SkaldRune::Call) Body+=TEXT("\nAncestors   +1 ARM vs enemy");
    if (Flags&SkaldRune::Hammer) Body+=TEXT("\nHammerfall   -1 POW");
    if (Flags&SkaldRune::Tusk) Body+=TEXT("\nTusked Impact   -1 ARM");
    const bool Optional=Tile==39 || Tile==40 || Tile==42 || Tile==43 || Tile==45 || Tile==47 || Tile==27 || Tile==28 || Tile==29 || Tile==31 || Tile==34 || Tile==35 || Tile==5 || Tile==6 || Tile==18 || Tile==20 || Tile==11 || Tile==22 || Tile==23 || Tile==2 || Tile==3 || Tile==7 || Tile==17;
    if (Flags & SkaldOrders::Mended) Body+=TEXT("\nMend received this round");
    if (Flags & SkaldOrders::SupportSpent) Body+=TEXT("\nSupport action spent");
    else if (Key.EndsWith(TEXT("-10"))) Body+=TEXT("\nMend    /    1 action, 3 inches");
    else if (Key.EndsWith(TEXT("-11"))) Body+=TEXT("\nInspire    /    1 action, 3 inches");
    if (Flags & SkaldOrders::Inspired) Body+=(Flags & SkaldOrders::ExtraDie) ?
        TEXT("\nInspired    +1 attack die") : TEXT("\nInspire die spent");
    if (Flags & SkaldOrders::Courage) Body+=TEXT("\nCourage    +1 melee POW");
    if (Flags & SkaldOrders::Rhythm) Body+=TEXT("\nRhythm    next melee attack");
    if (Flags & SkaldOrders::Pursuit) Body+=TEXT("\nSavage Pursuit    free move earned");
    if (Flags & SkaldOrders::FuryReady) Body+=TEXT("\nBlood Fury    free attack ready");
    if (Tile<25 && !SkaldLion::Live(Tile)) Body+=TEXT("\nEffect preview only.\n\n");
    else if (!Mask) Body+=Optional ? TEXT("\nOptional after unlock.\n\n") : TEXT("\nAutomatic after unlock.\n\n");
    else if (Optional && !(Flags & SkaldLion::Used)) Body+=TEXT("\nChoose when eligible.\n\n");
    else if (Flags & SkaldOrders::Pursuit) Body+=TEXT("\nUse when unengaged this activation.\n\n");
    else if (Flags & SkaldLion::Used) Body+=TEXT("\nUsed this round.\n\n");
    else if (Tile==8 || Tile==9 || Tile==32 || Tile==33 || Tile==38 || Tile==41 || Tile==44) Body+=(Flags & SkaldLion::TravelReady)
      ? TEXT("\nReady for the next melee attack.\n\n") : TEXT("\nMovement required this activation.\n\n");
    else Body+=TEXT("\nAutomatic when eligible.\n\n");
    Body+=UTF8_TO_TCHAR(Profile->Rules);
    Body+=TEXT("\n\nBATTLE FEATS\nFirst Blood — Deal the first eligible enemy HP loss.\nKill Shot — Kill an enemy.\nCritical Strike — Roll a final natural six.\nSurvive the Blow — Take zero damage after enemy hit rolls.\nPrecision — Hit with every die of a full attack.\nHold the Line — Siege objectives only (pending).");
    if (SkaldChampions::Mage(TCHAR_TO_UTF8(*Key)))
      Body+=TEXT("\nArcane Focus — Hit an enemy with a spell at printed maximum range.");
    Write(ChampionText[Side].Get(),Body);
    if (!Same) ChampionScroll[Side]->ScrollToStart();
  } else if (CompactFriendlySheet->IsVisible() && CompactAbilities.IsValid()) {
    TArray<FString> Names;
    if (!PassiveAbilityDefinition.AbilityName.IsEmpty()) {
      Names.Add(PassiveAbilityDefinition.AbilityName.ToString());
    }
    for (const auto &Entry : AbilitySlotDefinitions) {
      Names.Add(Entry.Definition.AbilityName.ToString());
    }
    Write(CompactAbilities.Get(), FString::Join(Names, TEXT("\n")));
  }
}

void UBattleHUDWidget::CloseCompactSheet() {
  if (CompactFriendlySheet.IsValid()) CompactFriendlySheet->SetVisibility(ESlateVisibility::Collapsed);
  if (CompactEnemySheet.IsValid()) CompactEnemySheet->SetVisibility(ESlateVisibility::Collapsed);
}

void UBattleHUDWidget::ToggleFriendlySheet() {
  if (BoundFighter && !bBoundFighterIsFriendly && DisplayedEnemyStatFighter.Get() == BoundFighter) {
    ToggleEnemySheet();
    return;
  }
  const bool Open = !CompactFriendlySheet->IsVisible();
  CloseCompactSheet();
  if (Open && DisplayedFriendlyStatFighter.IsValid()) {
    CompactFriendlySheet->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    SyncCompactLayout();
  }
}

void UBattleHUDWidget::ToggleEnemySheet() {
  const bool Open = !CompactEnemySheet->IsVisible();
  CloseCompactSheet();
  if (Open && DisplayedEnemyStatFighter.IsValid()) {
    CompactEnemySheet->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    SyncCompactLayout();
  }
}

void UBattleHUDWidget::ToggleCompactRoster() {
  const bool bOpen = !CompactRoster->IsVisible();
  if (bOpen) CloseCompactSheet();
  CompactRoster->SetVisibility(bOpen ? SkaldCompact::Children : SkaldCompact::Gone);
  OpponentRoster->SetVisibility(CompactRoster->GetVisibility());
}

FReply UBattleHUDWidget::NativeOnPreviewKeyDown(const FGeometry &Geometry,
                                               const FKeyEvent &Event) {
  if (Event.GetKey() == EKeys::Escape && CompactFriendlySheet.IsValid()) {
    if (CompactFriendlySheet->IsVisible() || CompactEnemySheet->IsVisible()) {
      CloseCompactSheet();
      return FReply::Handled();
    }
    if (CompactRoster.IsValid() && CompactRoster->IsVisible()) {
      ToggleCompactRoster();
      return FReply::Handled();
    }
  }
  return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void ULockedInFighterEntryWidget::BuildCompactRow(bool bOpponent) {
  using namespace SkaldCompact;
  if (!WidgetTree) return;
  NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
  SkaldCompact::FLayout L{WidgetTree, FSlateBrush(), NameText->GetFont(), nullptr};
  auto *Row = L.Make<USizeBox>();
  WidgetTree->RootWidget = Row;
  Row->SetHeightOverride(78);
  Row->SetVisibility(Children);
  ClickButton = L.Make<UButton>();
  Row->SetContent(ClickButton);
  ClickButton->SetBackgroundColor(bOpponent ? FLinearColor(.28f,.06f,.035f)
                                           : FLinearColor(.035f,.10f,.22f));
  auto *Face = L.Make<UCanvasPanel>();
  Face->SetVisibility(Passive);
  L.FillButton(ClickButton, Face);
  PortraitImage = L.Make<UImage>();
  L.Place(Face, PortraitImage, 8, 8, 54, 54);
  L.StyleText(NameText, 14);
  L.Fit(Face, NameText, 68, 6, 198, 28);
  HealthProgress = L.Make<UProgressBar>();
  HealthProgress->SetFillColorAndOpacity(bOpponent ? FLinearColor(.78f,.075f,.035f)
                                                  : FLinearColor(.05f,.50f,.25f));
  L.Rule(Face, 69, 41, 121, 14, FLinearColor(.025f,.018f,.012f));
  FProgressBarStyle BarStyle;
  BarStyle.BackgroundImage = *FCoreStyle::Get().GetBrush("WhiteBrush");
  BarStyle.FillImage = BarStyle.BackgroundImage;
  BarStyle.BackgroundImage.TintColor = FSlateColor(FLinearColor(.06f,.048f,.041f));
  HealthProgress->SetWidgetStyle(BarStyle);
  L.Place(Face, HealthProgress, 70, 42, 119, 12);
  HealthText = L.Text(TEXT(""), 13);
  HealthText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 13));
  L.Fit(Face, HealthText, 191, 34, 76, 28);
  auto *Selected = L.Make<UImage>();
  Selected->SetColorAndOpacity(FLinearColor(1.f,.68f,.12f));
  L.Place(Face, Selected, 0, 2, 6, 64);
  SelectedHighlight = Selected;
  auto *Active = L.Make<UImage>();
  Active->SetColorAndOpacity(FLinearColor(.92f,.82f,.50f));
  L.Place(Face, Active, 8, 65, 258, 2);
  ActiveHighlight = Active;
  SpentOpacity = .78f;
  ApplyVisualState();
}

void UBattleHUDWidget::UpdateTargetMarker(AFighterPawn *Target) {
  using namespace SkaldCompact;
  FVector2D Screen;
  APlayerController *PC = GetOwningPlayer();
  if (!TargetMarker.IsValid() || !TargetLabel.IsValid()) return;
  if (!PC || !IsValid(Target) || !Target->IsAlive()) {
    TargetMarker->SetVisibility(Gone);
    return;
  }
  const auto *Capsule = Target->FindComponentByClass<UCapsuleComponent>();
  const float Height = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.f;
  const FVector Above = Target->GetActorLocation() + FVector::UpVector * (Height + 12.f);
  if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Above, Screen, true) ||
      !GetCachedGeometry().IsUnderLocation(GetCachedGeometry().LocalToAbsolute(Screen))) {
    TargetMarker->SetVisibility(Gone);
    return;
  }
  if (auto *Cell = Cast<UCanvasPanelSlot>(TargetMarker->Slot)) {
    Cell->SetPosition(Screen);
  }
  const FText Name = SkaldArmies::Name(Target->GetFighterId());
  if (!TargetLabel->GetText().EqualTo(Name)) TargetLabel->SetText(Name);
  TargetMarker->SetVisibility(Passive);
}

void UBattleHUDWidget::NextKit() { KitIndex=(KitIndex+1)%10; SyncCompactLayout(); }
void UBattleHUDWidget::MoveKit() { SendKit(bKitDropped ? 5 : 1); }
void UBattleHUDWidget::EnableKit() { SendKit(bKitDropped ? 4 : bKitPlanning ? 2 : 3); }
void UBattleHUDWidget::ConfirmKit() { if (bKitPlanning) SendKit(0); }
void UBattleHUDWidget::HoldKit() { SendKit(3); }
void UBattleHUDWidget::ReserveKit() { SendKit(6); }

void UBattleHUDWidget::SendKit(int32 Command) {
  auto* PC = Cast<ASkaldPlayerController>(GetOwningPlayer());
  if (PC && KitOwner.IsValid()) PC->ServerBattleArtifact(KitOwner.Get(),KitIndex,Command);
}

void UBattleHUDWidget::SyncKit(AFighterPawn* Inspected) {
  using namespace SkaldCompact;
  if (!KitPanel.IsValid()) return;
  auto* PC = Cast<ASkaldPlayerController>(GetOwningPlayer());
  auto* State = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
  const auto* Seat = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (!Seat || !State) { KitPanel->SetVisibility(Gone); return; }
  if (FateRibbon.IsValid() && TerritoryText) {
    const int32 CardId=State->BattleFate;
    const auto& CardFace=SkaldFate::Lookup(CardId);
    const FString FateName=CardId ? FString(CardFace.Name) + (CardFace.Reference ? TEXT(" (reference)") : TEXT("")) : FString();
    if (FateRibbon->GetText().ToString()!=FateName) {
      FateRibbon->SetText(FText::FromString(FateName));
      FateRibbon->SetVisibility(CardId ? Passive : Gone);
      TerritoryText->SetRenderTranslation(FVector2D(0,CardId ? -9.f : 0.f));
      TerritoryText->SetRenderScale(CardId ? FVector2D(.82f,.82f) : FVector2D(1,1));
    }
  }
  if (LastKitNotice != State->ArtifactNotice) {
    LastKitNotice = State->ArtifactNotice;
    KitNoticeUntil = GetWorld()->GetTimeSeconds()+2.75;
  }
  const auto& Battle = State->GetActiveBattlePayload();
  auto Ours = [&](const AFighterPawn* Pawn) {
    const int32 Id = Pawn->bIsAttacker ? Battle.AttackerPlayerID : Battle.DefenderPlayerID;
    return Id>0 ? Seat->GetStablePlayerId()==Id : PC->IsFriendlyFighter(Pawn);
  };
  const int32 Drops = State->ArtifactDrops;
  int32 Options = Drops;
  AFighterPawn* Holders[10]{};
  AFighterPawn* Acting = nullptr;
  AFighterPawn* PlanningAlly = nullptr;
  bKitPlanning = State->ArtifactPlanning!=0;
  if (!bKitPlanning) KitPlanningFocus.Reset();
  if (bKitPlanning) {
    if (RoundText) RoundText->SetText(NSLOCTEXT("Skald", "ArtifactPlanningRound", "Preparation"));
    if (PlayersTurnText) {
      const bool LocalPlanning = (Seat->GetStablePlayerId()==Battle.AttackerPlayerID && (State->ArtifactPlanning & 1)) ||
          (Seat->GetStablePlayerId()==Battle.DefenderPlayerID && (State->ArtifactPlanning & 2));
      PlayersTurnText->SetText(LocalPlanning ? NSLOCTEXT("Skald", "ArtifactPlanningLocal", "Choose artifacts") :
          NSLOCTEXT("Skald", "ArtifactPlanningWait", "Waiting for artifacts"));
    }
  }
  if (bKitPlanning || Drops || (IsValid(Inspected) && Inspected->CarriedKit)) {
    for (TActorIterator<AFighterPawn> It(GetWorld()); It; ++It) {
      auto* Pawn = *It;
      if (!Pawn->IsAlive()) continue;
      if (bKitPlanning && !PlanningAlly && Ours(Pawn)) PlanningAlly=Pawn;
      if (Pawn->IsCurrentlyActive() && Ours(Pawn)) Acting = Pawn;
      if (bKitPlanning ? (!Ours(Pawn) || !(State->ArtifactPlanning & (Pawn->bIsAttacker ? 1 : 2)))
                       : Pawn!=Inspected) continue;
      Options |= Pawn->CarriedKit;
      for (int32 I=0; I<10; ++I) if (Pawn->CarriedKit & SkaldKit::Bit(I)) Holders[I]=Pawn;
    }
  }
  auto* Grid = Drops ? FindGridOverlay() : nullptr;
  for (int32 I=0; I<10; ++I) {
    auto* Marker = KitMarkers[I].Get();
    if (!Marker) continue;
    FVector2D Location;
    if (!Grid || !(Drops & SkaldKit::Bit(I)) || !State->ArtifactCells.IsValidIndex(I) ||
        !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC,Grid->GridToWorld(State->ArtifactCells[I]),Location,true)) {
      Marker->SetVisibility(Gone);
      continue;
    }
    bool Stacked = false;
    for (int32 J=0; J<I; ++J)
      if ((Drops & SkaldKit::Bit(J)) && State->ArtifactCells[J]==State->ArtifactCells[I]) Stacked=true;
    Marker->SetVisibility(Stacked ? Gone : Passive);
    Marker->SetText(FText::FromString(TEXT("◆  Artifact")));
    if (auto* Cell=Cast<UCanvasPanelSlot>(Marker->Slot)) Cell->SetPosition(Location);
  }
  auto FocusPlanningCarrier = [&](AFighterPawn* Candidate) {
    if (bKitPlanning && Candidate && Ours(Candidate) && KitPlanningFocus.Get()!=Candidate) {
      KitPlanningFocus=Candidate;
      PC->RequestLockedInEntrySelection(Candidate);
    }
  };
  if (!Options) {
    KitPanel->SetVisibility(Gone);
    if (!KitPlanningFocus.IsValid()) FocusPlanningCarrier(PlanningAlly);
    return;
  }
  for (int32 I=0; I<10 && !(Options & SkaldKit::Bit(KitIndex)); ++I) KitIndex=(KitIndex+1)%10;
  for (int32 I=0; I<10; ++I) KitGlyphs[I]->SetVisibility(I==KitIndex ? Passive : Gone);
  const int32 Flag = SkaldKit::Bit(KitIndex);
  const auto& Item = SkaldRelics::Catalogue[KitIndex];
  bKitDropped = !!(Drops & Flag);
  auto* Holder = bKitDropped ? Acting : Holders[KitIndex];
  KitOwner = Holder;
  FocusPlanningCarrier(Holder);
  const bool Active = Holder && !!(Holder->ActiveKit & Flag);
  const bool Auto = Active && !(Holder->ReservedKit & Flag);
  const bool CanUse = !State->bSuppressArtifacts && Active && Ours(Holder) && (SkaldKit::Optional & Flag);
  const bool Near = bKitDropped && Acting && Acting->GetActionsRemaining()>0 &&
      State->ArtifactCells.IsValidIndex(KitIndex) &&
      SkaldKit::Contact(Acting->GetFootprintDistanceToCell(State->ArtifactCells[KitIndex]));
  KitPanel->SetVisibility(Children);
  KitPanel->SetToolTipText(FText::FromString(Item.Ability));
  const bool Home = (State->ArtifactReserve & Flag)!=0;
  const TCHAR* Status = Home ? TEXT("At origin") : bKitDropped ? TEXT("Dropped") : State->bSuppressArtifacts ? TEXT("Suppressed") :
      !Active ? TEXT("Carried") : (State->ArtifactSpent & Flag) ? TEXT("Ability spent") : TEXT("Active");
  KitTitle->SetText(FText::FromString(FString::Printf(TEXT("%s    /    %s"),Item.Title,Status)));
  KitTitle->SetColorAndOpacity(FSlateColor(KitIndex<3 ? FLinearColor(1,.73f,.28f) : FLinearColor(.8f,.9f,1)));
  FString Detail = bKitDropped ? FString(TEXT("Move into contact   /   Pick up for 1 action")) :
      Holder ? FString::Printf(TEXT("#%d  %s    /    %s"),Holder->BattleSlot,*SkaldArmies::Name(Holder->GetFighterId()).ToString(),
        State->bSuppressArtifacts ? TEXT("Effects inactive") : Item.Bonus) : FString();
  KitDetail->SetText(FText::FromString(Detail));
  const FString Hint = State->bSuppressArtifacts ? FString(TEXT("The Curse of Kings suppresses combat effects. Carrying and pickup remain available.")) :
      bKitPlanning ? FString(TEXT("Lock in within 45 s   /   Activation replaces conflicts   /   Hold pauses use")) :
      bKitDropped ? FString(TEXT("Equip replaces conflicting effects. Carry keeps the item inactive.")) :
      FString(Item.Ability);
  KitHint->SetText(FText::FromString(Hint));
  auto Button = [&](int32 I,const TCHAR* Label,bool Enabled) {
    KitCaptions[I]->SetText(FText::FromString(Label));
    KitButtons[I]->SetIsEnabled(Enabled);
  };
  Button(0,TEXT("Next item"),!!(Options & ~Flag));
  Button(1,bKitDropped ? TEXT("Carry") : TEXT("Carrier >"),bKitDropped ? Near : bKitPlanning && !Home);
  Button(2,bKitDropped ? TEXT("Equip") : bKitPlanning ? (Active ? TEXT("Deactivate") : TEXT("Activate")) :
      (Auto ? TEXT("Auto use") : TEXT("Hold use")),bKitDropped ? Near : bKitPlanning || CanUse);
  Button(3,bKitPlanning ? TEXT("Lock in") : TEXT(""),bKitPlanning);
  Button(4,Auto ? TEXT("Auto use") : TEXT("Hold use"),CanUse && !Home);
  Button(5,Home ? TEXT("Take along") : TEXT("Leave home"),Holder && Holder->bIsAttacker && !Battle.bOceanLanding);
  for (int32 I=0; I<6; ++I) {
    const bool Show = (bKitPlanning && !(I==5 && Battle.bOceanLanding)) || I==0 || (I==1 && bKitDropped) || (I==2 && (bKitDropped || CanUse));
    KitButtons[I]->SetVisibility(Show ? ESlateVisibility::Visible : Gone);
    if (auto* SlotCell = Cast<UCanvasPanelSlot>(KitButtons[I]->Slot)) {
      SlotCell->SetPosition(FVector2D(12+I*(bKitPlanning ? 105 : 210),76));
      SlotCell->SetSize(FVector2D(bKitPlanning ? 102 : 204,39));
    }
  }
}

void UBattleHUDWidget::ShowChampionUnlock(AFighterPawn* Subject,const FString& AbilityName)
{
    if (!IsValid(Subject) || !GetWorld()) return;
    UnlockQueue.Add(FString::Printf(TEXT("%s    /    %s unlocked"),*SkaldArmies::Name(Subject->GetFighterId()).ToString(),*AbilityName));
}

void UBattleHUDWidget::QueueBattlePulse(const FString& Label,int32 Face) {
  if (!PulsePanel.IsValid() || Label.IsEmpty() || Face<0 || Face>6) return;
  BattlePulses.Emplace(Label,Face);
}

bool UBattleHUDWidget::OfferClash(AFighterPawn* Source,FGuid Token,const FString& Prompt) {
  if (!IsValid(Source) || !Token.IsValid() || !ClashPanel.IsValid() || !ClashLine.IsValid() || !IsInViewport()) return false;
  OpenClash=Token;
  ClashSource=Source;
  ClashLine->SetText(FText::FromString(Prompt));
  auto* PC=Cast<ASkaldPlayerController>(GetOwningPlayer());
  ClashPanel->SetVisibility(PC && PC->IsRollOnScreen() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
  return true;
}

void UBattleHUDWidget::DismissClash(FGuid Token) {
  if (OpenClash!=Token) return;
  if (ClashPanel.IsValid()) ClashPanel->SetVisibility(ESlateVisibility::Collapsed);
  OpenClash.Invalidate();
  ClashSource.Reset();
}

void UBattleHUDWidget::ReplyClash(bool Accept) {
  const auto Token=OpenClash;
  auto* Source=ClashSource.Get();
  DismissClash(Token);
  auto* PC=Cast<ASkaldPlayerController>(GetOwningPlayer());
  if (PC && Source && Token.IsValid()) PC->ServerClashAnswer(Source,Token,Accept);
}

void UBattleHUDWidget::AcceptClash() { ReplyClash(true); }
void UBattleHUDWidget::DeclineClash() { ReplyClash(false); }

void UBattleHUDWidget::StartPursuit() {
  if (auto* PC=Cast<ASkaldPlayerController>(GetOwningPlayer())) PC->BeginPursuit();
}

void UBattleHUDWidget::OpenSupportOrders() { OpenOrders(false); }
void UBattleHUDWidget::OpenFuryOrders() { OpenOrders(true); }
void UBattleHUDWidget::CloseOrders() {
  if (OrderWindow.IsValid()) OrderWindow->SetVisibility(ESlateVisibility::Collapsed);
  OrderUnits.Reset();
  OrderSource.Reset();
  ShownOrderStamp.Invalidate();
}

void UBattleHUDWidget::OpenOrders(bool Fury) {
  CloseOrders();
  auto* Unit=ActiveLockedInFighter.Get();
  if (auto* PC=Cast<ASkaldPlayerController>(GetOwningPlayer())) PC->ClearOrderInput();
  if (!Unit || !OrderWindow.IsValid() || !GetWorld()) return;
  OrderSource=Unit;
  ShownOrderStamp=Unit->OrderStamp;
  bFuryOrder=Fury;
  for (TActorIterator<AFighterPawn> It(GetWorld());It;++It)
    if (Unit->CanOrder(*It,Fury)) OrderUnits.Add(*It);
  OrderFirst=0;
  OrderSecond=-1;
  OrderWindow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
  RefreshOrders();
}

void UBattleHUDWidget::NextOrderFirst() {
  if (OrderUnits.Num()) OrderFirst=(OrderFirst+1)%OrderUnits.Num();
  OrderSecond=-1;
  RefreshOrders();
}

void UBattleHUDWidget::NextOrderSecond() {
  if (OrderUnits.Num()>1) {
    do {
      ++OrderSecond;
      if (OrderSecond>=OrderUnits.Num()) OrderSecond=-1;
    } while (OrderSecond==OrderFirst);
  }
  RefreshOrders();
}

void UBattleHUDWidget::RefreshOrders() {
  using namespace SkaldOrders;
  auto* Unit=OrderSource.Get();
  if (!Unit || !OrderWindow.IsValid()) { CloseOrders(); return; }
  const bool Morale=!bFuryOrder && Unit->SupportOrder()==Kind::Inspire;
  const bool Any=OrderUnits.Num()>0;
  auto Label=[&](int32 Index) -> FString {
    if (!OrderUnits.IsValidIndex(Index)) return TEXT("No second recipient");
    auto* Target=OrderUnits[Index].Get();
    if (!Target) return TEXT("Unavailable");
    const auto Cell=Target->GetCurrentCell();
    return FString::Printf(TEXT("%s   /   %d of %d HP   /   grid %d, %d"),
        *SkaldArmies::Name(Target->GetFighterId()).ToString(),Target->Stats.Health,Target->GetMaxHealth(),Cell.X,Cell.Y);
  };
  OrderTitle->SetText(FText::FromString(bFuryOrder ? TEXT("BLOOD FURY    /    FREE ATTACK") :
      Morale ? TEXT("INSPIRE    /    ONE OR TWO ALLIES") : TEXT("MEND    /    RESTORE 1D6 HP")));
  OrderPrimary->SetText(FText::FromString(Any ? Label(OrderFirst) :
      FString(bFuryOrder ? TEXT("No legal enemy in weapon range") : TEXT("No eligible ally within 3 inches"))));
  OrderSecondary->SetText(FText::FromString(Morale && Any ? Label(OrderSecond) : FString()));
  OrderCycle->SetIsEnabled(OrderUnits.Num()>1);
  OrderPair->SetVisibility(Morale && OrderUnits.Num()>1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
  OrderApply->SetIsEnabled(Any);
  const bool Special=Any && !bFuryOrder && Enhancement(Unit->LionId(),Unit->Stats.Health)!=0;
  OrderSpecial->SetVisibility(Special ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
  OrderDetail->SetText(FText::FromString(!Special ? TEXT("") :
      Unit->LionId()==47 ? TEXT("First ally   /   Reroll one miss on next attack") :
      Unit->LionId()==35 ? TEXT("First ally   /   +1 ARM against next enemy attack") :
      Morale ? (Unit->LionId()==11 ? TEXT("Enhance first ally   /   +1 melee POW") :
      TEXT("Enhance first ally   /   +1 damage on two normal melee hits")) :
      TEXT("Blood Covenant   /   Pay 2 HP for +3 healing")));
}

void UBattleHUDWidget::ConfirmOrder() { SendOrder(false); }
void UBattleHUDWidget::EnhanceOrder() { SendOrder(true); }
void UBattleHUDWidget::SendOrder(bool Enhanced) {
  auto* PC=Cast<ASkaldPlayerController>(GetOwningPlayer());
  if (PC && OrderSource.IsValid() && OrderUnits.IsValidIndex(OrderFirst) && OrderUnits[OrderFirst].IsValid() &&
      (OrderSecond<0 || (OrderUnits.IsValidIndex(OrderSecond) && OrderUnits[OrderSecond].IsValid()))) {
    PC->ServerBattleOrder(OrderSource.Get(),ShownOrderStamp,OrderUnits[OrderFirst].Get(),
        OrderSecond<0 ? nullptr : OrderUnits[OrderSecond].Get(),Enhanced,bFuryOrder);
  }
  CloseOrders();
}

// Project the cached world path at paint time so orbit and DPI changes never
// require a path query. Draw below the controls without adding hit targets.
int32 UBattleHUDWidget::NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,
    const FSlateRect& Clip,FSlateWindowElementList& Elements,int32 Layer,
    const FWidgetStyle& Style,bool ParentEnabled) const {
  auto* PC=GetOwningPlayer();
  if (PC && MoveRibbon.Num()>1 && BattleSurface.IsValid()) {
    // This root is added to the full viewport. NativePaint receives window-local
    // geometry, while the cached player host can include the desktop origin.
    // Scale viewport pixels directly into this root, including DPI exactly once.
    int32 Width=0,Height=0;
    PC->GetViewportSize(Width,Height);
    const auto Project=[&](const FVector& WorldPoint,FVector2D& Local) {
      FVector2D Pixel;
      if (Width<=0 || Height<=0 || !PC->ProjectWorldLocationToScreen(WorldPoint,Pixel,false))
        return false;
      const FVector2D Size=Geometry.GetLocalSize();
      Local=FVector2D(Pixel.X*Size.X/Width,Pixel.Y*Size.Y/Height);
      return true;
    };
    TArray<FVector2f> Points;
    for (const FVector& WorldPoint:MoveRibbon) {
      FVector2D Local;
      if (!Project(WorldPoint,Local)) {
        Points.Reset();
        break;
      }
      Points.Emplace(Local);
    }
    if (Points.Num()>1) {
      const auto Stroke=[&](const TArray<FVector2f>& Line,FLinearColor Tint,float Width) {
        FSlateDrawElement::MakeLines(Elements,Layer++,Geometry.ToPaintGeometry(),Line,
            ESlateDrawEffect::None,Tint,true,Width);
      };
      const FLinearColor Ink(.012f,.009f,.005f,.93f);
      Stroke(Points,Ink,5.f);
      Stroke(Points,FLinearColor(.33f,1.f,.72f),2.4f);
      // Ruler marks measure travel, not terrain expenditure. Interpolate along
      // the actual 3D path before projecting the inch marks.
      double Travel=0.,NextMark=101.6;
      for (int32 I=1;I<MoveRibbon.Num();++I) {
        const double Length=FVector::Dist(MoveRibbon[I-1],MoveRibbon[I]);
        const FVector2f D=(Points[I]-Points[I-1]).GetSafeNormal();
        const FVector2f Perp(-D.Y*4.f,D.X*4.f);
        while (Length>0. && NextMark<=Travel+Length) {
          const auto WorldMark=FMath::Lerp(MoveRibbon[I-1],MoveRibbon[I],(NextMark-Travel)/Length);
          FVector2D Local;
          if (Project(WorldMark,Local)) {
            const FVector2f Mark(Local);
            TArray<FVector2f> TickLine{Mark-Perp,Mark+Perp};
            Stroke(TickLine,Ink,4.f);
            Stroke(TickLine,FLinearColor(1.f,.88f,.54f),2.f);
          }
          NextMark+=101.6;
        }
        Travel+=Length;
      }
      TArray<FVector2f> Outline;
      for (const auto& WorldPoint:MarchBase) {
        FVector2D Local;
        if (!Project(WorldPoint,Local)) {
          Outline.Reset();
          break;
        }
        Outline.Emplace(Local);
      }
      if (Outline.Num()>2) {
        Stroke(Outline,Ink,4.f);
        Stroke(Outline,FLinearColor(1.f,.72f,.22f),2.f);
      }
      const FVector2f P=Points.Last(),X(6,0),Y(0,6);
      TArray<FVector2f> Marker{P-Y,P+X,P+Y,P-X,P-Y};
      Stroke(Marker,Ink,6.f);
      Stroke(Marker,FLinearColor(1.f,.72f,.22f),3.f);
    }
  }
  return Super::NativePaint(Args,Geometry,Clip,Elements,Layer,Style,ParentEnabled);
}
