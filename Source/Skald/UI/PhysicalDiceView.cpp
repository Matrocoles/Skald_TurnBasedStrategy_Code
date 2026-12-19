#include "UI/PhysicalDiceView.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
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
    auto *Area = WidgetTree->ConstructWidget<USizeBox>();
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
  if (!Target) {
    Target = NewObject<UTextureRenderTarget2D>(this);
    Target->RenderTargetFormat = RTF_RGBA8;
    Target->ClearColor = FLinearColor::Black;
    Target->InitAutoFormat(960, 720);
    Target->UpdateResourceImmediate(true);
    FSlateBrush Brush;
    Brush.SetResourceObject(Target);
    Brush.ImageSize = FVector2D(576,432);
    Picture->SetBrush(Brush);
  }
  Picture->GetParent()->SetVisibility(ESlateVisibility::HitTestInvisible);
  CurrentRoll = Id;
  Heading->SetText(FText::FromString(bInitiative ? TEXT("INITIATIVE") : TEXT("ATTACK ROLL")));
  Readout->SetText(NSLOCTEXT("SkaldDiceHUD","Rolling","Rolling..."));
  auto *Arena = Actors[0];
  Capture = NewObject<USceneCaptureComponent2D>(Arena, NAME_None, RF_Transient);
  Capture->TextureTarget = Target;
  Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
  Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
  for (auto *Actor : Actors) Capture->ShowOnlyActors.Add(Actor);
  Capture->bCaptureEveryFrame = false;
  Capture->bCaptureOnMovement = false;
  Capture->FOVAngle = 56.f;
  Capture->PostProcessSettings.bOverride_MotionBlurAmount = true;
  Capture->PostProcessSettings.MotionBlurAmount = 0;
  const double Width = FMath::Max(Extent.Y, Extent.X * 4.0 / 3.0);
  const double Height = Width * 1.12 / FMath::Tan(FMath::DegreesToRadians(28.0)) + Extent.Z * .45;
  Capture->SetWorldLocationAndRotation(Arena->GetActorLocation() + FVector(0,0,Height),
                                       FRotator(-90,0,0));
  Capture->RegisterComponent();
  Capture->CaptureScene();
  FrameDelay = 1.f / 30.f;
  Lifetime = 15.f;
  SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UPhysicalDiceView::NativeTick(const FGeometry &Geometry, float Seconds) {
  Super::NativeTick(Geometry, Seconds);
  Lifetime -= Seconds;
  if (Lifetime <= 0.f) { Stop(); return; }
  FrameDelay -= Seconds;
  if (IsValid(Capture.Get()) && FrameDelay <= 0.f) {
    Capture->CaptureScene();
    FrameDelay = 1.f / 30.f;
  }
}

void UPhysicalDiceView::AwaitConfirmation(const FGuid &Id) {
  if (CurrentRoll != Id || !Capture) return;
  ReleaseCapture();
  Picture->GetParent()->SetVisibility(ESlateVisibility::Collapsed);
  Readout->SetText(NSLOCTEXT("SkaldDiceHUD","Awaiting","Confirming roll..."));
}

void UPhysicalDiceView::Reveal(const FGuid &Id, const TArray<int32> &Values, bool bServerConfirmation) {
  if (CurrentRoll != Id || !Readout) return;
  // Replays have independent physics. Never freeze a speculative face next to
  // a different confirmed value.
  if (bServerConfirmation || !IsValid(Capture.Get())) {
    Picture->GetParent()->SetVisibility(ESlateVisibility::Collapsed);
  } else {
    Capture->CaptureScene();
  }
  ReleaseCapture();
  FString Faces;
  for (int32 Value : Values) {
    if (!Faces.IsEmpty()) Faces += TEXT("    ");
    Faces += FString::FromInt(Value);
  }
  Readout->SetText(FText::FromString(Faces));
  Lifetime = 1.65f;
}

void UPhysicalDiceView::ReleaseCapture() {
  if (IsValid(Capture.Get())) Capture->DestroyComponent();
  Capture = nullptr;
}

void UPhysicalDiceView::Stop() {
  CurrentRoll.Invalidate();
  ReleaseCapture();
  SetVisibility(ESlateVisibility::Collapsed);
}

void UPhysicalDiceView::NativeDestruct() {
  Stop();
  Super::NativeDestruct();
}
