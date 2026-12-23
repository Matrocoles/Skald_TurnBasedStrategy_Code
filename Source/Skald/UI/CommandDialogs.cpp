#include "UI/CommandAmount.h"
#include "StartGameWidget.h"
#include "ChoosePlayerWidget.h"
#include "UI/ConfirmAttackWidget.h"
#include "UI/DeployWidget.h"
#include "Skald_PlayerState.h"
#include "Territory.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/SpinBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

namespace SkaldDialogs {
struct FPanel {
  UWidgetTree *Tree;
  UVerticalBox *Body;
  template<class T> T *Make() { return Tree->ConstructWidget<T>(); }
  UTextBlock *Text(const FString &Caption, int32 Size, bool bGold = false) {
    auto *Label = Make<UTextBlock>();
    Label->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",Size));
    Label->SetColorAndOpacity(FSlateColor(bGold ? FLinearColor(1,.72f,.32f) : FLinearColor(1,.94f,.82f)));
    Label->SetJustification(ETextJustify::Center);
    Label->SetWrapTextAt(442);
    Label->SetText(FText::FromString(Caption));
    Label->SetVisibility(ESlateVisibility::HitTestInvisible);
    return Label;
  }
  void Add(UWidget *Item, float Gap = 10) {
    Item->RemoveFromParent();
    Item->SetRenderTransform(FWidgetTransform());
    Body->AddChildToVerticalBox(Item)->SetPadding(FMargin(0,Gap,0,0));
  }
  FPanel(UWidgetTree *In, const FString &Title, bool bMenu = false) : Tree(In) {
    auto *Veil = Make<UBorder>();
    Tree->RootWidget = Veil;
    Veil->SetPadding(FMargin(24));
    Veil->SetBrushColor(FLinearColor(.005f,.004f,.003f,bMenu ? .20f : .49f));
    auto *Scale = Make<UScaleBox>();
    Scale->SetStretch(EStretch::ScaleToFit);
    Scale->SetStretchDirection(EStretchDirection::DownOnly);
    Veil->SetContent(Scale);
    auto *Frame = Make<UBorder>();
    auto *Cell = CastChecked<UScaleBoxSlot>(Scale->AddChild(Frame));
    Cell->SetHorizontalAlignment(HAlign_Center);
    Cell->SetVerticalAlignment(VAlign_Center);
    if (auto *Art = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir() / TEXT("SkaldHUD/Frame.jpg"))) {
      FSlateBrush Brush;
      Brush.SetResourceObject(Art);
      Brush.ImageSize = FVector2D(232,232);
      Brush.DrawAs = ESlateBrushDrawType::Box;
      Brush.Margin = FMargin(.15f);
      Frame->SetBrush(Brush);
    } else Frame->SetBrushColor(FLinearColor(.025f,.016f,.01f));
    Frame->SetPadding(FMargin(44,36));
    auto *Width = Make<USizeBox>();
    Width->SetWidthOverride(456);
    Frame->SetContent(Width);
    Body = Make<UVerticalBox>();
    Width->SetContent(Body);
    Add(Text(Title,26,true),0);
    auto *Rule = Make<UBorder>();
    Rule->SetBrushColor(FLinearColor(.51f,.32f,.12f));
    Rule->SetPadding(FMargin(0,1));
    auto *Line = Make<USizeBox>();
    Line->SetHeightOverride(2);
    Line->SetContent(Rule);
    Add(Line,14);
  }
  void Action(UButton *Button, const TCHAR *Label, bool bPrimary = false) {
    if (!Button) return;
    Button->SetStyle(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"));
    Button->SetColorAndOpacity(FLinearColor::White);
    Button->SetBackgroundColor(bPrimary ? FLinearColor(.47f,.105f,.04f) : FLinearColor(.15f,.105f,.067f));
    auto *Box = Make<USizeBox>();
    Box->SetHeightOverride(bPrimary ? 52 : 44);
    auto *Center = Make<UBorder>();
    Center->SetBrushColor(FLinearColor::Transparent);
    Center->SetVerticalAlignment(VAlign_Center);
    Center->SetContent(Text(Label,bPrimary ? 19 : 16));
    Box->SetContent(Center);
    Button->SetContent(Box);
    Add(Button,bPrimary ? 19 : 10);
  }
  void Field(const TCHAR *Label, UWidget *Input) {
    if (!Input) return;
    Add(Text(Label,14,true),14);
    auto *Box = Make<USizeBox>();
    Box->SetMinDesiredHeight(48);
    Input->RemoveFromParent();
    Input->SetRenderTransform(FWidgetTransform());
    Box->SetContent(Input);
    Add(Box,5);
  }
  void Profile(UEditableTextBox *NameField, UComboBoxString *FactionField,
               USpinBox *AI, UButton *Lock, int32 Minimum) {
    if (NameField) {
      NameField->SetHintText(FText::FromString(TEXT("Enter your name")));
      NameField->SetForegroundColor(FLinearColor(1,.94f,.82f));
    }
    Field(TEXT("Commander name"), NameField);
    Field(TEXT("Faction"), FactionField);
    if (AI) {
      auto *Number = Make<UCommandAmount>();
      Number->Configure(AI,Minimum,3);
      Field(TEXT("AI opponents"),Number);
    }
    Action(Lock,TEXT("Lock in"),true);
  }
};
}

