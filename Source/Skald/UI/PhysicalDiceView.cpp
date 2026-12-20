#include "UI/PhysicalDiceView.h"
#include "Skald_PlayerController.h"
#include "Skald_GameUserSettings.h"
#include "Blueprint/WidgetTree.h"
#include "UI/FocusedDice.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UPhysicalDiceView::RebuildWidget() {
  if (WidgetTree && !WidgetTree->RootWidget) {
    auto *Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;
    auto *Scale = WidgetTree->ConstructWidget<UScaleBox>();
    Scale->SetStretch(EStretch::ScaleToFit);
    Scale->SetStretchDirection(EStretchDirection::DownOnly);
    auto *Place = Root->AddChildToCanvas(Scale);
    Place->SetAnchors(FAnchors(.19f, .12f, .81f, .84f));
    Place->SetOffsets(FMargin(0));
    auto *Frame = WidgetTree->ConstructWidget<UBorder>();
    auto *Cell = CastChecked<UScaleBoxSlot>(Scale->AddChild(Frame));
    Cell->SetHorizontalAlignment(HAlign_Center);
    Cell->SetVerticalAlignment(VAlign_Center);
    Frame->SetPadding(FMargin(26, 19));
    if (auto *Art = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir() / TEXT("SkaldHUD/Frame.jpg"))) {
      FSlateBrush Brush;
      Brush.SetResourceObject(Art);
      Brush.DrawAs = ESlateBrushDrawType::Box;
      Brush.Margin = FMargin(.15f);
      Brush.ImageSize = FVector2D(144,144);
      Frame->SetBrush(Brush);
    } else Frame->SetBrushColor(FLinearColor(.025f,.016f,.01f));
    auto *Column = WidgetTree->ConstructWidget<UVerticalBox>();
    Frame->SetContent(Column);
    auto Label = [this, Column](int32 Size, FLinearColor Ink) {
      auto *Text = WidgetTree->ConstructWidget<UTextBlock>();
      Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Size));
      Text->SetColorAndOpacity(FSlateColor(Ink));
      Text->SetJustification(ETextJustify::Center);
      Text->SetWrapTextAt(572.f);
      Column->AddChild(Text);
      return Text;
    };
    Heading = Label(20, FLinearColor(1.f,.72f,.32f));
    Area = WidgetTree->ConstructWidget<USizeBox>();
    Area->SetWidthOverride(576);
    Area->SetHeightOverride(432);
    Column->AddChild(Area);
    Picture = WidgetTree->ConstructWidget<UImage>();
    Area->SetContent(Picture);
    Readout = Label(21, FLinearColor(1.f,.94f,.82f));
  }
  return Super::RebuildWidget();
}

