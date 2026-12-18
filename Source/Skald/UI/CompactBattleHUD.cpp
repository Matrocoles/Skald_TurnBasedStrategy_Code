#include "UI/BattleHUDWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "FighterPawn.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "UI/W_DiceResolutionPanel.h"

namespace SkaldCompact {
static TAutoConsoleVariable<int32> LayoutMode(
    TEXT("skald.CompactBattleHUD"), -1,
    TEXT("On next HUD creation: -1 automatic, 0 designer layout, 1 compact."));
constexpr auto Passive = ESlateVisibility::HitTestInvisible;
constexpr auto Children = ESlateVisibility::SelfHitTestInvisible;
constexpr auto Gone = ESlateVisibility::Collapsed;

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
    Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, .85f, .61f)));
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
      Button->SetContent(Text(Title, 13));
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
      Place(Face, Glyph, W / 2 - 19, 0, 32, 32);
      Place(Face, Text(Title, 12), 0, 32, W - 6, 22);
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

  // Fill optional presentation slots before NativeConstruct initializes them.
  if (!RoundText) RoundText = L.Text(TEXT(""), 15);
  if (!PlayersTurnText) PlayersTurnText = L.Text(TEXT(""), 15);
  if (!FighterNameText) FighterNameText = L.Text(TEXT(""), 16);
  if (!EnemyFighterNameText) EnemyFighterNameText = L.Text(TEXT(""), 16);
  if (!FighterImage) FighterImage = L.Make<UImage>();
  if (!EnemyFighterImage) EnemyFighterImage = L.Make<UImage>();

  auto *Strip = L.Panel(Board, 328, 6, 784, 48);
  L.StyleText(RoundText, 15);
  L.Place(Strip, RoundText, 18, 11, 170, 30);
  auto TitleFont = TerritoryText->GetFont();
  TitleFont.Size = 17;
  L.StyleText(TerritoryText, 17);
  TerritoryText->SetFont(TitleFont);
  L.Place(Strip, TerritoryText, 190, 9, 354, 34);
  L.StyleText(PlayersTurnText, 15);
  PlayersTurnText->SetVisibility(Passive);
  L.Place(Strip, PlayersTurnText, 546, 11, 216, 30);
  L.StyleText(InitiativeText, 17);
  L.Place(Board, InitiativeText, 334, 60, 772, 36);
  L.StyleText(InitiativePromptText, 15);
  L.Place(Board, InitiativePromptText, 334, 98, 772, 36);
  L.StyleText(AbilityTriggeredText, 16);
  L.Place(Board, AbilityTriggeredText, 334, 138, 772, 36);

  auto *Dock = L.Panel(Board, 326, 709, 788, 94);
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
  L.Place(Dock, Ally, 16, 11, 72, 72);
  MakePortrait(Ally, CompactPortrait, TEXT("Inspect fighter"));
  Ally->OnClicked.AddDynamic(this, &UBattleHUDWidget::ToggleFriendlySheet);
  CompactFriendlyButton = Ally;
  auto *Enemy = L.Make<UButton>();
  L.Place(Board, Enemy, 1130, 720, 72, 72);
  MakePortrait(Enemy, CompactEnemyPortrait, TEXT("Inspect opponent"));
  Enemy->OnClicked.AddDynamic(this, &UBattleHUDWidget::ToggleEnemySheet);
  CompactEnemyButton = Enemy;

  CompactName = L.Text(TEXT(""), 15);
  L.Place(Dock, CompactName.Get(), 94, 14, 250, 30);
  auto *Blood = L.Make<UImage>();
  Blood->SetColorAndOpacity(FLinearColor(.39f,.013f,.009f));
  Blood->SetVisibility(Passive);
  Blood->SetRenderTransformPivot(FVector2D(0,.5));
  L.Place(Dock, Blood, 98, 49, 126, 24);
  CompactHealthFill = Blood;
  CompactHealth = L.Text(TEXT(""), 13);
  L.Place(Dock, CompactHealth.Get(), 98, 49, 126, 26);
  CompactActions = L.Text(TEXT(""), 13);
  L.Place(Dock, CompactActions.Get(), 228, 49, 116, 26);

  L.Command(Dock, MoveButton, TEXT("Move"), 354, 17, 132, 60, false, 0);
  L.Command(Dock, DisengageButton, TEXT("Disengage"), 354, 17, 132, 60, false, 3);
  L.Command(Dock, AttackButton, TEXT("Attack"), 496, 17, 130, 60, true, 1);
  L.Command(Dock, EndTurnButton, TEXT("End Turn"), 636, 17, 132, 60, false, 2);
  L.Command(Board, ActivateButton, TEXT("Activate"), 328, 648, 140, 52);
  L.Command(Board, RollInitiativeButton, TEXT("Roll Initiative"), 628, 580, 184, 54);
  L.Command(Board, AttackRollButton, TEXT("Roll Attack"), 628, 580, 184, 54, true);

  auto Ability = [&](UButton *Button, UImage *Icon, UTextBlock *Label, int32 X) {
    if (!Button) return;
    L.Place(Board, Button, X, 648, 206, 52);
    L.Skin(Button);
    auto *Content = L.Make<UCanvasPanel>();
    Content->SetVisibility(Passive);
    L.FillButton(Button, Content);
    L.Place(Content, Icon, 6, 4, 38, 38);
    L.StyleText(Label, 11);
    L.Place(Content, Label, 46, 13, 150, 26);
  };
  Ability(AbilityButton1, AbilityIcon1, AbilityLabel1, 478);
  Ability(AbilityButton2, AbilityIcon2, AbilityLabel2, 692);
  Ability(AbilityButton3, AbilityIcon3, AbilityLabel3, 906);

  // Use the original stat fields so damage holds, deltas and tooltips stay live.
  auto Sheet = [&](bool bEnemy) {
    auto *Card = L.Panel(Board, 1126, 12, 306, 692, 5);
    Card->SetVisibility(Gone);
    auto *Close = L.Command(Card, L.Make<UButton>(), TEXT("X"), 250, 18, 38, 38);
    Close->OnClicked.AddDynamic(this, &UBattleHUDWidget::CloseCompactSheet);
    L.Place(Card, L.Text(bEnemy ? TEXT("OPPONENT") : TEXT("FIGHTER"), 14),
            28, 23, 210, 30);
    L.Place(Card, bEnemy ? EnemyFighterImage : FighterImage, 56, 60, 194, 194);
    auto *NameField = bEnemy ? EnemyFighterNameText : FighterNameText;
    L.StyleText(NameField, 16);
    L.Place(Card, NameField, 16, 260, 274, 32);
    int32 Y = 297;
    auto Row = [&](const TCHAR *Caption, UTextBlock *Field, UImage *Icon) {
      if (!Field) return;
      L.Place(Card, Icon, 24, Y, 22, 22);
      auto *Title = L.Text(Caption, 13);
      Title->SetJustification(ETextJustify::Left);
      L.Place(Card, Title, 54, Y, 164, 26);
      L.StyleText(Field, 13);
      L.Place(Card, Field, 220, Y, 60, 26);
      Y += 30;
    };
    Row(TEXT("Health"), bEnemy ? EnemyHealthText : HealthText,
        bEnemy ? nullptr : HealthImage);
    Row(TEXT("Actions"), bEnemy ? EnemyActionsText : ActionsText, nullptr);
    Row(TEXT("Attack damage"), bEnemy ? EnemyAttackText : AttackText,
        bEnemy ? EnemyAttackDamageImage : AttackDamageImage);
    Row(TEXT("Critical damage"), bEnemy ? EnemyCriticalDamageText : CriticalDamageText, nullptr);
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
    L.Place(Card, bEnemy ? EnemyPassiveAbilityIcon : PassiveAbilityIcon, 22, 574, 42, 42);
    if (bEnemy) {
      L.StyleText(EnemyAbilityText, 12);
      L.Place(Card, EnemyAbilityText, 66, 577, 222, 56);
    } else {
      CompactAbilities = L.Text(TEXT(""), 12);
      CompactAbilities->SetAutoWrapText(true);
      L.Place(Card, CompactAbilities.Get(), 66, 570, 220, 76);
    }
    auto *Dismiss = L.Command(Card, L.Make<UButton>(), TEXT("Esc   Close"),
                              80, 642, 146, 36);
    Dismiss->OnClicked.AddDynamic(this, &UBattleHUDWidget::CloseCompactSheet);
    return Card;
  };
  CompactFriendlySheet = Sheet(false);
  CompactEnemySheet = Sheet(true);

  if (ScrollBox_LockedInFightersList || ScrollBox_EnemyLockedInFightersList) {
    auto *Roster = L.Panel(Board, 8, 66, 302, 632);
    Roster->SetVisibility(Gone);
    CompactRoster = Roster;
    L.Place(Roster, L.Text(TEXT("ALLIES"), 14), 22, 18, 258, 28);
    L.Place(Roster, ScrollBox_LockedInFightersList, 16, 50, 270, 250);
    L.Place(Roster, L.Text(TEXT("OPPONENTS"), 14), 22, 320, 258, 28);
    L.Place(Roster, ScrollBox_EnemyLockedInFightersList, 16, 352, 270, 252);
    auto *Toggle = L.Command(Board, L.Make<UButton>(), TEXT("Roster"), 12, 735, 120, 48);
    Toggle->OnClicked.AddDynamic(this, &UBattleHUDWidget::ToggleCompactRoster);
  }
  SyncCompactLayout();
}

