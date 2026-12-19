#include "UI/BattleHUDWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "FighterPawn.h"
#include "GridOverlayComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Skald_PlayerCharacter.h"
#include "Skald_PlayerController.h"
#include "UI/FighterSelectionWidget.h"
#include "UI/InGameMenuWidget.h"
#include "UI/LockedInFighterEntryWidget.h"

bool ASkaldPlayerController::IsBattlePointerBlocked() const {
  auto Visible = [](const UUserWidget *Widget) {
    return Widget && Widget->IsInViewport() && Widget->IsVisible();
  };
  return !IsLocalController() || UGameplayStatics::IsGamePaused(this) ||
         Visible(InGameMenuWidget.Get()) || Visible(FighterSelectionWidget.Get()) ||
         Visible(BattleResultWidget) || PendingManualSequence.bActive;
}

int32 ASkaldPlayerController::PreviewAbilityRange(
    AFighterPawn *Source, ESkaldAbilitySlot SlotIndex, FName AbilityId,
    UGridOverlayComponent *Grid) const {
  if (!Grid || !Source || HasCommittedBattleCommand() || !IsFriendlyFighter(Source))
    return INDEX_NONE;

  // Do not modify PendingAbilityCommand or CurrentCommandMode on hover.
  FPendingAbilityCommand Preview;
  Preview.SourceFighter = Source;
  Preview.Slot = SlotIndex;
  Preview.AbilityId = AbilityId;
  Preview.Targeting = GetAbilityTargetingInfo(AbilityId);
  if (Preview.Targeting.CommandMode == EBattleCommandMode::None) return INDEX_NONE;
  HighlightAbilityCommandOptions(Preview, Grid);
  return Preview.Targeting.RangeOverride == INDEX_NONE
      ? Source->Stats.AttackRange : Preview.Targeting.RangeOverride;
}

bool UBattleHUDWidget::CanUseBattlePointer() const {
  const auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer());
  return PC && PC->IsLocalController() && IsVisible() && IsInViewport() &&
         !PC->IsBattlePointerBlocked() && !PC->IsLookInputIgnored() &&
         !IsInitiativePromptActive() && !IsManualAttackRollPromptActive() &&
         !IsManualDiceResolutionActive() && !bDiceResolutionActive;
}

void UBattleHUDWidget::StopRangePreview() {
  if (RangePreview == ERangePreview::None) return;
  const auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer());
  if (PC && !PC->HasCommittedBattleCommand()) {
    if (auto *Grid = FindGridOverlay()) Grid->ClearHighlights(true);
  }
  if (HoverDescription.IsValid()) HoverDescription->SetVisibility(ESlateVisibility::Collapsed);
  PreviewPawn.Reset();
  PreviewAbilityId = NAME_None;
  RangePreview = ERangePreview::None;
}