void UPhysicalDiceView::BeginRoll(const FGuid &Id, const TArray<AActor*> &Actors,
                                  FVector Extent, bool bInitiative) {
  if (!Picture || Actors.Num() < 2 || !IsValid(Actors[0])) return;
  ReleaseCapture();
  bContest = false;
  bConfirmed = false;
  if (!bInitiative || Actors.Num() > 2) ResetContest();
  const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
  bFocus = !Prefs || Prefs->bFocusedDice;
  if (bFocus && !CloseUp) CloseUp = CreateWidget<UFocusedDice>(GetOwningPlayer());
  bFocus = bFocus && IsValid(CloseUp.Get());
  Area->SetVisibility(ESlateVisibility::HitTestInvisible);
  CurrentRoll = Id;
  Heading->SetText(FText::FromString(bInitiative ? TEXT("INITIATIVE") : TEXT("ATTACK ROLL")));
  Readout->SetText(NSLOCTEXT("SkaldDiceHUD","Rolling","Rolling..."));
  Lifetime = 15.f;
  SetVisibility(ESlateVisibility::HitTestInvisible);
  if (bFocus) {
    Area->SetHeightOverride(Actors.Num() <= 4 ? 238.f : 344.f);
    Area->SetContent(CloseUp.Get());
    CloseUp->Track(Actors,Extent);
    return;
  }
  Area->SetHeightOverride(432);
  Area->SetContent(Picture.Get());
  if (!Target) {
    Target = NewObject<UTextureRenderTarget2D>(this);
    Target->RenderTargetFormat = RTF_RGBA8;
    Target->ClearColor = FLinearColor::Black;
    Target->InitAutoFormat(1152, 864);
    Target->UpdateResourceImmediate(true);
    FSlateBrush Brush;
    Brush.SetResourceObject(Target);
    Brush.ImageSize = FVector2D(576,432);
    Picture->SetBrush(Brush);
  }
  auto *Arena = Actors[0];
  Capture = NewObject<USceneCaptureComponent2D>(Arena, NAME_None, RF_Transient);
  Capture->TextureTarget = Target;
  Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
  Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
  for (auto *Actor : Actors) Capture->ShowOnlyActors.Add(Actor);
  Capture->bCaptureEveryFrame = false;
  Capture->bCaptureOnMovement = false;
  Capture->ProjectionType = ECameraProjectionMode::Orthographic;
  TrayExtent = Extent;
  for (int32 Index = 1; Index < Actors.Num(); ++Index) TrackedDice.Add(Actors[Index]);
  Capture->PostProcessSettings.bOverride_MotionBlurAmount = true;
  Capture->PostProcessSettings.MotionBlurAmount = 0;
  Capture->OrthoWidth = 2.2 * FMath::Max(Extent.X, Extent.Y) * 4.0 / 3.0;
  Capture->RegisterComponent();
  CaptureTray();
  FrameDelay = 1.f / 45.f;
  Lifetime = 15.f;
  SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UPhysicalDiceView::ResetContest() {
  if (bContest) Stop();
  Seats.Reset();
  ContestRound = 0;
  if (Contest) Contest->ClearChildren();
  bContest = false;
}

void UPhysicalDiceView::Describe(const FGuid &Id, int32 HitTarget, int32 StrategicRound,
                                 const FString &Roller) {
  if (Id != CurrentRoll || !Heading || Seats.Contains(Id)) return;
  if (HitTarget > 0) {
    Heading->SetText(FText::FromString(FString::Printf(TEXT("ATTACK ROLL     |     HIT ON %d+"), HitTarget)));
    return;
  }
  if (StrategicRound <= 0) return;

  // Independent arenas cannot share one scene capture. Even in full tray
  // mode use one live projection per player for opening initiative only.
  if (!bFocus) {
    if (!Capture || !Capture->GetOwner() || TrackedDice.IsEmpty()) return;
    if (!CloseUp) CloseUp = CreateWidget<UFocusedDice>(GetOwningPlayer());
    if (!CloseUp) return;
    TArray<AActor*> Actors = {Capture->GetOwner(), TrackedDice[0].Get()};
    CloseUp->Track(Actors, TrayExtent);
    ReleaseCapture();
    bFocus = true;
  }
  if (ContestRound != StrategicRound) ResetContest();
  ContestRound = StrategicRound;
  if (!Contest) Contest = WidgetTree->ConstructWidget<UHorizontalBox>();
  Area->SetHeightOverride(238);
  Area->SetContent(Contest.Get());
  bContest = true;
  auto *Column = WidgetTree->ConstructWidget<UVerticalBox>();
  auto *SlotInRow = Contest->AddChildToHorizontalBox(Column);
  SlotInRow->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
  SlotInRow->SetPadding(FMargin(2,0));
  Column->AddChildToVerticalBox(CloseUp.Get())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
  auto *Scale = WidgetTree->ConstructWidget<UScaleBox>();
  Scale->SetStretch(EStretch::ScaleToFit);
  Scale->SetStretchDirection(EStretchDirection::DownOnly);
  auto *Label = WidgetTree->ConstructWidget<UTextBlock>();
  Label->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",16));
  Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f,.83f,.51f)));
  auto *Cell = CastChecked<UScaleBoxSlot>(Scale->AddChild(Label));
  Cell->SetHorizontalAlignment(HAlign_Center);
  Cell->SetVerticalAlignment(VAlign_Center);
  auto *Caption = WidgetTree->ConstructWidget<USizeBox>();
  Caption->SetHeightOverride(36);
  Caption->SetContent(Scale);
  Column->AddChild(Caption);
  FSeat &Seat = Seats.Add(Id);
  Seat.Die = CloseUp.Get();
  Seat.Label = Label;
  Seat.Name = Roller.IsEmpty() ? FString::Printf(TEXT("Player %d"), Seats.Num()) : Roller.Left(18);
  Label->SetText(FText::FromString(Seat.Name));
  CloseUp = nullptr; // The column owns this die until the next contest.
  const auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer());
  const int32 Purpose = PC ? PC->OpeningRollPurpose : 0;
  FString Title = Purpose == 1 ? TEXT("DEPLOYMENT ORDER") : TEXT("TURN ORDER");
  if (StrategicRound > 1) Title += TEXT("    |    REROLL");
  Heading->SetText(FText::FromString(Title));
  Readout->SetText(FText::FromString(Purpose ? TEXT("High roll chooses who starts") : TEXT("Highest roll goes first")));
}

void UPhysicalDiceView::ShowDraw(int32 Face) {
  if (!Heading || bContest) return;
  if (!CurrentRoll.IsValid()) {
    Area->SetVisibility(ESlateVisibility::Collapsed);
    Readout->SetText(FText::GetEmpty());
    SetVisibility(ESlateVisibility::HitTestInvisible);
    Lifetime = .95f;
  }
  Heading->SetText(FText::FromString(FString::Printf(TEXT("TIE   %d  /  %d     |     ROLLING AGAIN"), Face, Face)));
}

