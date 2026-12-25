#include "UI/AttackFeedback.h"
#include "Skald_PlayerController.h"
#include "UI/W_DiceResolutionPanel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UAttackFeedback::RebuildWidget() {
  if (WidgetTree && !WidgetTree->RootWidget) {
    auto *Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;
    auto *Fit = WidgetTree->ConstructWidget<UScaleBox>();
    Fit->SetStretch(EStretch::ScaleToFit);
    Fit->SetStretchDirection(EStretchDirection::DownOnly);
    auto *Bounds = Root->AddChildToCanvas(Fit);
    Bounds->SetAnchors(FAnchors(.13f,.30f,.87f,.70f));
    Bounds->SetOffsets(FMargin(0));
    Frame = WidgetTree->ConstructWidget<UBorder>();
    auto *Cell = CastChecked<UScaleBoxSlot>(Fit->AddChild(Frame.Get()));
    Cell->SetHorizontalAlignment(HAlign_Center);
    Cell->SetVerticalAlignment(VAlign_Center);
    Frame->SetPadding(FMargin(48,23));
    if (auto *Art = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir() / TEXT("SkaldHUD/Frame.jpg"))) {
      FSlateBrush Brush;
      Brush.SetResourceObject(Art);
      Brush.DrawAs = ESlateBrushDrawType::Box;
      Brush.Margin = FMargin(.15f);
      Brush.ImageSize = FVector2D(132,132);
      Frame->SetBrush(Brush);
    } else Frame->SetBrushColor(FLinearColor(.025f,.016f,.01f));
    auto *Body = WidgetTree->ConstructWidget<UVerticalBox>();
    Frame->SetContent(Body);
    auto Label = [&](int32 Size) {
      auto *Text = WidgetTree->ConstructWidget<UTextBlock>();
      Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",Size));
      Text->SetShadowColorAndOpacity(FLinearColor::Black);
      Text->SetShadowOffset(FVector2D(1,2));
      Text->SetColorAndOpacity(FSlateColor(FLinearColor(1,.94f,.82f)));
      Text->SetWrapTextAt(550);
      Text->SetJustification(ETextJustify::Center);
      Body->AddChildToVerticalBox(Text)->SetPadding(FMargin(0,2));
      return Text;
    };
    Headline = Label(23);
    Breakdown = Label(20);
  }
  return Super::RebuildWidget();
}

void UAttackFeedback::Present(const FDiceRollResult &Result, const FString &TargetName) {
  if (!Frame.IsValid()) return;
  int32 Hits = 0, Crits = 0, Misses = 0;
  TArray<FString> Rolls;
  for (const auto &Die : Result.DiceOutcomes) {
    if (!Die.bHit) ++Misses;
    else if (Die.bCritical) ++Crits;
    else ++Hits;
    Rolls.Add(FString::Printf(TEXT("%d %s"), Die.RollValue,
        !Die.bHit ? TEXT("miss") : Die.bCritical ? TEXT("crit") : TEXT("hit")));
  }
  if (Rolls.IsEmpty()) {
    Crits = Result.CriticalHitCount;
    Hits = FMath::Max(0, Result.HitCount - Crits);
    Misses = Result.MissCount;
  }
  bCritical = Crits > 0;
  const bool bLanded = bCritical || Hits > 0 || Result.TotalDamage > 0;
  const TCHAR *Verdict = Result.CoverFace>0 && Result.CoverFace<4 ? TEXT("BLOCKED BY COVER") : bCritical ? TEXT("CRITICAL HIT") : bLanded ? TEXT("HIT") : TEXT("MISS");
  const FString Title = bLanded ? FString::Printf(TEXT("%s\n%d damage"),Verdict,Result.TotalDamage)
                                : FString(Verdict);
  Headline->SetText(FText::FromString(Title));
  Headline->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", bCritical ? 39 : 33));
  Headline->SetColorAndOpacity(FSlateColor(bCritical ? FLinearColor(1,.64f,.12f)
      : bLanded ? FLinearColor(.48f,1,.75f) : FLinearColor(.78f,.84f,.97f)));
  if (Result.CoverFace) Rolls.Insert(FString::Printf(TEXT("Cover %d"),Result.CoverFace),0);
  if (Result.FriendlyFireFace) Rolls.Insert(FString::Printf(TEXT("%s %d"),
      Result.FriendlyFireFace<=3 ? TEXT("Redirect") : TEXT("On target"),Result.FriendlyFireFace),0);
  const FString Detail = Rolls.Num() > 5 && !Result.FriendlyFireFace && !Result.CoverFace
      ? FString::Printf(TEXT("%d hits   %d crits   %d misses"),Hits,Crits,Misses)
      : FString::Join(Rolls,TEXT("    "));
  Breakdown->SetText(FText::FromString(TargetName.IsEmpty() || Detail.IsEmpty()
      ? TargetName + Detail : TargetName + TEXT("    /    ") + Detail));
  Age = 0.f;
  Duration = bCritical ? 2.05f : 1.6f;
  const auto* PC = GetOwningPlayer<ASkaldPlayerController>();
  Frame->SetRenderOpacity(PC && PC->IsRollOnScreen() ? 0.f : 1.f);
  Frame->SetRenderScale(FVector2D(1,1));
  SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UAttackFeedback::NativeTick(const FGeometry &Geometry, float Seconds) {
  Super::NativeTick(Geometry, Seconds);
  // Let the configured face hold finish without delaying game logic.
  if (Frame.IsValid()) {
    const auto* PC = GetOwningPlayer<ASkaldPlayerController>();
    if (PC && PC->IsRollOnScreen()) {
      Frame->SetRenderOpacity(0.f);
      // A new roll may start before the preceding recap has faded. Discard
      // that recap while leaving an as-yet-unshown result waiting for its hold.
      if (Age > 0.f) SetVisibility(ESlateVisibility::Collapsed);
      return;
    }
  }
  Age += Seconds;
  if (Age >= Duration || !Frame.IsValid()) {
    SetVisibility(ESlateVisibility::Collapsed);
    return;
  }
  const float Pulse = FMath::Sin(PI * FMath::Clamp(Age / .26f,0.f,1.f));
  const float Zoom = 1.f + (bCritical ? .105f : .025f) * Pulse;
  Frame->SetRenderScale(FVector2D(Zoom,Zoom));
  Frame->SetRenderOpacity(1.f - FMath::SmoothStep(Duration - .32f,Duration,Age));
}