// The compact HUD polls native hover state on its existing 20 Hz refresh.
// Never enter targeting mode or issue a command for a hover.
void UBattleHUDWidget::UpdateRangePreview(AFighterPawn *Primary, AFighterPawn *Opponent) {
  auto *PC = Cast<ASkaldPlayerController>(GetOwningPlayer());
  if (PC && IsInViewport() && IsVisible() && !PC->bShowMouseCursor &&
      !PC->IsBattlePointerBlocked()) PC->SetShowMouseCursor(true);
  if (!PC || !CanUseBattlePointer() || bOrbitPressed || PC->HasCommittedBattleCommand() ||
      (AbilityTriggeredText && AbilityTriggeredText->IsVisible())) {
    StopRangePreview();
    return;
  }
  auto Hot = [](UWidget *Control) {
    return Control && Control->IsVisible() && Control->IsHovered() && Control->GetIsEnabled();
  };
  AFighterPawn *Subject = nullptr;
  ERangePreview Kind = ERangePreview::Attack;
  if (Hot(CompactFriendlyButton.Get())) Subject = Primary;
  else if (Hot(CompactEnemyButton.Get())) Subject = Opponent;
  else if (Hot(AttackButton)) Subject = BoundFighter;
  else if (Hot(MoveButton) || Hot(DisengageButton)) {
    Subject = BoundFighter;
    Kind = Hot(MoveButton) ? ERangePreview::Move : ERangePreview::Disengage;
  }
  const FBattleAbilitySlotDisplay *Ability = nullptr;
  if (!Subject && bBoundFighterIsFriendly && BoundFighter) {
    if (Hot(AbilityButton1)) Ability = FindAbilityDisplay(ESkaldAbilitySlot::Ability1);
    else if (Hot(AbilityButton2)) Ability = FindAbilityDisplay(ESkaldAbilitySlot::Ability2);
    else if (Hot(AbilityButton3)) Ability = FindAbilityDisplay(ESkaldAbilitySlot::Ability3);
    if (Ability) {
      Subject = BoundFighter;
      Kind = ERangePreview::Ability;
    }
  }
  if (!Subject && CompactRoster->IsVisible()) {
    for (const auto &Pair : LockedInFighterEntries) {
      if (Pair.Value && Pair.Value->IsHovered()) { Subject = Pair.Key.Get(); break; }
    }
    if (!Subject && OpponentRoster->IsVisible()) {
      for (const auto &Pair : EnemyLockedInFighterEntries) {
        if (Pair.Value && Pair.Value->IsHovered()) { Subject = Pair.Key.Get(); break; }
      }
    }
  }
  if (!IsValid(Subject) || !Subject->IsAlive()) {
    StopRangePreview();
    return;
  }
  const FName AbilityId = Ability ? Ability->Definition.AbilityId : NAME_None;
  if (Subject == PreviewPawn.Get() && Kind == RangePreview && AbilityId == PreviewAbilityId)
    return;
  StopRangePreview();
  auto *Grid = FindGridOverlay();
  if (!Grid || !Grid->IsCellInBounds(Subject->GetCurrentCell())) return;
  const TCHAR *Mode = TEXT("Attack range");
  int32 Range = Subject->Stats.AttackRange;
  if (Ability) {
    Mode = TEXT("Ability range");
    Range = PC->PreviewAbilityRange(Subject, Ability->Slot, AbilityId, Grid);
    if (Range < 0) return;
    PreviewAbilityId = AbilityId;
  } else if (Kind == ERangePreview::Move) {
    Mode = TEXT("Movement");
    Range = Subject->Stats.Movement;
    Grid->HighlightMovement(Subject);
  } else if (Kind == ERangePreview::Disengage) {
    Mode = TEXT("Disengage");
    Range = Subject->GetDisengageRange();
    if (Range <= 0) return;
    Grid->HighlightDisengage(Subject, Range);
  } else {
    Grid->HighlightAttack(Subject);
  }
  PreviewPawn = Subject;
  RangePreview = Kind;
  HoverDescription->SetText(FText::FromString(FString::Printf(
      TEXT("%s   |   %s  %d"), *Subject->GetFighterId().ToString(), Mode, Range)));
  HoverDescription->SetVisibility(ESlateVisibility::HitTestInvisible);
}

FReply UBattleHUDWidget::NativeOnMouseMove(const FGeometry &Geometry,
                                            const FPointerEvent &Event) {
  if (!bOrbitPressed) return Super::NativeOnMouseMove(Geometry, Event);
  auto *PC = GetOwningPlayer();
  auto *Camera = PC ? Cast<ASkald_PlayerCharacter>(PC->GetPawn()) : nullptr;
  if (!Camera && PC) Camera = Cast<ASkald_PlayerCharacter>(PC->GetViewTarget());
  if (!Event.IsMouseButtonDown(EKeys::RightMouseButton) || !CanUseBattlePointer() ||
      !Camera || !Camera->IsBattleCameraActive() || Camera->IsCameraTransitionActive()) {
    bOrbitPressed = false;
    return FReply::Handled().ReleaseMouseCapture();
  }
  const FVector2D Position = Event.GetScreenSpacePosition();
  const FVector2D Delta = Position - OrbitLast;
  if (!bOrbitStarted && Delta.SizeSquared() < 16.f) return FReply::Handled();
  bOrbitStarted = true;
  OrbitLast = Position;
  Camera->OrbitBattleCamera(Delta * .25);
  return FReply::Handled();
}

FReply UBattleHUDWidget::NativeOnMouseButtonUp(const FGeometry &Geometry,
                                                const FPointerEvent &Event) {
  if (bOrbitPressed && Event.GetEffectingButton() == EKeys::RightMouseButton) {
    bOrbitPressed = false;
    if (auto *PC = GetOwningPlayer()) PC->SetShowMouseCursor(true);
    return FReply::Handled().ReleaseMouseCapture();
  }
  return Super::NativeOnMouseButtonUp(Geometry, Event);
}

void UBattleHUDWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent &Event) {
  if (bOrbitPressed && IsVisible()) {
    if (auto *PC = GetOwningPlayer()) PC->SetShowMouseCursor(true);
  }
  bOrbitPressed = false;
  bOrbitStarted = false;
  Super::NativeOnMouseCaptureLost(Event);
}