void UPhysicalDiceView::NativeTick(const FGeometry &Geometry, float Seconds) {
  Super::NativeTick(Geometry, Seconds);
  Lifetime -= Seconds;
  if (Lifetime <= 0.f) { Stop(); return; }
  if (bContest) {
    for (auto &Entry : Seats)
      if (auto *Die = Entry.Value.Die.Get()) Die->Advance(Seconds);
    return;
  }
  if (bFocus && CloseUp) { CloseUp->Advance(Seconds); return; }
  FrameDelay -= Seconds;
  if (IsValid(Capture.Get()) && FrameDelay <= 0.f) {
    CaptureTray();
    FrameDelay = 1.f / 45.f;
  }
}

void UPhysicalDiceView::AwaitConfirmation(const FGuid &Id) {
  if (bContest) {
    if (auto *Seat = Seats.Find(Id); Seat && !Seat->Value && Seat->Die.IsValid())
      Seat->Die->SetVisibility(ESlateVisibility::Hidden);
    return;
  }
  if (CurrentRoll != Id || bConfirmed) return;
  ReleaseCapture();
  Area->SetVisibility(ESlateVisibility::Collapsed);
  Readout->SetText(NSLOCTEXT("SkaldDiceHUD","Awaiting","Confirming roll..."));
}

void UPhysicalDiceView::Reveal(const FGuid &Id, const TArray<int32> &Values, bool bServerConfirmation) {
  if (bContest) {
    auto *Seat = Seats.Find(Id);
    if (!Seat || Seat->Value || Values.IsEmpty() || !Seat->Die.IsValid() || !Seat->Label.IsValid()) return;
    Seat->Value = Values[0];
    Seat->Die->SetVisibility(ESlateVisibility::HitTestInvisible);
    Seat->Die->Confirm(Values);
    Seat->Label->SetText(FText::FromString(FString::Printf(TEXT("%s   %d"), *Seat->Name, Seat->Value)));
    for (const auto &Entry : Seats) if (!Entry.Value.Value) return;
    const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
    Lifetime = Prefs ? FMath::Clamp(Prefs->FaceHold,.6f,3.f) : 1.10f;
    return;
  }
  if (CurrentRoll != Id || bConfirmed || !Readout) return;
  bConfirmed = true;
  // Replays have independent physics. Never freeze a speculative face next to
  // a different confirmed value.
  if (bFocus && CloseUp && !Values.IsEmpty()) {
    CloseUp->Confirm(Values);
    Area->SetVisibility(ESlateVisibility::HitTestInvisible);
  } else if (bServerConfirmation || !IsValid(Capture.Get())) {
    Area->SetVisibility(ESlateVisibility::Collapsed);
  } else {
    CaptureTray();
  }
  ReleaseCapture();
  FString Faces;
  for (int32 Value : Values) {
    if (!Faces.IsEmpty()) Faces += TEXT("    ");
    Faces += FString::FromInt(Value);
  }
  Readout->SetText(FText::FromString(Faces));
  const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
  Lifetime = Prefs ? FMath::Clamp(Prefs->FaceHold,.6f,3.f) : 1.10f;
}

void UPhysicalDiceView::CaptureTray() {
  if (!IsValid(Capture.Get()) || !IsValid(Capture->GetOwner())) return;
  const FVector Origin = Capture->GetOwner()->GetActorLocation();
  FVector Half = TrayExtent;
  for (const auto &Weak : TrackedDice) {
    if (const AActor *Die = Weak.Get()) {
      const FBox Box = Die->GetComponentsBoundingBox(false);
      if (Box.IsValid)
        Half = Half.ComponentMax((Box.GetCenter() - Origin).GetAbs() + Box.GetExtent());
    }
  }
  // Keep the long axis horizontal throughout the throw. A parallel projection
  // keeps bouncing dice the same size at the floor and at the ceiling.
  const bool bWideX = TrayExtent.X > TrayExtent.Y;
  const double Across = bWideX ? Half.X : Half.Y;
  const double Down = bWideX ? Half.Y : Half.X;
  Capture->OrthoWidth = 2.16 * FMath::Max(Across, Down * Target->SizeX / Target->SizeY);
  Capture->SetWorldLocationAndRotation(Origin + FVector(0,0,Half.Z + 300.0),
                                       FRotator(-90,bWideX ? 90 : 0,0));
  Capture->CaptureScene();
}

void UPhysicalDiceView::ReleaseCapture() {
  TrackedDice.Reset();
  if (IsValid(Capture.Get())) Capture->DestroyComponent();
  Capture = nullptr;
}

void UPhysicalDiceView::Stop() {
  bContest = false;
  CurrentRoll.Invalidate();
  ReleaseCapture();
  SetVisibility(ESlateVisibility::Collapsed);
}

void UPhysicalDiceView::NativeDestruct() {
  Stop();
  Super::NativeDestruct();
}
