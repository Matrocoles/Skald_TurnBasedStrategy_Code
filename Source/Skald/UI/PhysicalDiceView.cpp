#include "UI/PhysicalDiceView.h"
#include "Skald_PlayerController.h"
#include "Skald_GameUserSettings.h"
#include "UI/FocusedDice.h"
#include "Blueprint/WidgetTree.h"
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
  if (!Picture || !Area || Actors.Num() < 2 || !IsValid(Actors[0])) return;
  if (!bInitiative || Actors.Num() > 2) ResetContest();
  ReleaseCapture();
  bContest = false;
  bConfirmed = false;
  bAwaitingConfirmation = false;
  const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
  bFocus = !Prefs || Prefs->bFocusedDice;
  if (bFocus && !CloseUp) CloseUp = CreateWidget<UFocusedDice>(GetOwningPlayer());
  bFocus = bFocus && IsValid(CloseUp.Get()) && CloseUp->Track(Actors, Extent);
  Area->SetVisibility(ESlateVisibility::HitTestInvisible);
  CurrentRoll = Id;
  Heading->SetText(FText::FromString(bInitiative ? TEXT("INITIATIVE") : TEXT("ATTACK ROLL")));
  Readout->SetText(NSLOCTEXT("SkaldDiceHUD","Rolling","Rolling..."));
  Lifetime = 0.f;
  SetVisibility(ESlateVisibility::HitTestInvisible);
  if (bFocus) {
    Area->SetHeightOverride(Actors.Num() <= 4 ? 238.f : 344.f);
    Area->SetContent(CloseUp.Get());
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
  // Orthographic framing keeps the entire tray and dice readable throughout
  // the throw, independent of their height above the rolling surface.
  Capture->ProjectionType = ECameraProjectionMode::Orthographic;
  TrayExtent = Extent;
  for (int32 Index = 1; Index < Actors.Num(); ++Index) TrackedDice.Add(Actors[Index]);
  Capture->ShowFlags.SetTemporalAA(false);
  Capture->ShowFlags.SetMotionBlur(false);
  Capture->ShowFlags.SetEyeAdaptation(false);
  Capture->PostProcessSettings.bOverride_MotionBlurAmount = true;
  Capture->PostProcessSettings.MotionBlurAmount = 0;
  Capture->RegisterComponent();
  CaptureTray();
  FrameDelay = 1.f / 30.f;
  // The simulation owns the roll duration, including controlled rethrows.
  Lifetime = 0.f;
  SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UPhysicalDiceView::ResetContest() {
  if (Contest) Contest->ClearChildren();
  Seats.Reset();
  ContestRound = 0;
  if (bContest) {
    CurrentRoll.Invalidate();
    bConfirmed = false;
    SetVisibility(ESlateVisibility::Collapsed);
  }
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
  if (ContestRound != StrategicRound) {
    if (Contest) Contest->ClearChildren();
    Seats.Reset();
    ContestRound = StrategicRound;
  }
  // Each roller has an independent authoritative arena. A read-only projection
  // allows their current poses and confirmed faces to be shown side by side.
  if (!bFocus) {
    if (!CloseUp) CloseUp = CreateWidget<UFocusedDice>(GetOwningPlayer());
    if (!CloseUp) return;
    if (Capture && Capture->GetOwner() && !TrackedDice.IsEmpty()) {
      TArray<AActor*> Actors = {Capture->GetOwner(), TrackedDice[0].Get()};
      CloseUp->Track(Actors, TrayExtent);
    }
    ReleaseCapture();
    bFocus = true;
  }
  if (!CloseUp) return;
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
    bConfirmed = true;
    bAwaitingConfirmation = false;
    Lifetime = .95f;
    SetVisibility(ESlateVisibility::HitTestInvisible);
  }
  Heading->SetText(FText::FromString(FString::Printf(TEXT("TIE   %d / %d    |    ROLLING AGAIN"), Face, Face)));
}