void UBattleHUDWidget::SyncCompactLayout() {
  using namespace SkaldCompact;
  AFighterPawn *Unit = DisplayedFriendlyStatFighter.Get();
  AFighterPawn *Opponent = DisplayedEnemyStatFighter.Get();
  auto SyncPortrait = [](UButton *Button, UImage *Dest, UImage *Source, AFighterPawn *Pawn) {
    Button->SetVisibility(Pawn ? ESlateVisibility::Visible : Gone);
    if (!Pawn) return;
    auto *Texture = Source && Source->IsVisible()
        ? Cast<UTexture2D>(Source->GetBrush().GetResourceObject()) : nullptr;

    if (!Texture) {
      Dest->SetBrushFromTexture(nullptr);
      Dest->SetColorAndOpacity(FLinearColor(.44f,.27f,.10f));
      Dest->SetVisibility(Passive);
      return;
    }
    Dest->SetColorAndOpacity(FLinearColor::White);
    if (Dest->GetBrush().GetResourceObject() != Texture) {
      Dest->SetBrushFromTexture(Texture);
    }
    Dest->SetVisibility(Texture ? Passive : Gone);
  };
  SyncPortrait(CompactFriendlyButton.Get(), CompactPortrait.Get(), FighterImage, Unit);
  SyncPortrait(CompactEnemyButton.Get(), CompactEnemyPortrait.Get(), EnemyFighterImage, Opponent);
  if (!Opponent) CompactEnemySheet->SetVisibility(Gone);
  if (!Unit) CompactFriendlySheet->SetVisibility(Gone);

  auto Write = [](UTextBlock *Field, const FString &Value) {
    if (Field->GetText().ToString() != Value) Field->SetText(FText::FromString(Value));
  };
  Write(CompactName.Get(), Unit ? (FighterNameText ? FighterNameText->GetText().ToString()
                                                   : Unit->GetFighterId().ToString())
                                : FString());
  const FString HP = HealthText->GetText().ToString();
  const int32 MaxHP = Unit ? Unit->GetMaxHealth() : 0;
  Write(CompactHealth.Get(), !Unit ? FString() : MaxHP > 0
          ? FString::Printf(TEXT("%s / %d HP"), *HP, MaxHP) : HP + TEXT(" HP"));
  const float Ratio = MaxHP > 0 ? FMath::Clamp(FCString::Atof(*HP) / MaxHP, 0.f, 1.f) : 0.f;
  if (CompactHealthFill->GetRenderTransform().Scale.X != Ratio) {
    CompactHealthFill->SetRenderScale(FVector2D(Ratio, 1));
  }
  Write(CompactActions.Get(), Unit ? FString::Printf(TEXT("%d Actions"), Unit->ActionsRemaining)
                                   : FString());
  if (CompactFriendlySheet->IsVisible()) {
    TArray<FString> Names;
    if (!PassiveAbilityDefinition.AbilityName.IsEmpty()) {
      Names.Add(PassiveAbilityDefinition.AbilityName.ToString());
    }
    for (const auto &Entry : AbilitySlotDefinitions) {
      Names.Add(Entry.Definition.AbilityName.ToString());
    }
    Write(CompactAbilities.Get(), FString::Join(Names, TEXT("  /  ")));
  }
}

void UBattleHUDWidget::CloseCompactSheet() {
  if (CompactFriendlySheet.IsValid()) CompactFriendlySheet->SetVisibility(ESlateVisibility::Collapsed);
  if (CompactEnemySheet.IsValid()) CompactEnemySheet->SetVisibility(ESlateVisibility::Collapsed);
}

void UBattleHUDWidget::ToggleFriendlySheet() {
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
  }
}

void UBattleHUDWidget::ToggleCompactRoster() {
  CompactRoster->SetVisibility(CompactRoster->IsVisible() ? ESlateVisibility::Collapsed
                                                          : ESlateVisibility::SelfHitTestInvisible);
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
