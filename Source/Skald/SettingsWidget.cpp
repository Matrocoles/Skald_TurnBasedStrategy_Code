#include "SettingsWidget.h"
#include "Skald_GameUserSettings.h"
#include "Skald_AIController.h"
#include "LobbyMenuWidget.h"
#include "UI/InGameMenuWidget.h"
#include "UI/QuitConfirmationWidget.h"
#include "Components/ComboBoxString.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void USettingsWidget::SetLobbyMenu(ULobbyMenuWidget *InMenu) { SetOwningMenu(InMenu); }
void USettingsWidget::SetOwningMenu(UUserWidget *InMenu) { OwningMenu = InMenu; }

void USettingsWidget::ReadSettings() {
  auto *S = USkaldGameUserSettings::GetSkaldGameUserSettings();
  if (!S) return;
  OriginalMode = int32(S->GetFullscreenMode());
  OriginalSize = S->GetScreenResolution();
  const FIntPoint Desktop = S->GetDesktopResolution();
  if (OriginalSize.X<=0 || OriginalSize.Y<=0) OriginalSize = Desktop;
  if (OriginalSize.X<=0 || OriginalSize.Y<=0) OriginalSize = FIntPoint(1280,720);
  TArray<FIntPoint> Supported;
  UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported);
  Modes.Reset();
  for (auto R : Supported)
    if (R.X>=1024 && R.Y>=600) Modes.AddUnique(R);
  if (Desktop.X>0 && Desktop.Y>0) Modes.AddUnique(Desktop);
  Modes.AddUnique(OriginalSize);
  Modes.Sort([](const FIntPoint &A,const FIntPoint &B){
    return A.X==B.X ? A.Y<B.Y : A.X<B.X;
  });
  Edit = FDraft();
  Edit.Mode = OriginalMode;
  Edit.Resolution = Modes.IndexOfByKey(OriginalSize);
  FrameCaps = {0.f,30.f,60.f,75.f,90.f,120.f,144.f,165.f,240.f};
  Edit.Limit = FrameCaps.AddUnique(S->GetFrameRateLimit());
  Edit.Sync = S->IsVSyncEnabled();
  Edit.Preset = S->GetOverallScalabilityLevel();
  Edit.Shadows = S->GetShadowQuality();
  Edit.Textures = S->GetTextureQuality();
  Edit.Effects = S->GetVisualEffectQuality();
  Edit.Distance = S->GetViewDistanceQuality();
  Edit.Edges = S->GetAntiAliasingQuality();
  Edit.Post = S->GetPostProcessingQuality();
  Edit.Foliage = S->GetFoliageQuality();
  Edit.Gain = S->MasterGain;
  Edit.Pan = S->CameraPan;
  Edit.Orbit = S->CameraOrbit;
  Edit.Zoom = S->CameraZoom;
  Edit.Shake = S->CameraShakeScale;
  Edit.Invert = S->bInvertPitch;
  Edit.Focus = S->bFocusedDice;
  Edit.Hold = S->FaceHold;
  Edit.Campaign = S->GetEnemyTurnStepDelay();
  Edit.Battle = S->GetBattleActionDelay();
}

void USettingsWidget::ChangePreset(int32 Level) {
  Edit.Preset = Edit.Shadows = Edit.Textures = Edit.Effects = Edit.Distance =
      Edit.Edges = Edit.Post = Edit.Foliage = FMath::Clamp(Level,0,4);
  Edit.bApplyPreset = true;
}

void USettingsWidget::MarkEdited() {
  Status = FText::FromString(TEXT("Unsaved changes"));
}

void USettingsWidget::NativeConstruct() {
  Super::NativeConstruct();
  SetIsFocusable(true);
  SetKeyboardFocus();
}

void USettingsWidget::NativeDestruct() {
  RevertDisplay();
  ClearExitConfirmation();
  Super::NativeDestruct();
}