void UPhysicalDiceView::NativeTick(const FGeometry &Geometry, float Seconds) {
  Super::NativeTick(Geometry, Seconds);
  if (bContest) {
    if (bConfirmed) {
      Lifetime -= Seconds;
      if (Lifetime <= 0.f) SetVisibility(ESlateVisibility::Collapsed);
    } else {
      for (auto &Entry : Seats)
        if (!Entry.Value.Value)
          if (auto *Die = Entry.Value.Die.Get()) Die->Advance(Seconds);
    }
    return;
  }
  if (!CurrentRoll.IsValid() && !bConfirmed) return;
  if (bConfirmed) {
    Lifetime -= Seconds;
    if (Lifetime <= 0.f) Stop();
    return;
  }
  if (bAwaitingConfirmation) return;
  if (bFocus && CloseUp) { CloseUp->Advance(Seconds); return; }
  if (!IsValid(Capture.Get())) return;
  FrameDelay -= Seconds;
  if (IsValid(Capture.Get()) && FrameDelay <= 0.f) {
    CaptureTray();
    FrameDelay = 1.f / 30.f;
  }
}

void UPhysicalDiceView::AwaitConfirmation(const FGuid &Id) {
  if (bContest) {
    if (auto *Seat = Seats.Find(Id); Seat && !Seat->Value && Seat->Die.IsValid())
      Seat->Die->SetVisibility(ESlateVisibility::Hidden);
    return;
  }
  if (CurrentRoll != Id || bConfirmed) return;
  bAwaitingConfirmation = true;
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
    bConfirmed = true;
    const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
    Lifetime = Prefs ? FMath::Clamp(Prefs->FaceHold,.6f,3.f) : 1.10f;
    return;
  }
  if (CurrentRoll != Id || bConfirmed || !Readout) return;
  bConfirmed = true;
  bAwaitingConfirmation = false;
  // Distinguish the authoritative result readout from the moving physical pose.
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
  Readout->SetText(FText::Format(NSLOCTEXT("SkaldDiceHUD", "ConfirmedFaces", "Confirmed result: {0}"), FText::FromString(Faces)));
  const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings();
  Lifetime = Prefs ? FMath::Clamp(Prefs->FaceHold,.6f,3.f) : 1.10f;
}

void UPhysicalDiceView::CaptureTray() {
  if (!IsValid(Capture.Get()) || !IsValid(Capture->GetOwner()) || !Target) return;
  const FVector Origin = Capture->GetOwner()->GetActorLocation();
  FVector Half = TrayExtent;
  for (const auto &Weak : TrackedDice) {
    if (const AActor *Die = Weak.Get()) {
      const FBox Box = Die->GetComponentsBoundingBox(true);
      if (Box.IsValid) Half = Half.ComponentMax((Box.GetCenter() - Origin).GetAbs() + Box.GetExtent());
    }
  }
  const bool bWideX = TrayExtent.X > TrayExtent.Y;
  const double Across = bWideX ? Half.X : Half.Y;
  const double Down = bWideX ? Half.Y : Half.X;
  Capture->OrthoWidth = 2.24 * FMath::Max(Across, Down * Target->SizeX / Target->SizeY);
  Capture->SetWorldLocationAndRotation(Origin + FVector(0,0,Half.Z + 1000.0),
                                       FRotator(-90,bWideX ? 90 : 0,0));
  Capture->CaptureScene();
}

void UPhysicalDiceView::ReleaseCapture() {
  TrackedDice.Reset();
  if (IsValid(Capture.Get())) Capture->DestroyComponent();
  Capture = nullptr;
}

void UPhysicalDiceView::Stop() {
  ResetContest();
  CurrentRoll.Invalidate();
  bConfirmed = false;
  bAwaitingConfirmation = false;
  if (CloseUp) CloseUp->Clear();
  ReleaseCapture();
  SetVisibility(ESlateVisibility::Collapsed);
}

void UPhysicalDiceView::NativeDestruct() {
  Stop();
  Super::NativeDestruct();
}