TSharedRef<SWidget> UStartGameWidget::RebuildWidget() {
  if (WidgetTree && !IsDesignTime() && !SetupGroup.IsValid()) {
    SkaldDialogs::FPanel Panel(WidgetTree,TEXT("Start game"),true);
    Panel.Action(SingleplayerButton,TEXT("Single player"),true);
    Panel.Action(MultiplayerButton,TEXT("Multiplayer"));
    auto *Main = Panel.Body;
    auto Group = [&]() {
      auto *Section = Panel.Make<UVerticalBox>();
      Panel.Body = Main;
      Panel.Add(Section,0);
      Section->SetVisibility(ESlateVisibility::Collapsed);
      Panel.Body = Section;
      return Section;
    };
    SetupGroup = Group();
    Panel.Profile(DisplayNameBox,FactionComboBox,AICountSpinBox,LockInButton,1);
    auto *Hint = Panel.Text(TEXT("Enter a name and choose a faction."),14,true);
    Panel.Add(Hint);
    Hint->SetVisibility(ESlateVisibility::Collapsed);
    SetupError = Hint;
    NetworkGroup = Group();
    Panel.Add(Panel.Text(TEXT("Create a lobby and choose up to four seats."),14,true));
    Panel.Action(HostButton,TEXT("Host campaign"),true);
    Panel.Field(TEXT("Join an existing lobby"),JoinAddressBox);
    JoinAddressBox->SetHintText(FText::FromString(TEXT("192.168.1.20:7777")));
    NetworkHint=Panel.Text(TEXT("Enter the host name or IPv4 address. Port is optional."),14,true);
    Panel.Add(NetworkHint.Get());
    Panel.Action(JoinButton,TEXT("Join campaign"));
    Panel.Body = Main;
    Panel.Action(MainMenuButton,TEXT("Back to menu"));
  }
  return Super::RebuildWidget();
}

TSharedRef<SWidget> UChoosePlayerWidget::RebuildWidget() {
  if (WidgetTree && !IsDesignTime() && !bBuiltDialog) {
    SkaldDialogs::FPanel Panel(WidgetTree,TEXT("Choose your commander"),true);
    Panel.Profile(DisplayNameBox,FactionComboBox,AICountSpinBox,LockInButton,0);
    bBuiltDialog = true;
  }
  return Super::RebuildWidget();
}

TSharedRef<SWidget> UDeployWidget::RebuildWidget() {
  if (WidgetTree && !IsDesignTime() && !bBuiltDialog && SourceTerritory && TargetTerritory) {
    const bool bDeploy = Mode == EDeployWidgetMode::Deployment;
    SkaldDialogs::FPanel Panel(WidgetTree,bDeploy ? TEXT("Deploy troops") : TEXT("Move troops"));
    Panel.Add(Panel.Text(bDeploy ? TargetTerritory->TerritoryName :
        SourceTerritory->TerritoryName + TEXT("  to  ") + TargetTerritory->TerritoryName,19));
    auto *Amount = Panel.Make<UCommandAmount>();
    Amount->Configure(AmountSelector,1,MaxSelectableAmount,
        bDeploy && PlayerState ? PlayerState->DeployableUnits : SourceTerritory->ArmyUnits,
        TargetTerritory->ArmyUnits,bDeploy);
    Panel.Add(Amount,20);
    Panel.Action(AcceptButton,bDeploy ? TEXT("Deploy") : TEXT("Move troops"),true);
    if (AcceptButton) AcceptButton->SetIsEnabled(AmountSelector && MaxSelectableAmount > 0);
    Panel.Action(DeclineButton,TEXT("Cancel"));
    bBuiltDialog = true;
  }
  return Super::RebuildWidget();
}

TSharedRef<SWidget> UConfirmAttackWidget::RebuildWidget() {
  if (WidgetTree && !IsDesignTime() && !bBuiltDialog) {
    SkaldDialogs::FPanel Panel(WidgetTree,TEXT("Commit troops"));
    Panel.Add(Panel.Text(Route,19));
    if (RequiredTroops > 1) {
      Panel.Add(Panel.Text(FString::Printf(TEXT("Capital attack   /   Minimum %d troops"), RequiredTroops),15,true));
    } else {
      Panel.Add(Panel.Text(TEXT("Keep at least one troop at home."),15,true));
    }
    auto *Amount = Panel.Make<UCommandAmount>();
    Amount->Configure(ArmySelector,FMath::Clamp(RequiredTroops,1,FMath::Max(SendLimit,1)),
                      SendLimit,SendLimit+1);
    if (SendLimit < RequiredTroops) {
      Amount->SetIsEnabled(false);
      Panel.Add(Panel.Text(TEXT("Not enough troops to attack."),16));
    }
    Panel.Add(Amount,20);
    Panel.Action(ApproveButton,TEXT("Confirm attack"),true);
    if (ApproveButton) ApproveButton->SetIsEnabled(ArmySelector && SendLimit >= RequiredTroops);
    Panel.Action(CancelButton,TEXT("Cancel"));
    bBuiltDialog = true;
  }
  return Super::RebuildWidget();
}