void USettingsWidget::OnApply() {
  auto *S = USkaldGameUserSettings::GetSkaldGameUserSettings();
  if (!S || bPreview || !Modes.IsValidIndex(Edit.Resolution)) return;
  FIntPoint Requested = Modes[Edit.Resolution];
  if (Edit.Mode == int32(EWindowMode::WindowedFullscreen)) {
    const auto Desktop = S->GetDesktopResolution();
    Requested = Edit.Mode == OriginalMode ? OriginalSize : Desktop;
    if (Requested.X<=0 || Requested.Y<=0) Requested = OriginalSize;
  }
  if (Requested == OriginalSize && OriginalMode == Edit.Mode) {
    SaveDraft();
    return;
  }
  bPreview = true;
  Deadline = FPlatformTime::Seconds() + 15.0;
  // A paused match must never suspend the recovery countdown.
  Watchdog = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
      [this](float) {
        if (!bPreview) return false;
        if (FPlatformTime::Seconds()<Deadline) return true;
        Watchdog.Reset();
        RevertDisplay();
        return false;
      }),.1f);
  S->SetFullscreenMode(static_cast<EWindowMode::Type>(Edit.Mode));
  S->SetScreenResolution(Requested);
  S->ApplyResolutionSettings(false);
}

void USettingsWidget::RevertDisplay() {
  if (!bPreview) return;
  bPreview = false;
  if (Watchdog.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Watchdog);
  Watchdog.Reset();
  if (auto *S = USkaldGameUserSettings::GetSkaldGameUserSettings()) {
    S->SetFullscreenMode(static_cast<EWindowMode::Type>(OriginalMode));
    S->SetScreenResolution(OriginalSize);
    S->ApplyResolutionSettings(false);
    Edit.Mode = OriginalMode;
    Edit.Resolution = Modes.IndexOfByKey(OriginalSize);
  }
  Status = FText::FromString(TEXT("Display restored. Other changes are still pending."));
}

void USettingsWidget::SaveDraft() {
  auto *S = USkaldGameUserSettings::GetSkaldGameUserSettings();
  if (!S || !FrameCaps.IsValidIndex(Edit.Limit)) return;
  if (bPreview) {
    bPreview = false;
    if (Watchdog.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Watchdog);
    Watchdog.Reset();
    S->ConfirmVideoMode();
  }
  S->SetVSyncEnabled(Edit.Sync != 0);
  S->SetFrameRateLimit(FrameCaps[Edit.Limit]);
  if (Edit.bApplyPreset) S->SetOverallScalabilityLevel(Edit.Preset);
  S->SetShadowQuality(Edit.Shadows);
  S->SetTextureQuality(Edit.Textures);
  S->SetAntiAliasingQuality(Edit.Edges);
  S->SetPostProcessingQuality(Edit.Post);
  S->SetVisualEffectQuality(Edit.Effects);
  S->SetViewDistanceQuality(Edit.Distance);
  S->SetFoliageQuality(Edit.Foliage);
  S->MasterGain = Edit.Gain;
  S->CameraPan = Edit.Pan;
  S->CameraOrbit = Edit.Orbit;
  S->CameraZoom = Edit.Zoom;
  S->CameraShakeScale = Edit.Shake;
  S->bInvertPitch = Edit.Invert != 0;
  S->bFocusedDice = Edit.Focus != 0;
  S->FaceHold = Edit.Hold;
  S->SetEnemyTurnStepDelay(Edit.Campaign);
  S->SetBattleActionDelay(Edit.Battle);
  S->ApplyNonResolutionSettings();
  S->ApplyAudio(GetWorld());
  S->SaveSettings();
  if (GetWorld() && GetWorld()->GetNetMode()!=NM_Client) {
    for (TActorIterator<ASkaldAIController> It(GetWorld()); It; ++It) It->RefreshPacing();
  }
  ReadSettings();
  Status = FText::FromString(TEXT("Settings saved"));
}

FReply USettingsWidget::NativeOnKeyDown(const FGeometry &Geometry,const FKeyEvent &Event) {
  if (Event.GetKey()==EKeys::Escape && !ExitConfirmationWidget.IsValid()) {
    if (!Event.IsRepeat()) {
      if (bPreview) RevertDisplay(); else OnMainMenu();
    }
    return FReply::Handled();
  }
  return Super::NativeOnKeyDown(Geometry,Event);
}

// Retain existing Blueprint entry points for projects with custom bindings.
void USettingsWidget::HandleResolutionChanged(FString Item,ESelectInfo::Type) {
  for (int32 I=0;I<Modes.Num();++I)
    if (Item==FString::Printf(TEXT("%dx%d"),Modes[I].X,Modes[I].Y)) Edit.Resolution=I;
}
void USettingsWidget::HandleQualityChanged(FString Item,ESelectInfo::Type) {
  static const TArray<FString> Names={TEXT("Low"),TEXT("Medium"),TEXT("High"),TEXT("Epic"),TEXT("Cinematic")};
  const int32 I=Names.IndexOfByKey(Item);
  if (I!=INDEX_NONE) ChangePreset(I);
}
void USettingsWidget::HandleAudioChanged(float Value) { Edit.Gain=FMath::Clamp(Value,0.f,1.f); }
void USettingsWidget::HandleEnemyTurnDelayChanged(float Value) { Edit.Campaign=FMath::Max(5.f,Value); }
void USettingsWidget::HandleBattleActionDelayChanged(float Value) { Edit.Battle=FMath::Max(1.f,Value); }
void USettingsWidget::OnMainMenu()
{
    ClearExitConfirmation();

    // Hide the settings widget before showing the main menu again
    SetVisibility(ESlateVisibility::Hidden);
    RemoveFromParent();

    if (OwningMenu.IsValid())
    {
        if (UInGameMenuWidget* Menu = Cast<UInGameMenuWidget>(OwningMenu.Get()))
        {
            Menu->HandleSubMenuClosed(this);
        }
        OwningMenu->SetVisibility(ESlateVisibility::Visible);
    }
}

void USettingsWidget::OnExit()
{
    if (ExitConfirmationWidget.IsValid())
    {
        return;
    }

    if (APlayerController* PC = GetOwningPlayer())
    {
        if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
        {
            if (UQuitConfirmationWidget* Widget = CreateWidget<UQuitConfirmationWidget>(PC, UQuitConfirmationWidget::StaticClass()))
            {
                Widget->SetOwningSettings(this);
                Widget->AddToViewport(150);
                ExitConfirmationWidget = Widget;
            }
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("SettingsWidget::OnExit skipped quit confirmation: no owning player/local player."));
    }
}

void USettingsWidget::HandleExitDeclined()
{
    ClearExitConfirmation();
    SetKeyboardFocus();
}

void USettingsWidget::ClearExitConfirmation()
{
    if (ExitConfirmationWidget.IsValid())
    {
        if (ExitConfirmationWidget->IsInViewport())
        {
            ExitConfirmationWidget->RemoveFromParent();
        }
        ExitConfirmationWidget.Reset();
    }
}

TSharedRef<SWidget> USettingsWidget::RebuildWidget() {
  if (IsDesignTime() || !USkaldGameUserSettings::GetSkaldGameUserSettings())
    return Super::RebuildWidget();
  ReadSettings();
  Status = FText::FromString(TEXT("Apply to save changes. Back discards edits."));
  const FLinearColor Gold(1,.73f,.33f), Ivory(1,.94f,.8f), Muted(.76f,.70f,.59f);
  const FLinearColor Dark(.068f,.048f,.032f), Red(.45f,.085f,.03f);
  const auto Regular = FCoreStyle::GetDefaultFontStyle("Regular",16);
  const auto Bold = FCoreStyle::GetDefaultFontStyle("Bold",16);
  auto Text = [&](const TCHAR *Value,int32 Size,FLinearColor Ink) {
    return SNew(STextBlock).Text(FText::FromString(Value)).ColorAndOpacity(Ink)
        .Font(FCoreStyle::GetDefaultFontStyle("Bold",Size));
  };
  auto Button = [&](const TCHAR *Title,FLinearColor Tint,TFunction<void()> Click) {
    return SNew(SButton).HAlign(HAlign_Center).VAlign(VAlign_Center)
        .ButtonColorAndOpacity(Tint).ContentPadding(FMargin(14,9))
        .OnClicked_Lambda([Click] { Click(); return FReply::Handled(); })
        [ Text(Title,16,Ivory) ];
  };

  auto Pages = SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{ return Page; });
  auto Tabs = SNew(SHorizontalBox);
  const TCHAR *Headings[] = {TEXT("Display"),TEXT("Graphics"),TEXT("Sound & camera"),TEXT("Battle")};
  for (int32 I=0; I<4; ++I) {
    Tabs->AddSlot().FillWidth(I==2 ? 1.45f : 1.f).Padding(2,0)
    [ SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(5,11))
      .ButtonColorAndOpacity_Lambda([this,I,Dark] {
        return FSlateColor(Page==I ? FLinearColor(.39f,.22f,.075f) : Dark);
      })
      .OnClicked_Lambda([this,I]{Page=I;return FReply::Handled();})
      [Text(Headings[I],16,Ivory)] ];
  }
  TSharedPtr<SScrollBox> Rows;
  auto Section = [&](const TCHAR *Note) {
    auto Scroll = SNew(SScrollBox);
    Rows = Scroll;
    Pages->AddSlot()[Scroll];
    Rows->AddSlot().Padding(10,15,10,13)
        [SNew(STextBlock).Text(FText::FromString(Note)).Font(Regular).ColorAndOpacity(Muted).WrapTextAt(730)];
  };
  auto Row = [&](const TCHAR *Name,TSharedRef<SWidget> Control) {
    Rows->AddSlot().Padding(1,2)
    [ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
      .BorderBackgroundColor(FLinearColor(.009f,.007f,.006f,.72f)).Padding(FMargin(18,6))
      [ SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Name,16,Ivory)]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ SNew(SBox).WidthOverride(340).HeightOverride(40)[Control] ] ] ];
  };
  auto Choice = [&](const TCHAR *Name,int32 *Index,TArray<FString> Names,bool bQuality=false) {
    auto Step = [this,Index,Count=Names.Num()](int32 Direction) {
      if (Count==0) return;
      const int32 Next = *Index < 0 ? (Direction>0 ? 0 : Count-1) : (*Index+Count+Direction)%Count;
      if (Index==&Edit.Preset) ChangePreset(Next);
      else *Index=Next;
      MarkEdited();
    };
    Row(Name,SNew(SHorizontalBox)
      .IsEnabled_Lambda([this,Index]{return Index!=&Edit.Resolution || Edit.Mode!=int32(EWindowMode::WindowedFullscreen);})
      +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("<"),Dark,[Step]{Step(-1);})]
      +SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Center).VAlign(VAlign_Center)
      [SNew(STextBlock).Font(Bold).ColorAndOpacity(Gold)
        .Text_Lambda([this,Index,Names,bQuality] {
          if (Index==&Edit.Resolution && Edit.Mode==int32(EWindowMode::WindowedFullscreen))
            return FText::FromString(TEXT("Desktop"));
          if (bQuality && (Edit.Shadows!=*Index || Edit.Textures!=*Index || Edit.Edges!=*Index ||
              Edit.Effects!=*Index || Edit.Post!=*Index || Edit.Distance!=*Index || Edit.Foliage!=*Index))
            return FText::FromString(TEXT("Custom"));
          return Names.IsValidIndex(*Index) ? FText::FromString(Names[*Index]) : FText::FromString(TEXT("Custom"));
        })]
      +SHorizontalBox::Slot().AutoWidth()[Button(TEXT(">"),Dark,[Step]{Step(1);})]);
  };
  auto Slider = [&](const TCHAR *Name,float *Value,float Low,float High,float Step,bool Seconds=false) {
    Row(Name,SNew(SHorizontalBox)
      +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
      [SNew(SSlider).SliderBarColor(FLinearColor(.53f,.36f,.14f)).SliderHandleColor(Gold)
        .StepSize(Step/(High-Low)).Value_Lambda([Value,Low,High] {
          return FMath::Clamp((*Value-Low)/(High-Low),0.f,1.f);
        }).OnValueChanged_Lambda([this,Value,Low,High,Step](float Alpha) {
          *Value=FMath::Clamp(Low+Step*FMath::RoundToInt(Alpha*(High-Low)/Step),Low,High);
          MarkEdited();
        })]
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
      [SNew(SBox).WidthOverride(95).HAlign(HAlign_Right)
        [SNew(STextBlock).Font(Bold).ColorAndOpacity(Gold).Text_Lambda([Value,Seconds]{
          return FText::FromString(Seconds ? FString::Printf(TEXT("%.2f s"),*Value)
              : FString::Printf(TEXT("%d%%"),FMath::RoundToInt(*Value*100.f)));
        })]]);
  };
  const TArray<FString> Switch={TEXT("Off"),TEXT("On")};
  const TArray<FString> Quality={TEXT("Low"),TEXT("Medium"),TEXT("High"),TEXT("Epic"),TEXT("Cinematic")};
  TArray<FString> Sizes, Limits;
  for (const auto &R : Modes) Sizes.Add(FString::Printf(TEXT("%d x %d"),R.X,R.Y));
  for (float FPS : FrameCaps) Limits.Add(FPS>0 ? FString::Printf(TEXT("%.0f FPS"),FPS) : FString(TEXT("Unlimited")));
  Section(TEXT("Borderless uses your desktop resolution. Display changes have a 15-second confirmation window."));
  Choice(TEXT("Window mode"),&Edit.Mode,{TEXT("Fullscreen"),TEXT("Borderless"),TEXT("Windowed")});
  Choice(TEXT("Resolution"),&Edit.Resolution,Sizes);
  Choice(TEXT("Frame rate limit"),&Edit.Limit,Limits);
  Choice(TEXT("Vertical sync"),&Edit.Sync,Switch);
  Section(TEXT("Pick a preset or adjust individual effects. Lower shadows and effects first to improve frame rate."));
  Choice(TEXT("Quality preset"),&Edit.Preset,Quality,true);
  Choice(TEXT("View distance"),&Edit.Distance,Quality);
  Choice(TEXT("Shadows"),&Edit.Shadows,Quality);
  Choice(TEXT("Textures"),&Edit.Textures,Quality);
  Choice(TEXT("Anti-aliasing"),&Edit.Edges,Quality);
  Choice(TEXT("Visual effects"),&Edit.Effects,Quality);
  Choice(TEXT("Post-processing"),&Edit.Post,Quality);
  Choice(TEXT("Foliage"),&Edit.Foliage,Quality);
  Section(TEXT("Camera speeds affect the world map and battle grid. Set impact shake to zero for a steady view."));
  Slider(TEXT("Master volume"),&Edit.Gain,0,1,.01f);
  Slider(TEXT("Pan speed"),&Edit.Pan,.25f,2.5f,.05f);
  Slider(TEXT("Mouse rotation"),&Edit.Orbit,.25f,2.5f,.05f);
  Slider(TEXT("Wheel zoom"),&Edit.Zoom,.25f,2.5f,.05f);
  Slider(TEXT("Impact shake"),&Edit.Shake,0,1,.05f);
  Choice(TEXT("Invert vertical orbit"),&Edit.Invert,Switch);
  Section(TEXT("Close-up follows each die individually. Full tray shows the entire physical arena. Result duration affects only your display."));
  Choice(TEXT("Dice presentation"),&Edit.Focus,{TEXT("Full tray"),TEXT("Close-up")});
  Slider(TEXT("Result duration"),&Edit.Hold,.60f,3.f,.05f,true);
  Rows->AddSlot().Padding(12,20,10,6)[Text(TEXT("AI PACING"),14,Gold)];
  Rows->AddSlot().Padding(12,2,10,12)[SNew(STextBlock).Font(Regular).ColorAndOpacity(Muted)
    .Text(FText::FromString(TEXT("The host sets the pace. Changes apply to newly scheduled decisions.")))];
  Slider(TEXT("World map delay"),&Edit.Campaign,5,20,.5f,true);
  Slider(TEXT("Battle action delay"),&Edit.Battle,1,6,.25f,true);

  auto Actions = SNew(SHorizontalBox)
    +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Back"),Dark,[this]{OnMainMenu();})]
    +SHorizontalBox::Slot().AutoWidth().Padding(8,0)[Button(TEXT("Exit game"),Dark,[this]{OnExit();})]
    +SHorizontalBox::Slot().FillWidth(1)[SNew(SSpacer)]
    +SHorizontalBox::Slot().AutoWidth().Padding(8,0)[Button(TEXT("Defaults"),Dark,[this]{
      Edit=FDraft();
      Edit.Resolution=Modes.IndexOfByKey(OriginalSize);
      Edit.Mode=OriginalMode;
      ChangePreset(2);
      Status=FText::FromString(TEXT("Defaults staged. Your display mode and resolution are preserved."));
    })]
    +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Apply changes"),Red,[this]{OnApply();})];

  auto Content = SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("Settings"),29,Gold)]
    +SVerticalBox::Slot().AutoHeight().Padding(0,16,0,0)[Tabs]
    +SVerticalBox::Slot().FillHeight(1)[Pages]
    +SVerticalBox::Slot().AutoHeight().Padding(0,10)
    [SNew(STextBlock).Font(Regular).ColorAndOpacity(Gold).Text_Lambda([this]{return Status;})]
    +SVerticalBox::Slot().AutoHeight()[Actions];
  auto Confirm = SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("Keep display changes?"),26,Gold)]
    +SVerticalBox::Slot().AutoHeight().Padding(0,20).HAlign(HAlign_Center)
      [SNew(STextBlock).Font(Regular).ColorAndOpacity(Ivory).Text_Lambda([this]{
        return FText::FromString(FString::Printf(TEXT("Restoring the previous display in %d seconds"),
            FMath::Max(0,FMath::CeilToInt(float(Deadline-FPlatformTime::Seconds())))));
      })]
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
    [SNew(SHorizontalBox)
      +SHorizontalBox::Slot().AutoWidth().Padding(6,0)[Button(TEXT("Revert"),Dark,[this]{RevertDisplay();})]
      +SHorizontalBox::Slot().AutoWidth().Padding(6,0)[Button(TEXT("Keep and save"),Red,[this]{SaveDraft();})]];

  if (!FrameArt) FrameArt = FImageUtils::ImportFileAsTexture2D(
      FPaths::ProjectContentDir()/TEXT("SkaldHUD/Frame.jpg"));
  FrameBrush = *FCoreStyle::Get().GetBrush("WhiteBrush");
  if (FrameArt) {
    FrameBrush.SetResourceObject(FrameArt.Get());
    FrameBrush.DrawAs = ESlateBrushDrawType::Box;
    FrameBrush.Margin = FMargin(.15f);
    FrameBrush.ImageSize = FVector2D(250,250);
  }
  return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
      .BorderBackgroundColor(FLinearColor(.004f,.004f,.006f,.48f)).Padding(24)
    [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
      [SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
      [SNew(SBox).WidthOverride(890).HeightOverride(720)
        [SNew(SBorder).BorderImage(&FrameBrush).Padding(FMargin(48,36))
          .BorderBackgroundColor(FrameArt ? FLinearColor::White : FLinearColor(.025f,.018f,.012f))
          [SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{return bPreview ? 1 : 0;})
            +SWidgetSwitcher::Slot()[Content]
            +SWidgetSwitcher::Slot().VAlign(VAlign_Center)[Confirm]]]]]];
}
