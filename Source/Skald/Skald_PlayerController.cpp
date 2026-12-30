#include "Skald_PlayerController.h"
#include "ArtOfWar.h"
#include "FourArmies.h"
#include "PresentationRules.h"
#include "CampaignWarband.h"
#include "Maritime.h"
#include "UI/OpeningChoiceWidget.h"
#include "UI/RevoltChoiceWidget.h"
#include "CampaignDeployment.h"
#include "Skald_GameUserSettings.h"
#include "Skald_AIController.h"

#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "ChoosePlayerWidget.h"
#include "Components/InputComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "FighterDataLibrary.h"
#include "FighterPawn.h"
#include "FactionCursorData.h"
#include "Abilities/SkaldAbilityComponent.h"
#include "Abilities/SkaldAbilityTypes.h"
#include "GridBattleManager.h"
#include "ChampionRules.h"
#include "GridOverlayComponent.h"
#include "GridOverlayActor.h"
#include "InputCoreTypes.h"
#include "Internationalization/Text.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "BattleOpening.h"
#include "Skald.h"
#include "SkaldTypes.h"
#include "Skald_GameInstance.h"
#include "Skald_GameMode.h"
#include "Skald_BattleGameMode.h"
#include "Skald_BattleLevelManager.h"
#include "SkaldLogging.h"
#include "Skald_GameState.h"
#include "Skald_PlayerState.h"
#include "Skald_PlayerCharacter.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "TimerManager.h"
#include "SkaldDiceManager.h"
#include "SkaldDiceModule.h"
#include "SkaldDiceOverlayWidget.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SkaldDiceResultWidget.h"
#include "UI/BattleHUDWidget.h"
#include "UI/BattleResultWidget.h"
#include "UI/PhysicalDiceView.h"
#include "UI/FighterSelectionWidget.h"
#include "UI/InGameMenuWidget.h"
#include "UI/SkaldMainHUDWidget.h"
#include "UI/SkaldUIHelpers.h"
#include "UObject/ConstructorHelpers.h"
#include "WorldMap.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Sound/SoundBase.h"

#include "Misc/EngineVersionComparison.h"
#include "Misc/ScopeExit.h"
#include "Misc/CoreDelegates.h"
#if UE_VERSION_OLDER_THAN(5, 5, 0)
#include "UObject/CoreUObjectDelegates.h"
#else
#include "UObject/UObjectGlobals.h"
#endif

#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/ICursor.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWidget.h"
#include "Widgets/SWindow.h"

#include "Net/UnrealNetwork.h"
#include "UObject/EnumProperty.h"

void UFactionCursorWidget::InitializeCursor(UTexture2D *InTexture,
                                            const FVector2D &InHotspot,
                                            const FVector2D &InDrawSize) {
  CursorTexture = InTexture;
  CursorHotspot = InHotspot;
  CursorDrawSize = InDrawSize;
  RefreshCursorAppearance();
}

TSharedRef<SWidget> UFactionCursorWidget::RebuildWidget() {
  CursorImage = nullptr;
  RootPanel = nullptr;

  if (!WidgetTree) {
    WidgetTree = NewObject<UWidgetTree>(this, TEXT("FactionCursorTree"));
  } else {
    WidgetTree->RootWidget = nullptr;
  }

  RootPanel = WidgetTree->ConstructWidget<UCanvasPanel>(
      UCanvasPanel::StaticClass(), TEXT("CursorRoot"));
  WidgetTree->RootWidget = RootPanel;

  CursorImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
                                                    TEXT("CursorImage"));
  if (RootPanel && CursorImage) {
    if (UCanvasPanelSlot *CanvasSlot =
            RootPanel->AddChildToCanvas(CursorImage)) {
      CanvasSlot->SetAutoSize(true);
      CanvasSlot->SetAnchors(FAnchors(0.f));
      CanvasSlot->SetAlignment(FVector2D::ZeroVector);
    }
  }

  RefreshCursorAppearance();
  return Super::RebuildWidget();
}

void UFactionCursorWidget::ReleaseSlateResources(bool bReleaseChildren) {
  Super::ReleaseSlateResources(bReleaseChildren);
  CursorImage = nullptr;
  RootPanel = nullptr;
}

void UFactionCursorWidget::RefreshCursorAppearance() {
  if (!CursorImage) {
    return;
  }

  if (CursorTexture) {
    const FVector2D TextureSize(CursorTexture->GetSizeX(),
                                CursorTexture->GetSizeY());
    const FVector2D DesiredSize = CursorDrawSize.IsNearlyZero()
                                      ? TextureSize
                                      : CursorDrawSize;
    CursorImage->SetBrushFromTexture(CursorTexture);
    CursorImage->SetDesiredSizeOverride(DesiredSize);
  } else {
    CursorImage->SetBrushFromTexture(nullptr);
    CursorImage->SetDesiredSizeOverride(FVector2D::ZeroVector);
  }

  if (UCanvasPanelSlot *CursorCanvasSlot =
          Cast<UCanvasPanelSlot>(CursorImage->Slot)) {
    CursorCanvasSlot->SetPosition(-CursorHotspot);
  }
}

namespace {
FString ResolvePlayerName(const ASkaldPlayerState *PlayerState,
                          const TCHAR *Context) {
  if (!PlayerState) {
    return TEXT("Neutral");
  }

  return PlayerState->GetResolvedPlayerName(Context);
}

constexpr const TCHAR *PendingBattleAttackError =
    TEXT("A battle is already being prepared. Please wait for it to begin.");
constexpr const TCHAR *PendingBattlePhaseError =
    TEXT("Cannot end the phase while a battle is awaiting confirmation.");

constexpr float FighterDeathEffectHeightOffset = 120.f;

namespace {

bool IsImmediateMovementAbilityId(const FName &AbilityId) {
  return AbilityId == TEXT("Ability_Orc_Skirmish") ||
         AbilityId == TEXT("Ability_Goblin_Elite");
}

} // namespace

constexpr int32 VeilStepRange = 3;
const FColor VeilStepHighlightColor(128, 64, 255, 215);
const FName VeilStepAbilityId(TEXT("Ability_Elf_Skirmish"));

bool IsCursorOverInteractableSlateWidget(const UWidget *OverviewHUD = nullptr) {
  if (!FSlateApplication::IsInitialized()) {
    return false;
  }

  FSlateApplication &SlateApp = FSlateApplication::Get();
  const FVector2D CursorPos = SlateApp.GetCursorPos();

  TArray<TSharedRef<SWindow>> Windows = SlateApp.GetTopLevelWindows();
  if (Windows.Num() == 0) {
    return false;
  }

  const FWidgetPath WidgetPath =
      SlateApp.LocateWindowUnderMouse(CursorPos, Windows);

  for (int32 Index = WidgetPath.Widgets.Num() - 1; Index >= 0; --Index) {
    const TSharedRef<SWidget> Widget = WidgetPath.Widgets[Index].Widget;
    if (!Widget->GetVisibility().IsHitTestVisible()) {
      continue;
    }

    // Ignore the underlying viewport; everything else should block world
    // clicks so UI buttons don't lose their press/release sequence.
    if (Widget->GetTypeAsString() == TEXT("SViewport")) {
      if (OverviewHUD) {
        break; // PIE editor ancestors above the viewport cannot consume a map press.
      }
      continue;
    }

    if (OverviewHUD && OverviewHUD->GetCachedWidget().Get() == &Widget.Get()) {
      continue; // The focusable main HUD itself is not a control.
    }
    // Treat only interactive/focusable widgets as input blockers. Using
    // IsEnabled() here is too broad because many layout-only Slate widgets are
    // enabled by default, which can incorrectly swallow world-map/battle clicks.
    if (Widget->IsInteractable() || Widget->SupportsKeyboardFocus()) {
      return true;
    }
  }

  return false;
}

bool HasUsableLocalViewport(const ASkaldPlayerController* Controller) {
  if (!Controller) {
    return false;
  }
  const ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer();
  return LocalPlayer != nullptr && LocalPlayer->ViewportClient != nullptr;
}
}

void ASkaldPlayerController::ClientRecordTerminalMatchResult_Implementation(
    int32 WinnerId, int32 LocalPlayerId) {
  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    GI->RecordTerminalMatchResult(WinnerId, LocalPlayerId);
  }
}

bool ASkaldPlayerController::BroadcastPhysicalDiceRoll(
    UWorld *World, const FGuid &RollId, int32 PlayerDice, int32 EnemyDice,
    bool bForInitiative, FLinearColor PlayerColor, FLinearColor EnemyColor,
    int32 HitTarget, int32 StrategicRound, const FString &Roller) {
  if (!World || World->bIsTearingDown || World->GetNetMode() == NM_Client ||
      !RollId.IsValid()) {
    return false;
  }

  UGameInstance *GameInstance = World->GetGameInstance();
  USkaldDiceManager *DiceManager =
      GameInstance ? GameInstance->GetSubsystem<USkaldDiceManager>() : nullptr;
  if (!DiceManager) {
    return false;
  }
  if (DiceManager->IsRollActive(RollId)) {
    return true;
  }

  // Only remote owning connections need pose messages. The host sees the server dice.
  TArray<TWeakObjectPtr<ASkaldPlayerController>> Recipients;
  for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It) {
    if (ASkaldPlayerController *PC = Cast<ASkaldPlayerController>(*It);
        PC && PC->GetNetConnection() && !PC->IsLocalController()) {
      Recipients.Add(PC);
    }
  }

  USkaldDiceManager::FSendRollSnapshot SendSnapshot;
  if (!Recipients.IsEmpty()) {
    SendSnapshot = [Recipients, RollId](const TArray<FTransform> &Poses,
                                        const TArray<int32> &Results) {
      for (const auto &Recipient : Recipients) {
        if (ASkaldPlayerController *PC = Recipient.Get()) {
          if (Results.IsEmpty()) {
            PC->ClientUpdatePhysicalDiceRoll(RollId, Poses);
          } else {
            PC->ClientFinishPhysicalDiceRoll(RollId, Poses, Results);
          }
        }
      }
    };
  }

  const FGuid ServerRollId = DiceManager->StartAuthoritativeRoll(
      PlayerDice, EnemyDice, bForInitiative, PlayerColor, EnemyColor, RollId,
      MoveTemp(SendSnapshot));
  if (!ServerRollId.IsValid()) {
    return false;
  }

  for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It) {
    if (ASkaldPlayerController *PC = Cast<ASkaldPlayerController>(*It);
        PC && PC->IsLocalController() && PC->DiceView) {
      PC->DiceView->Describe(RollId, HitTarget, StrategicRound, Roller);
    }
  }
  TArray<FTransform> InitialPoses;
  DiceManager->GetRollPoses(RollId, InitialPoses);
  for (const auto &Recipient : Recipients) {
    if (ASkaldPlayerController *PC = Recipient.Get()) {
      PC->ClientStartPhysicalDiceRoll(RollId, PlayerDice, EnemyDice,
                                     bForInitiative, PlayerColor, EnemyColor, InitialPoses, HitTarget, StrategicRound, Roller);
    }
  }
  return true;
}

ASkald_BattleGameMode *ASkaldPlayerController::ResolveBattleGameMode() {
  if (UWorld *World = GetWorld()) {
    if (ASkald_BattleGameMode *BattleGM =
            World->GetAuthGameMode<ASkald_BattleGameMode>()) {
      return BattleGM;
    }
  }

  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    return GI->GetActiveBattleGameMode();
  }

  return nullptr;
}


namespace {
void LogWidgetCreationContext(const ASkaldPlayerController* Controller,
                              const TCHAR* Callsite) {
  if (!Controller) {
    return;
  }

  const ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer();
  const FString ClassName = Controller->GetClass() ? Controller->GetClass()->GetName() : FString();
  const FString InstanceName = Controller->GetName();
  const bool bIsAI = Controller->IsA<ASkaldAIController>() ||
                     ClassName.Contains(TEXT("AiController"), ESearchCase::IgnoreCase) ||
                     ClassName.Contains(TEXT("AIController"), ESearchCase::IgnoreCase) ||
                     InstanceName.Contains(TEXT("AiController"), ESearchCase::IgnoreCase) ||
                     InstanceName.Contains(TEXT("AIController"), ESearchCase::IgnoreCase);
  UE_LOG(LogSkaldBattle, Warning,
         TEXT("WidgetTrace[%s]: Controller=%s Class=%s LocalController=%d LocalPlayerController=%d Player=%s LocalPlayer=%s IsAIIdentity=%d"),
         Callsite,
         *Controller->GetName(),
         *GetNameSafe(Controller->GetClass()),
         Controller->IsLocalController() ? 1 : 0,
         Controller->IsLocalPlayerController() ? 1 : 0,
         *GetNameSafe(Controller->Player),
         *GetNameSafe(LocalPlayer),
         bIsAI ? 1 : 0);
}

bool IsAIControllerIdentity_PlayerController(const ASkaldPlayerController* Controller) {
  if (!Controller) {
    return false;
  }

  if (Controller->IsA<ASkaldAIController>()) {
    return true;
  }

  if (const ASkaldPlayerState* PS = Controller->GetPlayerState<ASkaldPlayerState>()) {
    if (PS->bIsAI) {
      return true;
    }
  }

  const FString ClassName = Controller->GetClass() ? Controller->GetClass()->GetName() : FString();
  const FString InstanceName = Controller->GetName();
  return ClassName.Contains(TEXT("AiController"), ESearchCase::IgnoreCase) ||
         ClassName.Contains(TEXT("AIController"), ESearchCase::IgnoreCase) ||
         InstanceName.Contains(TEXT("AiController"), ESearchCase::IgnoreCase) ||
         InstanceName.Contains(TEXT("AIController"), ESearchCase::IgnoreCase);
}
}

ASkaldPlayerController::ASkaldPlayerController() {
  TurnManager = nullptr;
  HUDRef = nullptr;
  MainHUD = nullptr;
  BattleHudWidget = nullptr;
  BattleResultWidget = nullptr;
  CurrentCommandMode = EBattleCommandMode::None;
  bHasInitialized = false;
  CurrentFaction = ESkaldFaction::None;
  ActiveCursorTrailFX = nullptr;
  ActiveCursorTrailTemplate.Reset();
  ActiveCursorTrailOffset = FVector::ZeroVector;
  bWasHoveringInteractable = false;

  bShowMouseCursor = true;
  bEnableClickEvents = true;
  bEnableMouseOverEvents = true;
  DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;

  // Default to the native HUD widget class. This avoids loading a
  // blueprint-derived widget that may not exist or may be corrupt.
  MainHUDClass = USkaldMainHUDWidget::StaticClass();
  BattleHUDWidgetClass = UBattleHUDWidget::StaticClass();
  FighterSelectionWidgetClass = UFighterSelectionWidget::StaticClass();
  VictoryWidgetClass = UBattleResultWidget::StaticClass();
  InGameMenuWidgetClass = UInGameMenuWidget::StaticClass();
  bBattleHUDVisible = false;
  bBattleHUDReadyToShow = false;
  bPendingLocalSelectionRefresh = false;
  LastTurnOwnershipBattlePhase = EBattlePhase::None;

  static ConstructorHelpers::FClassFinder<UChoosePlayerWidget> ChooseBP(
      TEXT("/Game/Blueprints/UI/Skald_ChoosePlayerWidget"));
  if (ChooseBP.Succeeded()) {
    ChoosePlayerWidgetClass = ChooseBP.Class;
  }

  if (!HitCameraShakeClass || !MissCameraShakeClass) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ASkaldPlayerController camera shake classes unset. Assign Blueprint overrides in defaults to enable feedback."));
  }
}

void ASkaldPlayerController::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty> &OutLifetimeProps) const {
  Super::GetLifetimeReplicatedProps(OutLifetimeProps);

  DOREPLIFETIME(ASkaldPlayerController, TurnManager);
}

void ASkaldPlayerController::CacheGameReferences() {
  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  bool bNeedsRetry = false;

  ASkaldGameState *WorldGameState = World->GetGameState<ASkaldGameState>();
  if (CachedGameState != WorldGameState) {
    if (CachedGameState) {
      CachedGameState->OnPlayersUpdated.RemoveDynamic(
          this, &ASkaldPlayerController::HandlePlayersUpdated);
      CachedGameState->OnTurnIndexChanged.RemoveDynamic(
          this, &ASkaldPlayerController::HandleTurnIndexChanged);
      CachedGameState->OnActivePlayerChanged.RemoveDynamic(
          this, &ASkaldPlayerController::HandleActivePlayerChanged);
      CachedGameState->OnBattleEntriesUpdated.RemoveDynamic(
          this, &ASkaldPlayerController::HandleBattleEntriesUpdated);
    }
    CachedGameState = WorldGameState;
  }

    if (CachedGameState) {
      if (!CachedGameState->OnPlayersUpdated.IsAlreadyBound(
              this, &ASkaldPlayerController::HandlePlayersUpdated)) {
        CachedGameState->OnPlayersUpdated.AddDynamic(
            this, &ASkaldPlayerController::HandlePlayersUpdated);
      }
      if (!CachedGameState->OnTurnIndexChanged.IsAlreadyBound(
              this, &ASkaldPlayerController::HandleTurnIndexChanged)) {
        CachedGameState->OnTurnIndexChanged.AddDynamic(
            this, &ASkaldPlayerController::HandleTurnIndexChanged);
      }
      if (!CachedGameState->OnActivePlayerChanged.IsAlreadyBound(
              this, &ASkaldPlayerController::HandleActivePlayerChanged)) {
        CachedGameState->OnActivePlayerChanged.AddDynamic(
            this, &ASkaldPlayerController::HandleActivePlayerChanged);
      }
      if (!CachedGameState->OnBattleEntriesUpdated.IsAlreadyBound(
              this, &ASkaldPlayerController::HandleBattleEntriesUpdated)) {
        CachedGameState->OnBattleEntriesUpdated.AddDynamic(
            this, &ASkaldPlayerController::HandleBattleEntriesUpdated);
      }
  } else {
    bNeedsRetry = true;
    UE_LOG(LogSkald, Verbose,
           TEXT("ASkaldPlayerController deferring GameState caching; not yet replicated."));
  }

  if (!IsValid(CachedGameMode)) {
    CachedGameMode = nullptr;
  }

  if (!CachedGameMode && World->GetNetMode() != NM_Client) {
    CachedGameMode = World->GetAuthGameMode<ASkaldGameMode>();
    if (!CachedGameMode) {
      bNeedsRetry = true;
      UE_LOG(LogSkald, Verbose,
             TEXT("ASkaldPlayerController waiting for GameMode replication."));
    }
  }

  USkaldGameInstance *ResolvedGameInstance = GetGameInstance<USkaldGameInstance>();
  if (CachedGameInstance && CachedGameInstance != ResolvedGameInstance) {
    CachedGameInstance->OnFactionsUpdated.RemoveDynamic(
        this, &ASkaldPlayerController::HandleFactionsUpdated);
    CachedGameInstance->OnBattleMapStateChanged.RemoveDynamic(
        this, &ASkaldPlayerController::HandleBattleMapStateChanged);
  }
  CachedGameInstance = ResolvedGameInstance;

  if (CachedGameInstance) {
    if (!CachedGameInstance->OnFactionsUpdated.IsAlreadyBound(
            this, &ASkaldPlayerController::HandleFactionsUpdated)) {
      CachedGameInstance->OnFactionsUpdated.AddDynamic(
          this, &ASkaldPlayerController::HandleFactionsUpdated);
    }
    CachedGameInstance->OnBattleMapStateChanged.RemoveDynamic(
        this, &ASkaldPlayerController::HandleBattleMapStateChanged);
    CachedGameInstance->OnBattleMapStateChanged.AddDynamic(
        this, &ASkaldPlayerController::HandleBattleMapStateChanged);

    if (CachedGameInstance->bIsInBattleMap && !bIsBattleMap) {
      HandleBattleMapStateChanged(true);
    }
  } else {
    bNeedsRetry = true;
    UE_LOG(LogSkald, Verbose,
           TEXT("ASkaldPlayerController waiting for GameInstance initialisation."));
  }

  FTimerManager &TimerManager = World->GetTimerManager();
  if (bNeedsRetry) {
    if (!TimerManager.IsTimerActive(GameReferenceRetryHandle)) {
      constexpr float RetryDelaySeconds = 0.1f;
      TimerManager.SetTimer(GameReferenceRetryHandle, this,
                            &ASkaldPlayerController::CacheGameReferences,
                            RetryDelaySeconds, false);
    }
  } else {
    TimerManager.ClearTimer(GameReferenceRetryHandle);
  }
}

bool ASkaldPlayerController::TryUseAbilitySlot(ESkaldAbilitySlot Slot) {
  if (!HasAuthority()) {
    ServerTryUseAbilitySlot(Slot);
    return false;
  }

  FText FailureReason;

  if (!SelectedFighter) {
    FailureReason = NSLOCTEXT("SkaldAbilities", "AbilityNoSelection",
                               "Select a fighter before using abilities.");
  } else if (!IsFriendlyFighter(SelectedFighter)) {
    FailureReason = NSLOCTEXT("SkaldAbilities", "AbilityEnemyFighter",
                               "Cannot trigger abilities on enemy fighters.");
  } else if (USkaldAbilityComponent *AbilityComponent =
                 SelectedFighter->GetAbilityComponent()) {
    const FSkaldAbilityState *AbilityState =
        AbilityComponent->FindAbilityState(Slot);
    const FName AbilityId = AbilityState && AbilityState->Definition.IsValid()
                                ? AbilityState->Definition.AbilityId
                                : NAME_None;
    if (IsVeilStepAbility(AbilityComponent, Slot) ||
        GetAbilityTargetingInfo(AbilityId).CommandMode != EBattleCommandMode::None) {
      FailureReason = NSLOCTEXT("SkaldAbilities", "AbilityRequiresTarget",
                               "Select a valid target.");
    } else if (AbilityComponent->TryBeginAbility(Slot, FailureReason)) {
      if (IsImmediateMovementAbilityId(AbilityId)) {
        if (SelectedFighter->IsCurrentlyActive()) {
          LockedActiveFighter = SelectedFighter;
          BeginMoveMode();
        }
      }
      UpdateBattleHUDButtons();
      return true;
    }
  } else {
    FailureReason = NSLOCTEXT("SkaldAbilities", "AbilityComponentMissing",
                               "This fighter has no abilities configured.");
  }

  if (!FailureReason.IsEmpty()) {
    NotifyActionError(FailureReason.ToString());
  }

  return false;
}

void ASkaldPlayerController::HandleAbilityInput(ESkaldAbilitySlot Slot) {
  if (!CanCreateLocalUIWidget()) {
    return;
  }

  if (HandleAbilityTargetingInput(Slot)) {
    return;
  }

  TryUseAbilitySlot(Slot);
}

void ASkaldPlayerController::ServerTryUseAbilitySlot_Implementation(
    ESkaldAbilitySlot Slot) {
  TryUseAbilitySlot(Slot);
}

bool ASkaldPlayerController::IsVeilStepAbility(
    const USkaldAbilityComponent *AbilityComp, ESkaldAbilitySlot Slot) const {
  if (!AbilityComp) {
    return false;
  }

  const FSkaldAbilityState *State = AbilityComp->FindAbilityState(Slot);
  if (!State || !State->Definition.IsValid()) {
    return false;
  }

  return State->Definition.AbilityId == VeilStepAbilityId;
}

bool ASkaldPlayerController::TryBeginVeilStepTargeting(ESkaldAbilitySlot Slot) {
  if (!SelectedFighter) {
    return false;
  }

  USkaldAbilityComponent *AbilityComponent =
      SelectedFighter->GetAbilityComponent();
  if (!AbilityComponent) {
    const FText ErrorText = NSLOCTEXT(
        "SkaldAbilities", "AbilityComponentMissing",
        "This fighter has no abilities configured.");
    NotifyActionError(ErrorText.ToString());
    return true;
  }

  if (!IsVeilStepAbility(AbilityComponent, Slot)) {
    return false;
  }

  if (!IsFriendlyFighter(SelectedFighter)) {
    const FText ErrorText = NSLOCTEXT(
        "SkaldAbilities", "AbilityEnemyFighter",
        "Cannot trigger abilities on enemy fighters.");
    NotifyActionError(ErrorText.ToString());
    return true;
  }

  FText FailureReason;
  if (!AbilityComponent->CanActivateAbility(Slot, &FailureReason)) {
    if (!FailureReason.IsEmpty()) {
      NotifyActionError(FailureReason.ToString());
    }
    return true;
  }

  BeginVeilStepTargeting(SelectedFighter, Slot);
  return true;
}

void ASkaldPlayerController::BeginVeilStepTargeting(AFighterPawn *Fighter,
                                                    ESkaldAbilitySlot Slot) {
  if (!Fighter) {
    return;
  }

  CancelCommandMode();
  PendingVeilStepSlot = Slot;
  PendingVeilStepFighter = Fighter;
  CurrentCommandMode = EBattleCommandMode::VeilStep;

  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    HighlightVeilStepOptions(Fighter, Grid);
  }
}

void ASkaldPlayerController::HighlightVeilStepOptions(
    AFighterPawn *Fighter, UGridOverlayComponent *Grid) const {
  if (!Fighter || !Grid) {
    return;
  }

  Grid->ClearHighlights();

  const FColor SelectionColor = Grid->SelectionHighlightColor.ToFColor(true);
  const TArray<FIntPoint> CurrentCells = Fighter->GetOccupiedCells();
  const FIntPoint CurrentAnchor = Fighter->GetCurrentCell();
  for (const FIntPoint &Cell : CurrentCells) {
    Grid->HighlightCell(Cell, SelectionColor, 0.f, false);
  }

  const int32 GridWidth = Grid->GetWidth();
  const int32 GridHeight = Grid->GetLength();

  for (int32 Y = 0; Y < GridHeight; ++Y) {
    for (int32 X = 0; X < GridWidth; ++X) {
      const FIntPoint Anchor(X, Y);
      if (Anchor == CurrentAnchor) {
        continue;
      }

      if (!IsVeilStepDestinationValid(Fighter, Grid, Anchor)) {
        continue;
      }

      const TArray<FIntPoint> TargetCells = Fighter->GetOccupiedCells(Anchor);
      for (const FIntPoint &Cell : TargetCells) {
        Grid->HighlightCell(Cell, VeilStepHighlightColor, 0.f, false);
      }
    }
  }
}

bool ASkaldPlayerController::FindBestVeilStepAnchor(
    AFighterPawn *Fighter, UGridOverlayComponent *Grid,
    const FIntPoint &ClickedCell, FIntPoint &OutAnchor) const {
  if (!Fighter || !Grid) {
    return false;
  }

  const int32 FootprintSize = Fighter->GetFootprintSideLength();
  bool bFoundAnchor = false;
  int32 BestDistance = MAX_int32;

  for (int32 Dy = 0; Dy < FootprintSize; ++Dy) {
    for (int32 Dx = 0; Dx < FootprintSize; ++Dx) {
      const FIntPoint Candidate = ClickedCell - FIntPoint(Dx, Dy);
      if (!IsVeilStepDestinationValid(Fighter, Grid, Candidate)) {
        continue;
      }

      const int32 DistanceToClick = FMath::Max(
          FMath::Abs(Candidate.X - ClickedCell.X),
          FMath::Abs(Candidate.Y - ClickedCell.Y));

      if (!bFoundAnchor || DistanceToClick < BestDistance) {
        BestDistance = DistanceToClick;
        OutAnchor = Candidate;
        bFoundAnchor = true;
      }
    }
  }

  if (bFoundAnchor) {
    return true;
  }

  if (IsVeilStepDestinationValid(Fighter, Grid, ClickedCell)) {
    OutAnchor = ClickedCell;
    return true;
  }

  return false;
}

bool ASkaldPlayerController::IsVeilStepDestinationValid(
    AFighterPawn *Fighter, UGridOverlayComponent *Grid,
    const FIntPoint &Anchor) const {
  if (!Fighter || !Grid) {
    return false;
  }

  const FIntPoint StartCell = Fighter->GetCurrentCell();
  const int32 Distance = FMath::Max(FMath::Abs(Anchor.X - StartCell.X),
                                    FMath::Abs(Anchor.Y - StartCell.Y));
  if (Distance > VeilStepRange) {
    return false;
  }

  const TArray<FIntPoint> CurrentCells = Fighter->GetOccupiedCells(StartCell);
  const TArray<FIntPoint> TargetCells = Fighter->GetOccupiedCells(Anchor);
  if (TargetCells.Num() == 0) {
    return false;
  }

  for (const FIntPoint &Cell : TargetCells) {
    if (!Grid->IsCellInBounds(Cell) || Grid->IsObscured(Cell)) {
      return false;
    }

    const bool bPreviouslyOccupied = CurrentCells.Contains(Cell);
    if (!bPreviouslyOccupied && Grid->IsOccupied(Cell)) {
      return false;
    }
  }

  bool bHasLineOfSight = false;
  for (const FIntPoint &FromCell : CurrentCells) {
    for (const FIntPoint &ToCell : TargetCells) {
      if (Grid->HasLineOfSight(FromCell, ToCell)) {
        bHasLineOfSight = true;
        break;
      }
    }

    if (bHasLineOfSight) {
      break;
    }
  }

  return bHasLineOfSight;
}

bool ASkaldPlayerController::ExecuteVeilStepInternal(
    AFighterPawn *Fighter, ESkaldAbilitySlot Slot, const FIntPoint &TargetAnchor,
    FText *OutError) {
  if (!Fighter) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "AbilityNoSelection",
                             "Select a fighter before using abilities.");
    }
    return false;
  }

  if (!Fighter->IsAlive() || !IsFriendlyFighter(Fighter) ||
      Fighter->GetWorld() != GetWorld()) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "AbilityInvalidSource",
                           "Select a living fighter you control.");
    }
    return false;
  }

  USkaldAbilityComponent *AbilityComponent = Fighter->GetAbilityComponent();
  if (!AbilityComponent || !IsVeilStepAbility(AbilityComponent, Slot)) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "AbilityUnavailable",
                             "No ability is assigned to that slot.");
    }
    return false;
  }

  UGridOverlayComponent *Grid = Fighter->GetGrid();
  if (!IsVeilStepDestinationValid(Fighter, Grid, TargetAnchor)) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "VeilStepInvalidDestination",
                             "Select a visible empty tile within 3 squares.");
    }
    return false;
  }

  FText FailureReason;
  if (!AbilityComponent->TryBeginAbility(Slot, FailureReason)) {
    if (OutError) {
      *OutError = FailureReason;
    }
    return false;
  }

  if (!Fighter->TryTeleportToCell(TargetAnchor, VeilStepRange, true)) {
    UE_LOG(LogSkaldBattle, Warning,
           TEXT("Veil Step teleport failed for %s despite validation."),
           *Fighter->GetHumanReadableName());
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "VeilStepTeleportFailed",
                             "Unable to teleport to that cell.");
    }
    return false;
  }

  return true;
}

void ASkaldPlayerController::ServerExecuteVeilStep_Implementation(
    AFighterPawn *Fighter, ESkaldAbilitySlot Slot, FIntPoint TargetAnchor) {
  FText Error;
  if (!ExecuteVeilStepInternal(Fighter, Slot, TargetAnchor, &Error)) {
    if (!Error.IsEmpty()) {
      NotifyActionError(Error.ToString());
    }
  }
}

bool ASkaldPlayerController::HandleAbilityTargetingInput(
    ESkaldAbilitySlot Slot) {
  if (TryBeginSpecialAbilityTargeting(Slot)) {
    return true;
  }

  if (!SelectedFighter) {
    return false;
  }

  if (!IsFriendlyFighter(SelectedFighter)) {
    const FText ErrorText = NSLOCTEXT(
        "SkaldAbilities", "AbilityEnemyFighter",
        "Cannot trigger abilities on enemy fighters.");
    NotifyActionError(ErrorText.ToString());
    return true;
  }

  USkaldAbilityComponent *AbilityComponent =
      SelectedFighter->GetAbilityComponent();
  if (!AbilityComponent) {
    const FText ErrorText =
        NSLOCTEXT("SkaldAbilities", "AbilityComponentMissing",
                  "This fighter has no abilities configured.");
    NotifyActionError(ErrorText.ToString());
    return true;
  }

  const FSkaldAbilityState *State =
      AbilityComponent->FindAbilityState(Slot);
  if (!State || !State->Definition.IsValid()) {
    return false;
  }

  const FSkaldAbilityTargetingInfo TargetingInfo =
      GetAbilityTargetingInfo(State->Definition.AbilityId);
  if (TargetingInfo.CommandMode == EBattleCommandMode::None) {
    return false;
  }

  FText FailureReason;
  if (!AbilityComponent->CanActivateAbility(Slot, &FailureReason)) {
    if (!FailureReason.IsEmpty()) {
      NotifyActionError(FailureReason.ToString());
    }
    return true;
  }

  if (!TryBeginAbilityCommand(SelectedFighter, Slot, TargetingInfo,
                              State->Definition.AbilityId)) {
    return true;
  }

  return true;
}

bool ASkaldPlayerController::TryBeginSpecialAbilityTargeting(
    ESkaldAbilitySlot Slot) {
  if (TryBeginVeilStepTargeting(Slot)) {
    return true;
  }

  return false;
}

bool ASkaldPlayerController::TryBeginAbilityCommand(
    AFighterPawn *Fighter, ESkaldAbilitySlot Slot,
    const FSkaldAbilityTargetingInfo &Targeting, const FName AbilityId) {
  if (!Fighter || Targeting.CommandMode == EBattleCommandMode::None) {
    return false;
  }

  CancelCommandMode();

  FPendingAbilityCommand Command;
  Command.SourceFighter = Fighter;
  Command.Slot = Slot;
  Command.AbilityId = AbilityId;
  Command.Targeting = Targeting;

  PendingAbilityCommand = Command;
  CurrentCommandMode = Targeting.CommandMode;

  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    HighlightAbilityCommandOptions(Command, Grid);
  }

  return true;
}

namespace {
const FColor AbilityTargetHighlightColor(255, 196, 0, 215);
}

void ASkaldPlayerController::HighlightAbilityCommandOptions(
    const FPendingAbilityCommand &Command,
    UGridOverlayComponent *Grid) const {
  if (!Grid) {
    return;
  }

  Grid->ClearHighlights();

  AFighterPawn *Source = Command.SourceFighter.Get();
  if (!Source) {
    return;
  }

  const FColor SelectionColor = Grid->SelectionHighlightColor.ToFColor(true);
  const TArray<FIntPoint> SourceCells = Source->GetOccupiedCells();
  TSet<FIntPoint> OccupiedCells;
  for (const FIntPoint &Cell : SourceCells) {
    OccupiedCells.Add(Cell);
    Grid->HighlightCell(Cell, SelectionColor, 0.f, false);
  }

  const int32 Range = Command.Targeting.RangeOverride == INDEX_NONE
                           ? Source->FateRange()
                           : Command.Targeting.RangeOverride;

  if (Range >= 0) {
    const bool bTargetsCells = Command.Targeting.CommandMode ==
                               EBattleCommandMode::AbilityTargetCell;
    const FColor RangeColor =
        bTargetsCells && Command.Targeting.bAllowEmptyCell
            ? Grid->MovementHighlightColor.ToFColor(true)
            : Grid->AttackHighlightColor.ToFColor(true);

    const int32 GridWidth = Grid->GetWidth();
    const int32 GridHeight = Grid->GetLength();
    for (int32 Y = 0; Y < GridHeight; ++Y) {
      for (int32 X = 0; X < GridWidth; ++X) {
        const FIntPoint Cell(X, Y);
        if (OccupiedCells.Contains(Cell)) {
          continue;
        }

        bool bWithinRange = false;
        for (const FIntPoint &SourceCell : SourceCells) {
          const int32 Distance = FMath::Max(
              FMath::Abs(SourceCell.X - Cell.X),
              FMath::Abs(SourceCell.Y - Cell.Y));
          if (Distance > Range) {
            continue;
          }

          if (Command.Targeting.bRequireLineOfSight &&
              !Grid->HasLineOfSight(SourceCell, Cell)) {
            continue;
          }

          bWithinRange = true;
          break;
        }

        if (!bWithinRange) {
          continue;
        }

        Grid->HighlightCell(Cell, RangeColor, 0.f, false);
      }
    }
  }

  if (Command.Targeting.CommandMode ==
          EBattleCommandMode::AbilityTargetEnemy ||
      Command.Targeting.CommandMode ==
          EBattleCommandMode::AbilityTargetAlly) {
    UGridBattleManager *BattleManager = GetBattleManager();
    if (!BattleManager) {
      return;
    }

    const bool bTargetEnemy = Command.Targeting.CommandMode ==
                              EBattleCommandMode::AbilityTargetEnemy;

    const TArray<AFighterPawn *> Fighters =
        BattleManager->GetInitiativeOrderSnapshot();
    for (AFighterPawn *Candidate : Fighters) {
      if (!Candidate) {
        continue;
      }

      const bool bIsSelf = Candidate == Source;
      if (bIsSelf && !Command.Targeting.bAllowSelfTarget) {
        continue;
      }

      const bool bIsEnemy = Candidate->bIsAttacker != Source->bIsAttacker;
      if (bTargetEnemy != bIsEnemy) {
        continue;
      }

      const int32 Distance = Source->GetFootprintDistanceToFighter(Candidate);
      if (Range >= 0 && Distance > Range) {
        continue;
      }

      if (Command.Targeting.bRequireLineOfSight) {
        if (!Source->HasLineOfSightToFighter(Candidate, Range, Grid)) {
          continue;
        }
      }

      if (bIsSelf) {
        continue;
      }
      const TArray<FIntPoint> Cells = Candidate->GetOccupiedCells();
      for (const FIntPoint &Cell : Cells) {
        Grid->HighlightCell(Cell, AbilityTargetHighlightColor, 0.f, false);
      }
    }
    return;
  }

  if (Command.Targeting.CommandMode ==
      EBattleCommandMode::AbilityTargetCell) {
    const int32 GridWidth = Grid->GetWidth();
    const int32 GridHeight = Grid->GetLength();
    for (int32 Y = 0; Y < GridHeight; ++Y) {
      for (int32 X = 0; X < GridWidth; ++X) {
        const FIntPoint Cell(X, Y);
        const int32 Distance = Source->GetFootprintDistanceToCell(Cell);
        if (Range >= 0 && Distance > Range) {
          continue;
        }

        if (Command.Targeting.bRequireLineOfSight) {
          bool bHasLineOfSight = false;
          for (const FIntPoint &SourceCell : SourceCells) {
            if (Grid->HasLineOfSight(SourceCell, Cell)) {
              bHasLineOfSight = true;
              break;
            }
          }

          if (!bHasLineOfSight) {
            continue;
          }
        }

        if (!Command.Targeting.bAllowEmptyCell && !Grid->IsOccupied(Cell)) {
          continue;
        }

        if (Command.AbilityId == TEXT("Ability_Ravpack_Line") &&
            Grid->HasTrapMarker(Cell)) {
          continue;
        }

        Grid->HighlightCell(Cell, AbilityTargetHighlightColor, 0.f, false);
      }
    }
  }
}

FSkaldAbilityTargetingInfo ASkaldPlayerController::GetAbilityTargetingInfo(
    FName AbilityId) const {
  FSkaldAbilityTargetingInfo Info;

  struct FAbilityTargetingPreset {
    EBattleCommandMode CommandMode = EBattleCommandMode::None;
    int32 RangeOverride = INDEX_NONE;
    bool bRequireLineOfSight = true;
    bool bAllowEmptyCell = false;
    bool bAllowSelfTarget = false;
    bool bPerformAttack = true;
  };

  // Maintain the per-ability targeting defaults in a single table so we can
  // easily audit which actives provide extended range compared to a fighter's
  // native attack profile. Deep Delve Mortar (6 tiles), Starfall Invocation
  // (8 tiles) and Grave Grasp (3 tiles) are the only abilities whose selection
  // range exceeds their standard attack stat.
  static const TMap<FName, FAbilityTargetingPreset> TargetingPresets = {
      {TEXT("Ability_Human_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Human_Line"),
       {EBattleCommandMode::AbilityTargetAlly, 1, false}},
      {TEXT("Ability_Human_Elite"),
       {EBattleCommandMode::AbilityTargetAlly, 5, false, false, false, false}},
      {TEXT("Ability_Empire_Line"),
       {EBattleCommandMode::AbilityTargetAlly, 1, false, false, false, false}},
      {TEXT("Ability_Frog_Line"),
       {EBattleCommandMode::AbilityTargetAlly, 3, false, false, false, false}},
      {TEXT("Ability_Frogfolk_Line"),
       {EBattleCommandMode::AbilityTargetAlly, 3, false, false, false, false}},
      // Brutal Charge is consumed first, then immediately hands the fighter
      // back to normal movement with its temporary Movement bonus applied.
      {TEXT("Ability_Orc_Skirmish"),
       {EBattleCommandMode::None, INDEX_NONE}},
      {TEXT("Ability_Inflicted_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Ravpack_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Frog_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, 4, true, false, false,
        false}},
      {TEXT("Ability_Frogfolk_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, 4, true, false, false,
        false}},
      {TEXT("Ability_Orc_Line"), {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Lizard_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, 1}},
      {TEXT("Ability_Lizardfolk_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, 1}},
      {TEXT("Ability_Goblin_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Goblin_Line"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Dwarf_Elite"),
       {EBattleCommandMode::AbilityTargetCell, 6, true, true}},
      {TEXT("Ability_Elf_Line"), {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Undead_Line"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Gnoll_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Gnoll_Elite"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Empire_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, INDEX_NONE}},
      {TEXT("Ability_Empire_Elite"),
       {EBattleCommandMode::AbilityTargetCell, INDEX_NONE, true, true}},
      {TEXT("Ability_Ravpack_Line"),
       {EBattleCommandMode::AbilityTargetCell, 1, true, true, false, false}},
      {TEXT("Ability_Elf_Elite"), {EBattleCommandMode::AbilityTargetEnemy, 8}},
      {TEXT("Ability_Undead_Skirmish"),
       {EBattleCommandMode::AbilityTargetEnemy, 3}},
  };

  if (const FAbilityTargetingPreset *Preset = TargetingPresets.Find(AbilityId)) {
    Info.CommandMode = Preset->CommandMode;
    Info.RangeOverride = Preset->RangeOverride;
    Info.bRequireLineOfSight = Preset->bRequireLineOfSight;
    Info.bAllowEmptyCell = Preset->bAllowEmptyCell;
    Info.bAllowSelfTarget = Preset->bAllowSelfTarget;
    Info.bPerformAttack = Preset->bPerformAttack;
    return Info;
  }

  return Info;
}

bool ASkaldPlayerController::ValidateAbilityTargetFighter(
    const FPendingAbilityCommand &Command, AFighterPawn *Target,
    FText &OutError) const {
  OutError = FText::GetEmpty();

  AFighterPawn *Source = Command.SourceFighter.Get();
  if (!Source || !Target) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityNoSelection",
                         "Select a fighter before using abilities.");
    return false;
  }

  if (!Target->IsAlive() || Target->GetWorld() != Source->GetWorld()) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityInvalidFighter",
                         "Select a living fighter in this battle.");
    return false;
  }

  if (Target == Source && !Command.Targeting.bAllowSelfTarget) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilitySelfInvalid",
                         "Cannot target the source fighter with this ability.");
    return false;
  }

  const bool bExpectEnemy = Command.Targeting.CommandMode ==
                            EBattleCommandMode::AbilityTargetEnemy;
  const bool bIsEnemy = Target->bIsAttacker != Source->bIsAttacker;
  if (bExpectEnemy != bIsEnemy) {
    OutError = bExpectEnemy
                   ? NSLOCTEXT("SkaldAbilities", "AbilityEnemyRequired",
                               "Select an enemy fighter.")
                   : NSLOCTEXT("SkaldAbilities", "AbilityAllyRequired",
                               "Select a friendly fighter.");
    return false;
  }

  const int32 Range = Command.Targeting.RangeOverride == INDEX_NONE
                          ? Source->FateRange()
                          : Command.Targeting.RangeOverride;
  const int32 Distance = Source->GetFootprintDistanceToFighter(Target);
  if (Range >= 0 && Distance > Range) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityTargetOutOfRange",
                         "Target is out of range.");
    return false;
  }

  if (Command.Targeting.bRequireLineOfSight) {
    UGridOverlayComponent *Grid = Source->GetGrid();
    if (Grid && !Source->HasLineOfSightToFighter(Target, Range, Grid)) {
      OutError = NSLOCTEXT("SkaldAbilities", "AbilityRequiresLineOfSight",
                           "No line of sight to target.");
      return false;
    }
  }

  return true;
}

bool ASkaldPlayerController::ValidateAbilityTargetCell(
    const FPendingAbilityCommand &Command, const FIntPoint &Cell,
    FText &OutError) const {
  OutError = FText::GetEmpty();

  AFighterPawn *Source = Command.SourceFighter.Get();
  if (!Source) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityNoSelection",
                         "Select a fighter before using abilities.");
    return false;
  }

  UGridOverlayComponent *Grid = Source->GetGrid();
  if (!Grid || !Grid->IsCellInBounds(Cell)) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityCellInvalid",
                         "Select a valid cell on the grid.");
    return false;
  }

  const int32 Range = Command.Targeting.RangeOverride == INDEX_NONE
                          ? Source->FateRange()
                          : Command.Targeting.RangeOverride;
  const int32 Distance = Source->GetFootprintDistanceToCell(Cell);
  if (Range >= 0 && Distance > Range) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityTargetOutOfRange",
                         "Target is out of range.");
    return false;
  }

  if (Command.Targeting.bRequireLineOfSight) {
    const TArray<FIntPoint> SourceCells = Source->GetOccupiedCells();
    bool bHasLine = false;
    for (const FIntPoint &SourceCell : SourceCells) {
      if (Grid->HasLineOfSight(SourceCell, Cell)) {
        bHasLine = true;
        break;
      }
    }

    if (!bHasLine) {
      OutError = NSLOCTEXT("SkaldAbilities", "AbilityRequiresLineOfSight",
                           "No line of sight to target.");
      return false;
    }
  }

  if (!Command.Targeting.bAllowEmptyCell && !Grid->IsOccupied(Cell)) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityRequiresTarget",
                         "Select an occupied cell.");
    return false;
  }

  if (Command.AbilityId == TEXT("Ability_Ravpack_Line")) {
    if (Grid->IsOccupied(Cell)) {
      OutError = NSLOCTEXT("SkaldAbilities", "AbilityTrapCellOccupied",
                           "That tile is already occupied.");
      return false;
    }

    if (Grid->HasTrapMarker(Cell)) {
      OutError = NSLOCTEXT("SkaldAbilities", "AbilityTrapCellBlocked",
                           "A trap already covers that tile.");
      return false;
    }
  }

  return true;
}

bool ASkaldPlayerController::ExecuteAbilityCommandInternal(
    const FPendingAbilityCommand &Command, AFighterPawn *TargetFighter,
    const FIntPoint *TargetCell, FText *OutError) {
  AFighterPawn *Source = Command.SourceFighter.Get();
  if (!Source) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "AbilityNoSelection",
                             "Select a fighter before using abilities.");
    }
    return false;
  }

  if (!Source->IsAlive() || !IsFriendlyFighter(Source) ||
      Source->GetWorld() != GetWorld()) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "AbilityInvalidSource",
                           "Select a living fighter you control.");
    }
    return false;
  }

  USkaldAbilityComponent *AbilityComponent = Source->GetAbilityComponent();
  if (!AbilityComponent) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "AbilityComponentMissing",
                             "This fighter has no abilities configured.");
    }
    return false;
  }

  const FSkaldAbilityState *State =
      AbilityComponent->FindAbilityState(Command.Slot);
  if (!State || !State->Definition.IsValid() ||
      State->Definition.AbilityId != Command.AbilityId) {
    if (OutError) {
      *OutError = NSLOCTEXT("SkaldAbilities", "AbilityUnavailable",
                             "No ability is assigned to that slot.");
    }
    return false;
  }

  FText FailureReason;
  if (!AbilityComponent->CanActivateAbility(Command.Slot, &FailureReason)) {
    if (OutError) {
      *OutError = FailureReason;
    }
    return false;
  }

  if (Command.Targeting.CommandMode ==
          EBattleCommandMode::AbilityTargetEnemy ||
      Command.Targeting.CommandMode ==
          EBattleCommandMode::AbilityTargetAlly) {
    if (!TargetFighter) {
      if (OutError) {
        *OutError = NSLOCTEXT("SkaldAbilities", "AbilityRequiresTarget",
                               "Select a valid target.");
      }
      return false;
    }

    if (!ValidateAbilityTargetFighter(Command, TargetFighter, FailureReason)) {
      if (OutError) {
        *OutError = FailureReason;
      }
      return false;
    }

    const bool bPerformAttack = Command.Targeting.CommandMode ==
                                    EBattleCommandMode::AbilityTargetEnemy &&
                                Command.Targeting.bPerformAttack;
    if (!TryExecuteAbilityOnFighter(Source, Command.Slot, TargetFighter,
                                    FailureReason, bPerformAttack)) {
      if (OutError) {
        *OutError = FailureReason;
      }
      return false;
    }

    return true;
  }

  if (Command.Targeting.CommandMode ==
      EBattleCommandMode::AbilityTargetCell) {
    if (!TargetCell) {
      if (OutError) {
        *OutError = NSLOCTEXT("SkaldAbilities", "AbilityRequiresTarget",
                               "Select a valid target.");
      }
      return false;
    }

    if (!ValidateAbilityTargetCell(Command, *TargetCell, FailureReason)) {
      if (OutError) {
        *OutError = FailureReason;
      }
      return false;
    }

    if (!TryExecuteAbilityAtCell(Command, *TargetCell, FailureReason)) {
      if (OutError) {
        *OutError = FailureReason;
      }
      return false;
    }

    return true;
  }

  if (OutError) {
    *OutError = NSLOCTEXT("SkaldAbilities", "AbilityUnsupported",
                           "Ability targeting not supported.");
  }
  return false;
}

void ASkaldPlayerController::ServerExecuteAbilityOnFighter_Implementation(
    AFighterPawn *Source, ESkaldAbilitySlot Slot, AFighterPawn *Target) {
  if (!Source) {
    return;
  }

  FSkaldAbilityTargetingInfo Targeting =
      GetAbilityTargetingInfo(FName());

  if (USkaldAbilityComponent *AbilityComponent = Source->GetAbilityComponent()) {
    if (const FSkaldAbilityState *State =
            AbilityComponent->FindAbilityState(Slot)) {
      Targeting = GetAbilityTargetingInfo(State->Definition.AbilityId);
      FPendingAbilityCommand Command;
      Command.SourceFighter = Source;
      Command.Slot = Slot;
      Command.AbilityId = State->Definition.AbilityId;
      Command.Targeting = Targeting;

      FText Error;
      if (!ExecuteAbilityCommandInternal(Command, Target, nullptr, &Error)) {
        if (!Error.IsEmpty()) {
          NotifyActionError(Error.ToString());
        }
      }
    }
  }
}

void ASkaldPlayerController::ServerExecuteAbilityAtCell_Implementation(
    AFighterPawn *Source, ESkaldAbilitySlot Slot, FIntPoint Target) {
  if (!Source) {
    return;
  }

  if (USkaldAbilityComponent *AbilityComponent = Source->GetAbilityComponent()) {
    if (const FSkaldAbilityState *State =
            AbilityComponent->FindAbilityState(Slot)) {
      FPendingAbilityCommand Command;
      Command.SourceFighter = Source;
      Command.Slot = Slot;
      Command.AbilityId = State->Definition.AbilityId;
      Command.Targeting = GetAbilityTargetingInfo(State->Definition.AbilityId);

      FText Error;
      if (!ExecuteAbilityCommandInternal(Command, nullptr, &Target, &Error)) {
        if (!Error.IsEmpty()) {
          NotifyActionError(Error.ToString());
        }
      }
    }
  }
}

bool ASkaldPlayerController::TryExecuteAbilityOnFighter(
    AFighterPawn *Source, ESkaldAbilitySlot Slot, AFighterPawn *Target,
    FText &OutError, bool bPerformAttack) {
  OutError = FText::GetEmpty();

  if (!Source || !Target) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityRequiresTarget",
                         "Select a valid target.");
    return false;
  }

  USkaldAbilityComponent *AbilityComponent = Source->GetAbilityComponent();
  if (!AbilityComponent) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityComponentMissing",
                         "This fighter has no abilities configured.");
    return false;
  }

  const FSkaldAbilityState *State = AbilityComponent->FindAbilityState(Slot);
  if (!State || !State->Definition.IsValid()) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityUnavailable",
                         "No ability is assigned to that slot.");
    return false;
  }

  const FSkaldAbilityDefinition Definition = State->Definition;
  const int32 RangeOverride = GetAbilityTargetingInfo(Definition.AbilityId).RangeOverride;
  if (bPerformAttack && !Source->CanStartAbilityAttack(Target, RangeOverride)) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityAttackUnavailable",
                         "This ability attack cannot start right now.");
    return false;
  }

  FSkaldAbilityContext AbilityContext;
  AbilityContext.AbilityId = Definition.AbilityId;
  AbilityContext.TargetFighter = Target;
  AbilityComponent->SetPendingAbilityContext(AbilityContext);

  FText FailureReason;
  if (!AbilityComponent->TryBeginAbility(Slot, FailureReason)) {
    AbilityComponent->ClearPendingAbilityContext();
    OutError = FailureReason;
    return false;
  }

  if (!bPerformAttack) {
    return true;
  }

  if (Definition.AbilityId == TEXT("Ability_Gnoll_Skirmish")) {
    AbilityComponent->TryPerformHarrierDashAdvance(Target);
  }

  Source->PerformAbilityAttack(Target, RangeOverride,
                               Definition.CostType == ESkaldAbilityCostType::Action);
  return true;
}

bool ASkaldPlayerController::TryExecuteAbilityAtCell(
    const FPendingAbilityCommand &Command, const FIntPoint &Cell,
    FText &OutError) {
  OutError = FText::GetEmpty();

  AFighterPawn *Source = Command.SourceFighter.Get();
  if (!Source) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityRequiresTarget",
                         "Select a valid target.");
    return false;
  }

  USkaldAbilityComponent *AbilityComponent = Source->GetAbilityComponent();
  if (!AbilityComponent) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityComponentMissing",
                         "This fighter has no abilities configured.");
    return false;
  }

  const FSkaldAbilityState *State =
      AbilityComponent->FindAbilityState(Command.Slot);
  if (!State || !State->Definition.IsValid()) {
    OutError = NSLOCTEXT("SkaldAbilities", "AbilityUnavailable",
                         "No ability is assigned to that slot.");
    return false;
  }

  const FName AbilityId = State->Definition.AbilityId;
  const bool bActionAlreadyPaid = State->Definition.CostType == ESkaldAbilityCostType::Action;
  const bool bHasPendingTrap =
      AbilityComponent->HasPendingTrapForAbility(AbilityId);

  AFighterPawn *AttackTarget = nullptr;
  const bool bPerformAttack = Command.Targeting.bPerformAttack;
  if (bPerformAttack) {
    AttackTarget = ResolveCellAbilityPrimaryTarget(Command, Cell);
    if (!AttackTarget ||
        !Source->CanStartAbilityAttack(AttackTarget, Command.Targeting.RangeOverride)) {
      OutError = NSLOCTEXT("SkaldAbilities", "AbilityCellNoEnemy",
                           "No enemy at that location can be attacked.");
      return false;
    }
  }

  if (!bHasPendingTrap) {
    FSkaldAbilityContext AbilityContext;
    AbilityContext.AbilityId = AbilityId;
    AbilityContext.TargetCell = Cell;
    AbilityContext.bHasTargetCell = true;
    AbilityContext.TargetFighter = AttackTarget;
    AbilityComponent->SetPendingAbilityContext(AbilityContext);
    FText FailureReason;
    if (!AbilityComponent->TryBeginAbility(Command.Slot, FailureReason)) {
      AbilityComponent->ClearPendingAbilityContext();
      OutError = FailureReason;
      return false;
    }
  }

  if (bHasPendingTrap) {
    FText PlacementError;
    if (!AbilityComponent->DeployTrapAtCell(Cell, AbilityId, PlacementError)) {
      OutError = PlacementError;
      return false;
    }
    return true;
  }

  if (!bPerformAttack || !AttackTarget) {
    return true;
  }

  Source->PerformAbilityAttack(AttackTarget, Command.Targeting.RangeOverride,
                               bActionAlreadyPaid);

  return true;
}

AFighterPawn *ASkaldPlayerController::FindCellAbilityAttackTarget(
    const AFighterPawn *Source, const FIntPoint &Cell, int32 Radius) const {
  if (!Source || Radius < 0) {
    return nullptr;
  }

  UGridBattleManager *BattleManager = GetBattleManager();
  if (!BattleManager) {
    return nullptr;
  }

  AFighterPawn *OccupyingEnemy = nullptr;
  AFighterPawn *BestEnemy = nullptr;
  int32 BestDistance = Radius + 1;

  const TArray<AFighterPawn *> Fighters =
      BattleManager->GetInitiativeOrderSnapshot();
  for (AFighterPawn *Fighter : Fighters) {
    if (!Fighter || !Fighter->IsAlive() ||
        Fighter->bIsAttacker == Source->bIsAttacker) {
      continue;
    }

    const int32 Distance = Fighter->GetFootprintDistanceToCell(Cell);
    if (Distance > Radius) {
      continue;
    }

    if (Fighter->OccupiesCell(Cell)) {
      OccupyingEnemy = Fighter;
      break;
    }

    if (Distance < BestDistance) {
      BestEnemy = Fighter;
      BestDistance = Distance;
    }
  }

  return OccupyingEnemy ? OccupyingEnemy : BestEnemy;
}

AFighterPawn *ASkaldPlayerController::ResolveCellAbilityPrimaryTarget(
    const FPendingAbilityCommand &Command, const FIntPoint &Cell) const {
  AFighterPawn *Source = Command.SourceFighter.Get();
  if (!Source) {
    return nullptr;
  }

  if (Command.AbilityId == TEXT("Ability_Dwarf_Elite")) {
    return FindCellAbilityAttackTarget(Source, Cell, 1);
  }

  if (Command.AbilityId == TEXT("Ability_Empire_Elite")) {
    return FindCellAbilityAttackTarget(Source, Cell, 2);
  }

  return nullptr;
}

void ASkaldPlayerController::InitializeHUDWidget() {
  if (IsAIControllerIdentity_PlayerController(this)) {
    return;
  }

  if (MainHUD) {
    return;
  }

  if (!MainHUDClass) {
    UE_LOG(LogSkald, Warning,
           TEXT("MainHUDClass is null; HUD will not be displayed."));
    return;
  }

  if (!CanCreateLocalUIWidget()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("InitializeHUDWidget skipped: controller %s is not eligible for local UI."),
           *GetName());
    return;
  }

  if (!HasUsableLocalViewport(this)) {
    UE_LOG(LogSkald, Verbose,
           TEXT("InitializeHUDWidget deferred: LocalPlayer or ViewportClient unavailable for %s."),
           *GetName());
    return;
  }

  LogWidgetCreationContext(this, TEXT("InitializeHUDWidget.MainHUD"));
  MainHUD = CreateWidget<USkaldMainHUDWidget>(this, MainHUDClass);
  if (!MainHUD) {
    return;
  }

  HUDRef = MainHUD;
  MainHUD->AddToViewport(10);
  MainHUD->SetIsFocusable(true);
  MainHUD->SetVisibility(ESlateVisibility::Hidden);

  EnsureDiceWidgets();

  if (CachedGameState) {
    TArray<FS_PlayerData> Players;
    BuildPlayerDataArray(Players);
    const ASkaldPlayerState *CurrentPS = CachedGameState->GetCurrentPlayer();
    const int32 CurrentID = CurrentPS ? ResolveStablePlayerId(CurrentPS) : -1;
    MainHUD->RefreshFromState(CurrentID, CachedGameState->OverviewTurnNumber,
                              ETurnPhase::Reinforcement, Players);
  }

  // Ensure local player details are registered with the HUD once available.
  OnRep_PlayerState();

  MainHUD->OnAttackRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleAttackRequested);
  MainHUD->OnPrepareForBattleReady.AddDynamic(
      this, &ASkaldPlayerController::HandlePrepareForBattleReady);
  MainHUD->OnRetreatRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleRetreatRequested);
  MainHUD->OnRetreatDestinationChosen.AddDynamic(
      this, &ASkaldPlayerController::HandleRetreatDestinationSelected);
  MainHUD->OnMoveRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleMoveRequested);
  MainHUD->OnEndAttackRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleEndAttackRequested);
  MainHUD->OnEndMovementRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleEndMovementRequested);
  MainHUD->OnEngineeringRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleEngineeringRequested);
  MainHUD->OnBuildSiegeRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleBuildSiegeRequested);
  MainHUD->OnDigTreasureRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleDigTreasureRequested);
  MainHUD->OnStrategicInitiativeRollRequested.AddDynamic(
      this, &ASkaldPlayerController::HandleStrategicInitiativeRollRequested);

  if (bAwaitingStrategicInitiativeRoll) {
    const FText PromptText = OpeningPrompt();
    MainHUD->ShowStrategicInitiativePrompt(PromptText);
  } else if (PendingStrategicInitiativeRoll > 0) {
    ShowPendingStrategicInitiativeResult();
  }

  if (bPendingReadyPrompt) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("InitializeHUDWidget detected pending ready prompt for %s; attempting to display."),
           *GetName());
    TryShowPendingReadyPrompt();
  }

  // Ensure the freshly constructed HUD reflects the current world/turn state
  // even if no world state change has been broadcast since the player joined
  // (e.g. after loading a save game mid-turn).
  HandleWorldStateChanged();

  // Notify the game mode that the HUD is now ready so world start checks can
  // proceed only after widgets are initialized.
  if (CachedGameMode) {
    CachedGameMode->TryInitializeWorldAndStart();
  }
}

bool ASkaldPlayerController::CanCreateLocalUIWidget() const {
  const UWorld *World = GetWorld();
  if (!World || World->bIsTearingDown) {
    return false;
  }

  ULocalPlayer *LocalPlayer = GetLocalPlayer();

  // UI widgets owned by a player controller require that controller to be
  // attached to a valid local player. In PIE listen-server sessions, AI
  // controllers can transiently look "local" from a net-mode perspective but
  // still have no local player attachment, which causes CreateWidget errors.
  return IsLocalController() && IsLocalPlayerController() &&
         LocalPlayer != nullptr && Player == LocalPlayer &&
         !IsAIControllerIdentity_PlayerController(this);
}

bool ASkaldPlayerController::HasActiveBattleRuntimeContext() const {
  const USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    if (UWorld *World = GetWorld()) {
      GI = World->GetGameInstance<USkaldGameInstance>();
    }
  }

  const USkaldBattleLevelManager *BattleLevelManager =
      GI ? GI->GetBattleLevelManager() : nullptr;
  const bool bBattleLevelActive =
      BattleLevelManager && (BattleLevelManager->IsBattleLevelActive() ||
                             BattleLevelManager->IsBattleLevelFullyReady());

  return bIsBattleMap || (GI && GI->bIsInBattleMap) || bBattleLevelActive ||
         (GI && GI->GridBattleManager) || bBattleHUDReadyToShow ||
         bBattleHUDVisible ||
         (BattleHudWidget && BattleHudWidget->IsInViewport());
}

void ASkaldPlayerController::InitializeChoosePlayerWidget() {
  if (!CanCreateLocalUIWidget()) {
    return;
  }

  if (ChoosePlayerWidget || !ChoosePlayerWidgetClass) {
    return;
  }

  LogWidgetCreationContext(this, TEXT("InitializeChoosePlayerWidget"));
  ChoosePlayerWidget =
      CreateWidget<UChoosePlayerWidget>(this, ChoosePlayerWidgetClass);
  if (!ChoosePlayerWidget) {
    return;
  }

  ChoosePlayerWidget->OnPlayerLockedIn.AddDynamic(
      this, &ASkaldPlayerController::HandleFactionLockedIn);
  ChoosePlayerWidget->AddToViewport();

  // While the player is choosing their faction, restrict controls to the UI.
  FocusWidgetUIOnly(this, ChoosePlayerWidget);
  SetIgnoreMoveInput(true);
  SetIgnoreLookInput(true);
}

void ASkaldPlayerController::AutoInitializeFromLobbySelection() {
  if (bHasInitialized) {
    UE_LOG(LogTemp, Verbose, TEXT("[SP_AUDIT] HandleFactionLockedIn ignored; already initialized for %s"), *GetName());
    return;
  }

  FString DesiredName;
  ESkaldFaction DesiredFaction = ESkaldFaction::None;
  int32 DesiredAIPlayers = CachedGameInstance ? CachedGameInstance->AIPlayersToSpawn : 0;

  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
    if (!PS->PlayerDisplayName.IsEmpty()) {
      DesiredName = PS->PlayerDisplayName;
    } else {
      DesiredName = PS->GetPlayerName();
    }

    if (PS->Faction != ESkaldFaction::None) {
      DesiredFaction = PS->Faction;
    }
  }

  if (DesiredName.IsEmpty() && CachedGameInstance) {
    DesiredName = CachedGameInstance->DisplayName;
  }

  if (DesiredFaction == ESkaldFaction::None && CachedGameInstance) {
    DesiredFaction = CachedGameInstance->Faction;
  }

  const bool bMissingName = DesiredName.IsEmpty();
  const bool bMissingFaction = DesiredFaction == ESkaldFaction::None;

  if (bMissingName || bMissingFaction) {
    UE_LOG(LogSkald, Verbose,
           TEXT("AutoInitializeFromLobbySelection: awaiting lobby data. MissingName=%s MissingFaction=%s"),
           bMissingName ? TEXT("true") : TEXT("false"),
           bMissingFaction ? TEXT("true") : TEXT("false"));

    if (UWorld *World = GetWorld()) {
      FTimerManager &TimerManager = World->GetTimerManager();
      if (!TimerManager.IsTimerActive(LobbyAutoInitHandle)) {
        TimerManager.SetTimer(LobbyAutoInitHandle, this,
                              &ASkaldPlayerController::AutoInitializeFromLobbySelection,
                              0.25f, false);
      }
    }
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(LobbyAutoInitHandle);
  }

  if (CachedGameInstance) {
    CachedGameInstance->DisplayName = DesiredName;
    CachedGameInstance->Faction = DesiredFaction;
    if (DesiredFaction != ESkaldFaction::None) {
      CachedGameInstance->TakenFactions.AddUnique(DesiredFaction);
    }
  }

  if (!CachedGameMode || !CachedGameMode->IsWorldInitialized()) {
    ServerInitPlayerState(DesiredName, DesiredFaction, DesiredAIPlayers);
  }

  HandleFactionLockedIn();
}

void ASkaldPlayerController::BeginPlay() {
  Super::BeginPlay();
  if (IsLocalController()) EnsureDiceManagerBindings();

  if (PostWorldBeginPlayHandle.IsValid()) {
#if UE_VERSION_OLDER_THAN(5, 5, 0)
    FWorldDelegates::OnWorldBeginPlay.Remove(PostWorldBeginPlayHandle);
#else
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostWorldBeginPlayHandle);
#endif
    PostWorldBeginPlayHandle.Reset();
  }

#if UE_VERSION_OLDER_THAN(5, 5, 0)
  PostWorldBeginPlayHandle = FWorldDelegates::OnWorldBeginPlay.AddUObject(
      this, &ASkaldPlayerController::HandleWorldBeginPlay);
#else
  PostWorldBeginPlayHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(
      this, &ASkaldPlayerController::HandleWorldBeginPlay);
#endif

  CacheGameReferences();

  if (UWorld *World = GetWorld()) {
    if (!FighterSpawnedHandle.IsValid()) {
      FighterSpawnedHandle = World->AddOnActorSpawnedHandler(
          FOnActorSpawned::FDelegate::CreateUObject(
              this, &ASkaldPlayerController::HandleActorSpawned));
    }
  }

  DetectBattleMap();

  if (ASkaldGameState *SGS =
          GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr) {
    if (SGS->BattlePhase == EBattlePhase::Deploy) {
      UE_LOG(LogSkaldBattle, Verbose,
             TEXT("PlayerController %s detected Deploy phase at BeginPlay"),
             *GetName());
    }
  }

  if (IsLocalPlayerController() && GetLocalPlayer() != nullptr) {
    if (!bIsBattleMap) {
      InitializeHUDWidget();
      ShowMainHUD();
    } else {
      UE_LOG(LogSkald, Log, TEXT("[HUD] Skipping MainHUD in BattleGameMode"));
    }
    if (CachedGameInstance && CachedGameInstance->bIsMultiplayer &&
        !CachedGameInstance->bIsHost) {
      if (GEngine) {
        GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green,
                                         TEXT("Connected to host"));
      }
    }
    if (CachedGameInstance && CachedGameInstance->bIsMultiplayer) {
      UE_LOG(LogTemp, Log, TEXT("[SP_AUDIT] BeginPlay multiplayer auto-init path for %s"), *GetName());
      AutoInitializeFromLobbySelection();
    } else if (CachedGameInstance && !bHasInitialized) {
      UE_LOG(LogTemp, Log,
             TEXT("[SP_AUDIT] BeginPlay singleplayer init for %s Name=%s Faction=%s AIPlayers=%d"),
             *GetName(),
             *CachedGameInstance->DisplayName,
             *UEnum::GetValueAsString(CachedGameInstance->Faction),
             CachedGameInstance->AIPlayersToSpawn);
      if (!CachedGameMode || !CachedGameMode->IsWorldInitialized()) {
        ServerInitPlayerState(CachedGameInstance->DisplayName,
                              CachedGameInstance->Faction,
                              CachedGameInstance->AIPlayersToSpawn);
      }
      HandleFactionLockedIn();
    }
    InitializeFighterSelectionIfNeeded();
    RefreshFactionCursorFromState();
  }

  TryBindWorldMap();
}

void ASkaldPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason) {
  UpdateMarchCutaway(nullptr);
  ResetBattleOpening();
  if (RevoltChoice) {
    RevoltChoice->RemoveFromParent();
    RevoltChoice = nullptr;
  }
  if (OpeningChoice) {
    OpeningChoice->RemoveFromParent();
    OpeningChoice = nullptr;
  }
  if (PostWorldBeginPlayHandle.IsValid()) {
#if UE_VERSION_OLDER_THAN(5, 5, 0)
    FWorldDelegates::OnWorldBeginPlay.Remove(PostWorldBeginPlayHandle);
#else
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostWorldBeginPlayHandle);
#endif
    PostWorldBeginPlayHandle.Reset();
  }

  ClearFactionCursor();

  if (CachedGameInstance) {
    CachedGameInstance->OnFactionsUpdated.RemoveDynamic(
        this, &ASkaldPlayerController::HandleFactionsUpdated);
    CachedGameInstance->OnBattleMapStateChanged.RemoveDynamic(
        this, &ASkaldPlayerController::HandleBattleMapStateChanged);
  }

  if (CachedGameState) {
    CachedGameState->OnPlayersUpdated.RemoveDynamic(
        this, &ASkaldPlayerController::HandlePlayersUpdated);
  }

  ResetPendingReadyPromptState();

  if (MainHUD) {
    MainHUD->RemoveFromParent();
    MainHUD = nullptr;
    HUDRef = nullptr;
  }

  if (ChoosePlayerWidget) {
    ChoosePlayerWidget->RemoveFromParent();
    ChoosePlayerWidget = nullptr;
  }

  if (FighterSelectionWidget) {
    FighterSelectionWidget->RemoveFromParent();
    FighterSelectionWidget = nullptr;
  }

  if (BattleHudWidget) {
    BattleHudWidget->RemoveFromParent();
    BattleHudWidget = nullptr;
  }
  BattleHUD = nullptr;

  if (DiceOverlayWidget) {
    DiceOverlayWidget->RemoveFromParent();
    DiceOverlayWidget = nullptr;
  }

  if (DiceResultWidget) {
    DiceResultWidget->RemoveFromParent();
    DiceResultWidget = nullptr;
  }

  if (UWorld *TimerWorld = GetWorld()) {
    TimerWorld->GetTimerManager().ClearTimer(InitiativeResultHideTimer);
  }

  for (const TWeakObjectPtr<AFighterPawn> &TrackedFighter : ObservedFriendlyFighters) {
    if (AFighterPawn *Fighter = TrackedFighter.Get()) {
      Fighter->OnDestroyed.RemoveDynamic(
          this, &ASkaldPlayerController::HandleTrackedFighterDestroyed);
    }
  }
  ObservedFriendlyFighters.Reset();

  if (UWorld *World = GetWorld()) {
    if (FighterSpawnedHandle.IsValid()) {
      World->RemoveOnActorSpawnedHandler(FighterSpawnedHandle);
      FighterSpawnedHandle.Reset();
    }
    World->GetTimerManager().ClearTimer(LobbyAutoInitHandle);
    World->GetTimerManager().ClearTimer(GameReferenceRetryHandle);
    World->GetTimerManager().ClearTimer(PostLockInBattleInputRetryHandle);
  }

  if (BattleResultWidget) {
    BattleResultWidget->RemoveFromParent();
    BattleResultWidget = nullptr;
  }

  if (InGameMenuWidget) {
    InGameMenuWidget->RemoveFromParent();
    InGameMenuWidget = nullptr;
  }

  if (AWorldMap *WorldMap = CachedWorldMap.Get()) {
    if (WorldMap->OnTerritorySelected.IsAlreadyBound(
            this, &ASkaldPlayerController::HandleTerritorySelected)) {
      WorldMap->OnTerritorySelected.RemoveDynamic(
          this, &ASkaldPlayerController::HandleTerritorySelected);
    }
  }
  CachedWorldMap.Reset();

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(WorldMapSearchHandle);
  }

  if (DiceView) {
    DiceView->Stop();
    DiceView->RemoveFromParent();
    DiceView = nullptr;
  }
  if (bDiceDelegatesBound) {
    if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
      DiceManager->OnDiceRollCompleted.RemoveDynamic(
          this, &ASkaldPlayerController::HandlePhysicalDiceRollCompleted);
      DiceManager->OnDiceRollStarted.RemoveDynamic(
          this, &ASkaldPlayerController::HandleDiceRollStarted);
    }
    bDiceDelegatesBound = false;
  }

  ResetAttackDiceSequence();
  ResetManualDiceSequence();

  Super::EndPlay(EndPlayReason);
}

void ASkaldPlayerController::ShowMainHUD() {
  if (BattleResultWidget && BattleResultWidget->IsInViewport()) return;
  if (!CanCreateLocalUIWidget()) {
    return;
  }

  if (MainHUD) {
    MainHUD->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
  }

  UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
      this, MainHUD, EMouseLockMode::DoNotLock, /*bHideCursorDuringCapture*/
      false);
  bShowMouseCursor = true;
  bEnableClickEvents = true;
  bEnableMouseOverEvents = true;
  SetIgnoreMoveInput(false);
  SetIgnoreLookInput(false);
  DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;
  if (UGameViewportClient *GameViewport =
          GetWorld() ? GetWorld()->GetGameViewport() : nullptr) {
    GameViewport->SetMouseCaptureMode(DefaultMouseCaptureMode);
  }
}

void ASkaldPlayerController::HideMainHUD() {
  if (!CanCreateLocalUIWidget()) {
    return;
  }

  if (MainHUD) {
    MainHUD->SetVisibility(ESlateVisibility::Collapsed);
    UWidgetBlueprintLibrary::SetInputMode_GameOnly(this);
    bShowMouseCursor = false;
  }
}

bool ASkaldPlayerController::ShowBattleResultWidget(
    const FBattleResultDisplayData &DisplayData) {
  if (IsAIControllerIdentity_PlayerController(this) || !Player || !GetLocalPlayer() ||
      !CanCreateLocalUIWidget() || !DisplayData.bValid) {
    return false;
  }

  if (!VictoryWidgetClass || !VictoryWidgetClass->IsChildOf(UBattleResultWidget::StaticClass()) ||
      VictoryWidgetClass->HasAnyClassFlags(CLASS_Abstract)) {
    VictoryWidgetClass = UBattleResultWidget::StaticClass();
  }

  // Replacing an existing result widget as part of showing/re-showing results
  // must not acknowledge the result. Acknowledgement is reserved for the
  // player's explicit close action; acknowledging here can let AI turns resume
  // while the modal is still being constructed.
  ClearBattleResultWidget(/*bNotifyAcknowledgement=*/false);

  if (!VictoryWidgetClass) {
    return false;
  }

  if (!CanCreateLocalUIWidget()) {
    return false;
  }

  if (UUserWidget *Widget = CreateWidget<UUserWidget>(this, VictoryWidgetClass)) {
    BattleResultWidget = Widget;
    BattleResultWidget->SetVisibility(ESlateVisibility::Visible);
    BattleResultWidget->AddToViewport(120);
    if (!BattleResultWidget->IsInViewport()) {
      ClearBattleResultWidget(false);
      return false;
    }
    if (UBattleResultWidget *ResultWidget = Cast<UBattleResultWidget>(Widget)) {
      ResultWidget->SetBattleOutcome(
          DisplayData.bPlayerWon, DisplayData.bPlayerLost,
          DisplayData.AttackerCasualties, DisplayData.DefenderCasualties,
          DisplayData.PlayerFactionColor, DisplayData.PlayerNameText,
          DisplayData.PlayerFactionText, DisplayData.EnemyNameText,
          DisplayData.EnemyFactionText, DisplayData.bPlayerWasAttacker);
      if (DisplayData.AttackerCommitted != INDEX_NONE) {
        ResultWidget->SetCampaignSummary(DisplayData.Territory, DisplayData.Disposition,
            DisplayData.AttackerCommitted, DisplayData.DefenderCommitted,
            DisplayData.bPlayerWasAttacker, DisplayData.bObserver);
      }
      ResultWidget->OnBattleResultClosed.RemoveAll(this);
      ResultWidget->OnBattleResultClosed.AddDynamic(
          this, &ASkaldPlayerController::HandleBattleResultWidgetClosed);
    }

    if (MainHUD) {
      MainHUD->SetVisibility(ESlateVisibility::Collapsed);
    }
    UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(
        this, BattleResultWidget, EMouseLockMode::DoNotLock, false);
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
    return true;
  }

  return false;
}

void ASkaldPlayerController::ClearBattleResultWidget(bool bNotifyAcknowledgement) {
  if (UBattleResultWidget *ResultWidget =
          Cast<UBattleResultWidget>(BattleResultWidget)) {
    ResultWidget->OnBattleResultClosed.RemoveAll(this);
  }

  if (BattleResultWidget) {
    BattleResultWidget->RemoveFromParent();
    BattleResultWidget = nullptr;
  }

  if (bAwaitingBattleResultCloseAck && bNotifyAcknowledgement) {
    bAwaitingBattleResultCloseAck = false;
    CachedBattleResultDisplayData = FBattleResultDisplayData();
    ServerAcknowledgeBattleResults();
  }
}

void ASkaldPlayerController::HandleBattleResultWidgetClosed() {
  if (!BattleResultWidget) return;
  ClearBattleResultWidget();
  if (!bIsBattleMap || (CachedGameInstance && !CachedGameInstance->bIsInBattleMap)) {
    ShowMainHUD();
    RefreshTurnDataFromState();
    HandleReplicatedTurnOwnership();
  } else {
    ApplyBattleInteractionInputState(TEXT("ReportDismissed"));
  }
}

void ASkaldPlayerController::ToggleInGameMenu() {
  if (MainHUD && MainHUD->DispatchBlocks()) { MainHUD->CloseDispatch(); return; }
  if (!IsLocalController()) {
    return;
  }
  if (BattleHudWidget && BattleHudWidget->IsBattleOrderPickerOpen()) {
    BattleHudWidget->DismissBattleOrderPicker();
    return;
  }

  if (InGameMenuWidget &&
      InGameMenuWidget->GetVisibility() != ESlateVisibility::Hidden &&
      InGameMenuWidget->GetVisibility() != ESlateVisibility::Collapsed) {
    HideInGameMenu();
  } else {
    ShowInGameMenu();
  }
}

void ASkaldPlayerController::ShowInGameMenu() {
  if (!CanCreateLocalUIWidget()) {
    return;
  }

  if (!InGameMenuWidget) {
    if (!InGameMenuWidgetClass) {
      InGameMenuWidgetClass = UInGameMenuWidget::StaticClass();
    }

    if (InGameMenuWidgetClass) {
      LogWidgetCreationContext(this, TEXT("ShowInGameMenu"));
      InGameMenuWidget = CreateWidget<UInGameMenuWidget>(this, InGameMenuWidgetClass);
      if (InGameMenuWidget) {
        InGameMenuWidget->SetVisibility(ESlateVisibility::Hidden);
        InGameMenuWidget->AddToViewport(90);
      }
    }
  }

  if (!InGameMenuWidget) {
    return;
  }

  if (!InGameMenuWidget->IsInViewport()) {
    InGameMenuWidget->AddToViewport(90);
  }

  InGameMenuWidget->SetVisibility(ESlateVisibility::Visible);
  UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
      this, InGameMenuWidget, EMouseLockMode::DoNotLock, /*bHideCursorDuringCapture*/ false);
  bShowMouseCursor = true;
}

void ASkaldPlayerController::HideInGameMenu() {
  if (!IsLocalController()) {
    return;
  }

  if (!InGameMenuWidget) {
    return;
  }

  InGameMenuWidget->SetVisibility(ESlateVisibility::Hidden);
  UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
      this, nullptr, EMouseLockMode::DoNotLock, /*bHideCursorDuringCapture*/ false);
  bShowMouseCursor = true;
}

void ASkaldPlayerController::TryBindWorldMap() {
  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);
  if (bBattleMapActive) {
    if (AWorldMap *WorldMap = CachedWorldMap.Get()) {
      if (WorldMap->OnTerritorySelected.IsAlreadyBound(
              this, &ASkaldPlayerController::HandleTerritorySelected)) {
        WorldMap->OnTerritorySelected.RemoveDynamic(
            this, &ASkaldPlayerController::HandleTerritorySelected);
      }
    }
    CachedWorldMap.Reset();
    World->GetTimerManager().ClearTimer(WorldMapSearchHandle);
    bPendingLocalSelectionRefresh = false;
    return;
  }

  if (CachedWorldMap.IsValid()) {
    World->GetTimerManager().ClearTimer(WorldMapSearchHandle);
    return;
  }
  CachedWorldMap.Reset();

  if (AWorldMap *FoundWorldMap = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(
          World, AWorldMap::StaticClass()))) {
    CachedWorldMap = FoundWorldMap;
    if (!FoundWorldMap->OnTerritorySelected.IsAlreadyBound(
            this, &ASkaldPlayerController::HandleTerritorySelected)) {
      FoundWorldMap->OnTerritorySelected.AddDynamic(
          this, &ASkaldPlayerController::HandleTerritorySelected);
      ensureMsgf(FoundWorldMap->OnTerritorySelected.IsAlreadyBound(
                     this, &ASkaldPlayerController::HandleTerritorySelected),
                 TEXT("Failed to bind HandleTerritorySelected to WorldMap."));
    }
    if (IsLocalController() && GetLocalPlayer() != nullptr) {
      if (RefreshLocalTerritorySelection()) {
        bPendingLocalSelectionRefresh = false;
      }
    }
    World->GetTimerManager().ClearTimer(WorldMapSearchHandle);
  } else {
    World->GetTimerManager().SetTimer(WorldMapSearchHandle, this,
                                      &ASkaldPlayerController::TryBindWorldMap,
                                      0.5f, false);
  }
}

bool ASkaldPlayerController::RefreshLocalTerritorySelection() {
  if (!IsLocalController()) {
    return false;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS) {
    return false;
  }

  const int32 LocalPlayerId = ResolveStablePlayerId(PS);
  if (LocalPlayerId == INDEX_NONE) {
    return false;
  }

  AWorldMap *WorldMap = CachedWorldMap.Get();
  if (!WorldMap) {
    return false;
  }

  if (ATerritory *CachedSelection = PS->SelectedTerritory.Get()) {
    WorldMap->SelectTerritory(CachedSelection, false, LocalPlayerId);
  }

  return true;
}

const FFactionCursorDefinition *ASkaldPlayerController::ResolveCursorDefinition() const {
  if (!FactionCursorData || CurrentFaction == ESkaldFaction::None) {
    return nullptr;
  }

  return FactionCursorData->FactionCursors.Find(CurrentFaction);
}

void ASkaldPlayerController::RefreshFactionCursorFromState() {
  if (!IsLocalController()) {
    return;
  }

  ESkaldFaction DesiredFaction = ESkaldFaction::None;
  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
    DesiredFaction = PS->Faction;
  }

  if (DesiredFaction == ESkaldFaction::None && CachedGameInstance) {
    DesiredFaction = CachedGameInstance->Faction;
  }

  if (DesiredFaction == ESkaldFaction::None || !FactionCursorData ||
      !FactionCursorData->FactionCursors.Contains(DesiredFaction)) {
    ClearFactionCursor();
    return;
  }

  if (CurrentFaction != DesiredFaction) {
    CurrentFaction = DesiredFaction;
  }

  ApplyFactionCursor();
}

void ASkaldPlayerController::ApplyFactionCursor() {
  if (!CanCreateLocalUIWidget()) {
    return;
  }

  ActiveCursorTrailOffset = FVector::ZeroVector;
  const FFactionCursorDefinition *Definition = ResolveCursorDefinition();
  if (!Definition) {
    ClearFactionCursor();
    return;
  }

  ActiveCursorTrailOffset = Definition->CursorTrailOffset;

  UTexture2D *CursorTexture =
      Definition->CursorTexture.IsNull()
          ? nullptr
          : Definition->CursorTexture.LoadSynchronous();

  if (CursorTexture) {
    if (!ActiveCursorWidget) {
      LogWidgetCreationContext(this, TEXT("ApplyFactionCursor"));
      ActiveCursorWidget =
          CreateWidget<UFactionCursorWidget>(this, UFactionCursorWidget::StaticClass());
    }

    if (ActiveCursorWidget) {
      const FVector2D DesiredSize = Definition->CursorDrawSize.IsNearlyZero()
                                        ? FVector2D(CursorTexture->GetSizeX(),
                                                    CursorTexture->GetSizeY())
                                        : Definition->CursorDrawSize;
      ActiveCursorWidget->InitializeCursor(CursorTexture, Definition->CursorHotspot,
                                           DesiredSize);
      SetMouseCursorWidget(EMouseCursor::Default, ActiveCursorWidget);
    } else {
      SetMouseCursorWidget(EMouseCursor::Default, nullptr);
    }
  } else {
    SetMouseCursorWidget(EMouseCursor::Default, nullptr);
    if (ActiveCursorWidget) {
      ActiveCursorWidget->RemoveFromParent();
      ActiveCursorWidget = nullptr;
    }
  }

  if (Definition->CursorTrailFX.IsNull()) {
    if (ActiveCursorTrailFX) {
      ActiveCursorTrailFX->DestroyComponent();
      ActiveCursorTrailFX = nullptr;
      ActiveCursorTrailTemplate.Reset();
    }
    ActiveCursorTrailOffset = FVector::ZeroVector;
  } else {
    UNiagaraSystem *Trail = Definition->CursorTrailFX.LoadSynchronous();
    if (Trail) {
      const bool bNeedsNewTrail =
          !ActiveCursorTrailFX || ActiveCursorTrailTemplate.Get() != Trail;
      if (bNeedsNewTrail) {
        if (ActiveCursorTrailFX) {
          ActiveCursorTrailFX->DestroyComponent();
          ActiveCursorTrailFX = nullptr;
        }

        ActiveCursorTrailFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
            this, Trail, FVector::ZeroVector, FRotator::ZeroRotator,
            FVector::OneVector, /*bAutoDestroy*/ false,
            /*bAutoActivate*/ true);
        if (ActiveCursorTrailFX) {
          ActiveCursorTrailFX->SetUsingAbsoluteLocation(true);
          ActiveCursorTrailFX->SetUsingAbsoluteRotation(true);
          ActiveCursorTrailFX->SetUsingAbsoluteScale(true);
        }
        ActiveCursorTrailTemplate = Trail;
      }
    } else if (ActiveCursorTrailFX) {
      ActiveCursorTrailFX->DestroyComponent();
      ActiveCursorTrailFX = nullptr;
      ActiveCursorTrailTemplate.Reset();
    }
  }
}

void ASkaldPlayerController::ClearFactionCursor() {
  if (ActiveCursorTrailFX) {
    ActiveCursorTrailFX->DestroyComponent();
    ActiveCursorTrailFX = nullptr;
  }
  ActiveCursorTrailTemplate.Reset();
  ActiveCursorTrailOffset = FVector::ZeroVector;
  if (IsLocalController()) {
    SetMouseCursorWidget(EMouseCursor::Default, nullptr);
    if (ActiveCursorWidget) {
      ActiveCursorWidget->RemoveFromParent();
    }
  }
  ActiveCursorWidget = nullptr;

  CurrentFaction = ESkaldFaction::None;
}

void ASkaldPlayerController::PlayCursorHoverSound() {
  if (!IsLocalController()) {
    return;
  }

  const FFactionCursorDefinition *Definition = ResolveCursorDefinition();
  if (!Definition) {
    return;
  }

  if (USoundBase *Hover = Definition->HoverSound.LoadSynchronous()) {
    UGameplayStatics::PlaySound2D(this, Hover);
  }
}

void ASkaldPlayerController::PlayCursorClickSound() {
  if (!IsLocalController()) {
    return;
  }

  const FFactionCursorDefinition *Definition = ResolveCursorDefinition();
  if (!Definition) {
    return;
  }

  if (USoundBase *Click = Definition->ClickSound.LoadSynchronous()) {
    UGameplayStatics::PlaySound2D(this, Click);
  }
}

void ASkaldPlayerController::UpdateCursorFX() {
  if (!ActiveCursorTrailFX) {
    return;
  }

  FVector2D MousePos;
  if (!GetMousePosition(MousePos.X, MousePos.Y)) {
    return;
  }

  FVector WorldPos;
  FVector WorldDir;
  if (!DeprojectScreenPositionToWorld(MousePos.X, MousePos.Y, WorldPos,
                                      WorldDir)) {
    return;
  }

  ActiveCursorTrailFX->SetWorldLocation(WorldPos + WorldDir * 50.f +
                                        ActiveCursorTrailOffset);
}

void ASkaldPlayerController::OnRep_PlayerState() {
  Super::OnRep_PlayerState();

  if (!bHasInitialized && CachedGameInstance &&
      CachedGameInstance->bIsMultiplayer) {
    AutoInitializeFromLobbySelection();
  }

  RefreshFactionCursorFromState();

  InitializeFighterSelectionIfNeeded();

  if (!MainHUD) {
    return;
  }

  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
    MainHUD->LocalPlayerID = ResolveStablePlayerId(PS);
    MainHUD->UpdateResources(PS->Resources);
    MainHUD->SyncPhaseButtons(MainHUD->CurrentPlayerID ==
                                    MainHUD->LocalPlayerID);
  }

  // Newly replicated player state might already be the active turn owner.
  // Refresh local state so clients don't wait for the next host-driven
  // broadcast to enable their HUD and input.
  RefreshTurnDataFromState();
  HandleReplicatedTurnOwnership();
}

void ASkaldPlayerController::OnPossess(APawn *InPawn) {
  Super::OnPossess(InPawn);

  UE_LOG(LogSkald, Log,
         TEXT("OnPossess: Controller=%s Pawn=%s Role=%s RemoteRole=%s"),
         *GetName(), *GetNameSafe(InPawn), *UEnum::GetValueAsString(GetLocalRole()),
         *UEnum::GetValueAsString(GetRemoteRole()));

  if (!IsLocalController()) {
    return;
  }

  UpdateBattleCameraMode();
  ReconcileBattleInputState(TEXT("OnPossess"));
}

void ASkaldPlayerController::PlayerTick(float DeltaTime) {
  Super::PlayerTick(DeltaTime);
  if (InspectCandidate.IsValid()) {
    float X=0,Y=0;
    if (!GetMousePosition(X,Y) || SkaldPresentation::Dragged((FVector2D(X,Y)-InspectOrigin).SizeSquared()))
      InspectCandidate.Reset();
  }

  if (!IsLocalController()) {
    return;
  }

  // If the player has locked in their fighters and the battle manager became
  // available after the selection UI closed, ensure the battle HUD is
  // constructed and displayed.
  if (bBattleHUDReadyToShow && !bBattleHUDVisible) {
    if (!CachedGameInstance) {
      CachedGameInstance = GetGameInstance<USkaldGameInstance>();
    }

    if (CachedGameInstance && CachedGameInstance->GridBattleManager) {
      InitializeBattleHUD();
      EnsureBattleHUDVisible();
    }
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  if (!CachedGameState && GetWorld()) {
    CachedGameState = GetWorld()->GetGameState<ASkaldGameState>();
  }

  if (bAwaitingBattleResultCloseAck && CachedBattleResultDisplayData.bValid &&
      (!IsValid(BattleResultWidget) || !BattleResultWidget->IsInViewport())) {
    bPendingOverworldBattleResults = true;
  }
  if (bPendingOverworldBattleResults && (ReportRetryDelay -= DeltaTime) <= 0.f) {
    PresentCachedReport();
  }
  if (BattleResultWidget && BattleResultWidget->IsInViewport()) {
    UpdateCursorFX();
    return;
  }

  const bool bTickPendingBattleTravelContext =
      CachedGameInstance && CachedGameInstance->IsTravelPending() &&
      CachedGameInstance->HasPendingBattleTravelContext();
  const USkaldBattleLevelManager* TickBattleLevelManager =
      CachedGameInstance ? CachedGameInstance->GetBattleLevelManager() : nullptr;
  const bool bTickStreamedBattleContext =
      TickBattleLevelManager && (TickBattleLevelManager->IsBattleLevelActive() ||
                                 TickBattleLevelManager->IsBattleLevelFullyReady());
  const bool bTickBattleContext =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap) ||
      bTickStreamedBattleContext || bTickPendingBattleTravelContext ||
      (CachedGameInstance && CachedGameInstance->GridBattleManager) ||
      bBattleHUDReadyToShow || bBattleHUDVisible ||
      (FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) ||
      (BattleHudWidget && BattleHudWidget->IsInViewport());
  ASkald_PlayerCharacter* CameraPawn =
      Cast<ASkald_PlayerCharacter>(GetPawn());
  if (!CameraPawn) CameraPawn = Cast<ASkald_PlayerCharacter>(GetViewTarget());
  if (bTickBattleContext &&
      ((!CameraPawn && !OpeningCamera.IsValid()) || (CameraPawn && !CameraPawn->IsBattleCameraActive()) ||
       IsMoveInputIgnored() || IsLookInputIgnored())) {
    ApplyBattleInteractionInputState(TEXT("PlayerTickBattleCameraKeepAlive"));
  }
  const bool TacticalView=bBattleHUDVisible || (BattleHudWidget && BattleHudWidget->IsInViewport());
  UpdateMarchCutaway(bTickBattleContext && TacticalView && SkaldWar::Enabled() ?
      (IsValid(SelectedFighter) ? SelectedFighter.Get() : LockedActiveFighter.Get()) : nullptr);
  if (!bTickBattleContext) {
    ResetBattleOpening();
  } else if (bBattleHUDVisible || (BattleHudWidget && BattleHudWidget->IsInViewport())) {
    TickBattleOpening(DeltaTime);
  }

  UpdateCursorFX();

  const bool bIsHoveringInteractable = IsCursorOverInteractableSlateWidget();
  if (bIsHoveringInteractable && !bWasHoveringInteractable) {
    PlayCursorHoverSound();
  }
  bWasHoveringInteractable = bIsHoveringInteractable;
}

void ASkaldPlayerController::ServerInitPlayerState_Implementation(
    const FString &Name, ESkaldFaction Faction, int32 NumAIPlayers) {
  if (Faction != ESkaldFaction::None && !SkaldArmies::Allows(Faction)) return;
  UE_LOG(LogSkald, Log,
         TEXT("ServerInitPlayerState_Implementation: Name=%s Faction=%d AI=%d"),
         *Name, static_cast<int32>(Faction), NumAIPlayers);

  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
    FString EffectiveName = Name;
    if (EffectiveName.IsEmpty()) {
      EffectiveName = PS->PlayerDisplayName.IsEmpty() ? PS->GetPlayerName()
                                                     : PS->PlayerDisplayName;
    }

    ESkaldFaction EffectiveFaction =
        Faction != ESkaldFaction::None ? Faction : PS->Faction;

    UE_LOG(LogSkald, Log,
           TEXT("ServerInitPlayerState_Implementation: PlayerState=%s"),
           *PS->GetName());
    if (!EffectiveName.IsEmpty()) {
      PS->PlayerDisplayName = EffectiveName;
      PS->SetPlayerName(EffectiveName);
    }

    if (EffectiveFaction != ESkaldFaction::None) {
      PS->Faction = EffectiveFaction;
    }

    if (USkaldGameInstance *GI = Cast<USkaldGameInstance>(GetGameInstance())) {
      if (!GI->bIsMultiplayer || IsLocalController()) {
        GI->AIPlayersToSpawn = NumAIPlayers;
      }
      if (!EffectiveName.IsEmpty()) {
        GI->DisplayName = EffectiveName;
      }
      if (EffectiveFaction != ESkaldFaction::None) {
        GI->Faction = EffectiveFaction;
        GI->TakenFactions.AddUnique(EffectiveFaction);
      }
    }

    if (ASkaldGameMode *GM = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) {
      if (!GM->IsWorldInitialized()) {
        UE_LOG(LogSkald, Log,
               TEXT("ServerInitPlayerState_Implementation: Notify GameMode %s"),
               *GM->GetName());
        GM->HandlePlayerLockedIn(PS);
      } else {
        UE_LOG(LogSkald, Log,
               TEXT("ServerInitPlayerState_Implementation: World already "
                    "initialized"));
      }
    } else {
      UE_LOG(LogSkald, Warning,
             TEXT("ServerInitPlayerState_Implementation: GameMode is null"));
    }
  } else {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerInitPlayerState_Implementation: PlayerState is null"));
  }
}

void ASkaldPlayerController::SetTurnManager(ATurnManager *Manager) {
  ApplyTurnManager(Manager);
}

void ASkaldPlayerController::OnRep_TurnManager() {
  ApplyTurnManager(TurnManager);
}

void ASkaldPlayerController::ApplyTurnManager(ATurnManager *Manager) {
  if (TurnManager) {
    TurnManager->OnWorldStateChanged.RemoveDynamic(
        this, &ASkaldPlayerController::HandleWorldStateChanged);
  }

  TurnManager = Manager;

  if (TurnManager) {
    TurnManager->OnWorldStateChanged.AddDynamic(
        this, &ASkaldPlayerController::HandleWorldStateChanged);
    if (IsLocalPlayerController() && GetLocalPlayer() != nullptr) {
      InitializeFighterSelectionIfNeeded();
    }

    // When the turn manager becomes available (including after loading a
    // saved game) immediately synchronise the HUD so players can interact with
    // the correct phase buttons without waiting for the next broadcast.
    HandleWorldStateChanged();
    RefreshTurnDataFromState();
    HandleReplicatedTurnOwnership();
  }
}

ATurnManager *ASkaldPlayerController::FindTurnManagerActor() const {
  UWorld *World = GetWorld();
  if (!World) {
    return nullptr;
  }

  for (TActorIterator<ATurnManager> It(World); It; ++It) {
    if (ATurnManager *Manager = *It) {
      return Manager;
    }
  }

  return nullptr;
}

void ASkaldPlayerController::InitializeFighterSelectionIfNeeded() {
  if (!CanCreateLocalUIWidget() || IsAIControllerIdentity_PlayerController(this)) {
    return;
  }

  ULocalPlayer *LocalPlayer = GetLocalPlayer();
  if (!LocalPlayer || Player != LocalPlayer) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("InitializeFighterSelectionIfNeeded: Skipping non-owning controller %s (Player=%s LocalPlayer=%s)"),
           *GetNameSafe(this), *GetNameSafe(Player), *GetNameSafe(LocalPlayer));
    return;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }

  const bool bOnBattleMap =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);
  const bool bTravelPending =
      CachedGameInstance && CachedGameInstance->IsTravelPending();
  const bool bHasBattleContext = bOnBattleMap || bTravelPending;
  const FS_BattlePayload CachedBattle = CachedGameState
                                            ? CachedGameState->GetActiveBattlePayload()
                                            : CachedGameInstance
                                                  ? CachedGameInstance->PendingBattle
                                                  : FS_BattlePayload();

  // Only the replicated battle phase (or the authoritative Client_Show RPC)
  // may open fighter selection. Treating a generic pending battle context as
  // selection-ready lets the local controller display and interact with the
  // widget before the streamed BattleGameMode has reset participants/budgets,
  // which races with setup and causes duplicate UI/input-mode churn.
  const bool bInSelectionPhase =
      CachedGameState &&
      CachedGameState->BattlePhase == EBattlePhase::FighterSelection;

  if (!bOnBattleMap && bTravelPending && !bInSelectionPhase) {
    if (FighterSelectionWidget) {
      FighterSelectionWidget->RemoveFromParent();
      FighterSelectionWidget = nullptr;
    }
    return;
  }

  ASkaldPlayerState *SelectionPS = GetPlayerState<ASkaldPlayerState>();
  int32 LocalPlayerId = SelectionPS ? ResolveStablePlayerId(SelectionPS) : INDEX_NONE;

  const bool bHasPendingBattle = CachedBattle.FromTerritoryID > 0 &&
                                 CachedBattle.TargetTerritoryID > 0;
  const bool bLocalIsBattleParticipant = bHasPendingBattle &&
                                         (CachedBattle.AttackerPlayerID == LocalPlayerId ||
                                          CachedBattle.DefenderPlayerID == LocalPlayerId);

  if (!bHasBattleContext) {
    const bool bNeedsSelectionUI = SelectionPS && !SelectionPS->bArmyLockedIn &&
                                   SelectionPS->PendingArmyBudget > 0;

    // Avoid tearing down the selection UI for clients that still need to lock
    // in fighters or that already know they are part of an incoming battle;
    // late battle-map detection can temporarily report that we are not on a
    // battle map even though the player must complete selection.
    if (!bNeedsSelectionUI && !bLocalIsBattleParticipant && FighterSelectionWidget) {
      UE_LOG(LogSkaldBattle, Log,
             TEXT("InitializeFighterSelectionIfNeeded: Removing widget (no battle context; Participant=%d Budget=%d TravelPending=%d). Controller=%s"),
             bLocalIsBattleParticipant ? 1 : 0, SelectionPS ? SelectionPS->PendingArmyBudget : 0,
             CachedGameInstance && CachedGameInstance->IsTravelPending() ? 1 : 0, *GetName());
      FighterSelectionWidget->RemoveFromParent();
      FighterSelectionWidget = nullptr;
    }
    return;
  }

  RequestBattleStateIfNeeded();

  // If we've already locked in and are waiting for the battle HUD to take over,
  // keep the fighter selection screen hidden so we don't immediately flip the
  // input mode back to UI-only.
  if (bBattleHUDReadyToShow) {
    if (FighterSelectionWidget) {
      UE_LOG(LogSkaldBattle, Log,
             TEXT("InitializeFighterSelectionIfNeeded: Battle HUD ready, removing FighterSelection from %s"),
             *GetName());
      FighterSelectionWidget->RemoveFromParent();
      FighterSelectionWidget = nullptr;
    }
    return;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS || PS->bArmyLockedIn || PS->bIsAI) {
    return;
  }

  if (!CachedGameInstance) {
    return;
  }

  const int32 PlayerID = ResolveStablePlayerId(PS);
  int32 PendingBudget = PS->PendingArmyBudget;
  bool bIsParticipant = PS->bIsActiveBattlePlayer;

  if (CachedGameState) {
    FBattlePlayerEntry Entry;
    if (CachedGameState->GetBattleEntryForPlayer(PlayerID, Entry)) {
      bIsParticipant = true;
      PendingBudget = PendingBudget > 0 ? PendingBudget : Entry.PendingArmyBudget;
      if (PS->Faction == ESkaldFaction::None && Entry.Faction != ESkaldFaction::None) {
        PS->Faction = Entry.Faction;
      }
    }
  }

  const FS_BattlePayload Battle = CachedGameState
                                      ? CachedGameState->GetActiveBattlePayload()
                                      : CachedGameInstance->PendingBattle;

  if (!bIsParticipant &&
      (Battle.AttackerPlayerID == PlayerID || Battle.DefenderPlayerID == PlayerID)) {
    bIsParticipant = true;
  }

  // Only allow lock-in UI once we're actually on the battle map.
  // Showing it during travel can let clients submit lock-in before a battle
  // GameMode exists, which drops the selection RPC on the floor.
  const USkaldBattleLevelManager* BattleLevelManager =
      CachedGameInstance ? CachedGameInstance->GetBattleLevelManager() : nullptr;
  const bool bBattleStreamReady =
      !BattleLevelManager || BattleLevelManager->IsBattleLevelFullyReady();
  // Streaming readiness can occasionally lag a frame behind the server phase
  // transition, but do not use bOnBattleMap alone as readiness: GameInstance
  // marks the map active before BattleGameMode setup has reset participants and
  // assigned final budgets. The direct Client_Show RPC remains the immediate
  // authority path; this self-heal path waits for both phase and stream-ready.
  const bool bCanShowSelectionUI =
      bInSelectionPhase && bBattleStreamReady &&
      !CachedGameInstance->IsTravelPending();
  if (!bIsParticipant || PendingBudget <= 0 || !bCanShowSelectionUI) {
    UE_LOG(LogSkaldBattle, Log,
           TEXT("InitializeFighterSelectionIfNeeded: Skipping widget (Local=%s Participant=%d Phase=%d Budget=%d ActiveFlag=%d OnBattleMap=%d HasContext=%d InSelectionPhase=%d StreamReady=%d TravelPending=%d)"),
           *GetNameSafe(this), bIsParticipant ? 1 : 0,
           CachedGameState ? static_cast<int32>(CachedGameState->BattlePhase) : -1, PendingBudget,
           PS->bIsActiveBattlePlayer ? 1 : 0, bOnBattleMap ? 1 : 0,
           bHasBattleContext ? 1 : 0, bInSelectionPhase ? 1 : 0,
           bBattleStreamReady ? 1 : 0,
           CachedGameInstance->IsTravelPending() ? 1 : 0);

    // Preserve cursor + UI input whenever the fighter-selection widget already
    // exists. Replicated turn ownership updates can temporarily report a
    // non-selection phase during travel/load, and forcing GameOnly in that
    // window hides the cursor even though the selection UI is visible.
    if (FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) {
      if (!bShowMouseCursor || !bEnableClickEvents || !bEnableMouseOverEvents) {
        UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
            this, FighterSelectionWidget, EMouseLockMode::DoNotLock,
            /*bHideCursorDuringCapture*/ false);
      }
      bShowMouseCursor = true;
      bEnableClickEvents = true;
      bEnableMouseOverEvents = true;
    }
    return;
  }

  if (!FighterSelectionWidget || !FighterSelectionWidget->IsInViewport()) {
    UE_LOG(LogSkaldBattle, Log,
           TEXT("InitializeFighterSelectionIfNeeded: Controller=%s Participant=%s Budget=%d"),
           *GetName(), bIsParticipant ? TEXT("true") : TEXT("false"), PendingBudget);
    ShowFighterSelectionUI(PendingBudget, PS->Faction);
  }
}

void ASkaldPlayerController::RequestBattleStateIfNeeded() {
  if (!IsLocalController()) {
    return;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }

  if (!CachedGameInstance) {
    return;
  }

  const bool bInBattle = bIsBattleMap || CachedGameInstance->bIsInBattleMap;
  // Restrict pre-map pending-state requests to active travel only. Using
  // HasPendingBattleTravelContext() here can remain true after battle resolve
  // (e.g., cached valid TravelState), which causes repeated
  // ServerRequestPendingBattleState RPCs whenever PendingBattle is empty.
  const bool bHasPendingBattleContext = CachedGameInstance->IsTravelPending();
  if (!bInBattle && !bHasPendingBattleContext) {
    bPendingBattleStateRequest = false;
    return;
  }

  const bool bHasBattlePayload =
      CachedGameInstance->PendingBattle.FromTerritoryID > 0 &&
      CachedGameInstance->PendingBattle.TargetTerritoryID > 0;
  if (bHasBattlePayload) {
    bPendingBattleStateRequest = false;
    return;
  }

  if (bPendingBattleStateRequest) {
    return;
  }

  bPendingBattleStateRequest = true;
  ServerRequestPendingBattleState();
}

void ASkaldPlayerController::ShowFighterSelectionUI(int32 MaxBudget,
                                                    ESkaldFaction Faction) {
  LogWidgetCreationContext(this, TEXT("ShowFighterSelectionUI"));
  if (!CanCreateLocalUIWidget() || !HasUsableLocalViewport(this)) {
    return;
  }

  HideOverworldHUDForBattle();
  bBattleHUDReadyToShow = false;

  if (!FighterSelectionWidgetClass) {
    FighterSelectionWidgetClass = UFighterSelectionWidget::StaticClass();
  }

  if (!FighterSelectionWidget ||
      FighterSelectionWidget->GetClass() != FighterSelectionWidgetClass) {
    if (FighterSelectionWidget) {
      FighterSelectionWidget->RemoveFromParent();
    }

    ULocalPlayer *LocalPlayer = GetLocalPlayer();
    if (!LocalPlayer || Player != LocalPlayer) {
      UE_LOG(LogSkaldBattle, Warning,
             TEXT("ShowFighterSelectionUI: Skipping widget creation for controller without attached local player (%s)."),
             *GetNameSafe(this));
      return;
    }

    FighterSelectionWidget = CreateWidget<UFighterSelectionWidget>(
        this, FighterSelectionWidgetClass);
  }

  if (!FighterSelectionWidget) {
    return;
  }

  int32 PlayerId = INDEX_NONE;
  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
    PlayerId = PS->GetPlayerId();
  }

  FighterSelectionWidget->PlayerFaction = Faction;
  FighterSelectionWidget->MaxCost = MaxBudget;
  FighterSelectionWidget->ChosenFighters.Reset();
  FighterSelectionWidget->CurrentCost = 0;
  FighterSelectionWidget->SetLockInButtonEnabled(true);
  const TArray<FFighterDefinition> Available =
      UFighterDataLibrary::GetFightersForFaction(this, Faction);
  FighterSelectionWidget->SetAvailableFighters(Available);
  UE_LOG(LogSkald, Log,
         TEXT("FighterSelectionWidget: Populated %d entries for faction %d"),
         Available.Num(), static_cast<int32>(Faction));
  if (Available.Num() == 0) {
    UE_LOG(LogSkald, Warning,
           TEXT("SkaldUI: [FighterSelection] No fighters available for faction %d"),
           static_cast<int32>(Faction));
  }
  FighterSelectionWidget->UpdateCostDisplay();

  if (!FighterSelectionWidget->IsInViewport()) {
    FighterSelectionWidget->AddToViewport(30);
  }
  FighterSelectionWidget->SetIsFocusable(true);
  FighterSelectionWidget->SetFocus();
  UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
      this, FighterSelectionWidget, EMouseLockMode::DoNotLock,
      /*bHideCursorDuringCapture*/ false);
  bShowMouseCursor = true;
  bEnableClickEvents = true;
  bEnableMouseOverEvents = true;
  DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;

  UE_LOG(LogSkaldBattle, Log,
         TEXT("ShowFighterSelectionUI: Controller=%s PlayerId=%d Budget=%d Faction=%d"),
         *GetName(), PlayerId, MaxBudget, static_cast<int32>(Faction));
}

void ASkaldPlayerController::Client_ShowFighterSelection_Implementation(
    int32 MaxBudget, ESkaldFaction Faction) {
  if (IsAIControllerIdentity_PlayerController(this)) {
    UE_LOG(LogSkaldBattle, Warning,
           TEXT("Client_ShowFighterSelection ignored for AI-identity controller %s"),
           *GetName());
    if (FighterSelectionWidget) {
      FighterSelectionWidget->RemoveFromParent();
      FighterSelectionWidget = nullptr;
    }
    return;
  }

  UE_LOG(LogSkaldBattle, Log,
         TEXT("Client_ShowFighterSelection: Controller=%s Budget=%d Faction=%d"),
         *GetName(), MaxBudget, static_cast<int32>(Faction));
  ShowFighterSelectionUI(MaxBudget, Faction);
}

void ASkaldPlayerController::Server_LockInSelection_Implementation(
    const TArray<FFighterDefinition> &SelectedFighters)
{
  UE_LOG(LogSkaldBattle, Log,
         TEXT("Server_LockInSelection: %s sent %d fighters"), *GetName(),
         SelectedFighters.Num());

  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    const FS_BattlePayload &Battle = GI->PendingBattle;
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("Server_LockInSelection: PendingBattle AttackerId=%d DefenderId=%d"),
           Battle.AttackerPlayerID, Battle.DefenderPlayerID);
  } else {
    UE_LOG(LogSkaldBattle, Warning,
           TEXT("Server_LockInSelection: GameInstance missing on %s"), *GetName());
  }

  if (ASkald_BattleGameMode *GameMode = ResolveBattleGameMode()) {
    if (UClass *GameModeClass = GameMode->GetClass()) {
      const FString ClassPath = GameModeClass->GetPathName();
      UE_LOG(LogSkaldBattle, Verbose,
             TEXT("Server_LockInSelection: BattleGameMode class=%s (%s)"),
             *GameModeClass->GetName(), *ClassPath);

      if (GameModeClass == ASkald_BattleGameMode::StaticClass()) {
        UE_LOG(LogSkaldBattle, Warning,
               TEXT("Server_LockInSelection: Using native Skald_BattleGameMode. "
                    "Battle sublevels should spawn Skald_BattleGameMode_SC."));
      }
    }

    GameMode->HandleHumanLockIn(this, SelectedFighters);
  } else {
    UE_LOG(LogSkaldBattle, Warning,
           TEXT("Server_LockInSelection: BattleGameMode not resolved for %s"),
           *GetName());
    Client_OnLockInResult(
        false,
        TEXT("Battle is still loading. Please wait a moment and lock in again."));
  }
}

void ASkaldPlayerController::Client_OnLockInResult_Implementation(
    bool bSuccess, const FString &Reason)
{
  UE_LOG(LogSkaldUI, Log, TEXT("LockIn result: %s (%s)"),
         bSuccess ? TEXT("SUCCESS") : TEXT("FAIL"), *Reason);

  if (!bSuccess)
  {
    if (!Reason.IsEmpty())
    {
      UE_LOG(LogSkaldUI, Warning, TEXT("LockIn failed: %s"), *Reason);
    }

    if (IsLocalController() && GEngine && !Reason.IsEmpty())
    {
      GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, Reason);
    }

    if (FighterSelectionWidget)
    {
      FighterSelectionWidget->SetLockInButtonEnabled(true);
    }
    return;
  }

  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>())
  {
    UE_LOG(LogSkaldUI, Log,
           TEXT("LockIn success for PlayerId=%d PendingArmy=%d Budget=%d"),
           PS->GetPlayerId(), PS->PendingArmy.Num(), PS->PendingArmyBudget);
  }
  else
  {
    UE_LOG(LogSkaldUI, Warning,
           TEXT("LockIn success but PlayerState missing for %s"), *GetName());
  }

  HandleFighterSelectionLockedIn();
}

void ASkaldPlayerController::HandleBattlePhaseChanged() {
  if (!CanCreateLocalUIWidget() || IsAIControllerIdentity_PlayerController(this)) {
    return;
  }

  if (const ASkaldGameState *SGS =
          GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr) {
    // Ensure each owning client initializes its own HUD/camera when entering a
    // battle-related phase instead of waiting for host-driven RPCs.
    if (IsLocalController() && GetLocalPlayer() != nullptr) {
      DetectBattleMap();
      InitializeBattleHUD();
      UpdateBattleCameraMode();
      RefreshTurnDataFromState();
      HandleReplicatedTurnOwnership();
    }

    if (SGS->BattlePhase == EBattlePhase::FighterSelection) {
      UE_LOG(LogSkaldBattle, Log,
             TEXT("PlayerController %s entering FighterSelection phase"),
             *GetName());
      RequestBattleStateIfNeeded();
      InitializeFighterSelectionIfNeeded();
    }

    if (SGS->BattlePhase == EBattlePhase::Deploy) {
      UE_LOG(LogSkaldBattle, Log,
             TEXT("PlayerController %s entering Deploy phase; fighters will be"
                  " spawned automatically."),
             *GetName());

      if (!bBattleHUDVisible) {
        // Battle HUD visibility can be reset by intermediate UI transitions
        // (e.g. overworld HUD teardown) between lock-in and deploy. Always
        // force a local re-show when entering deploy so initiative controls are
        // guaranteed to appear.
        bBattleHUDReadyToShow = true;
        EnsureBattleHUDVisible();
      }
    } else if (SGS->BattlePhase != EBattlePhase::FighterSelection &&
               !bBattleHUDVisible) {
      bBattleHUDReadyToShow = true;
      EnsureBattleHUDVisible();
    }
  }
}

bool ASkaldPlayerController::Server_CommitArmy_Validate(
    const TArray<FFighterDefinition> &Chosen) {
  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS) {
    return false;
  }

  int32 TotalCost = 0;
  for (const FFighterDefinition &Def : Chosen) {
    if (Def.Faction != PS->Faction) {
      return false;
    }
    TotalCost += FMath::Max(Def.Stats.ArmyCost, 0);
    if (TotalCost > PS->PendingArmyBudget) {
      return false;
    }
  }

  return true;
}

void ASkaldPlayerController::Server_CommitArmy_Implementation(
    const TArray<FFighterDefinition> &Chosen) {
  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();
  if (!GI) {
    return;
  }
  const FS_BattlePayload Battle = GI->PendingBattle;

  if (PS) {
    const int32 PlayerID = ResolveStablePlayerId(PS);
    if (PlayerID != Battle.AttackerPlayerID &&
        PlayerID != Battle.DefenderPlayerID) {
      return;
    }

    TArray<FFighterDefinition> ValidFighters;
    int32 TotalCost = 0;
    for (const FFighterDefinition &Def : Chosen) {
      if (Def.Faction != PS->Faction) {
        continue;
      }
      const int32 Cost = FMath::Max(Def.Stats.ArmyCost, 0);
      if (TotalCost + Cost > PS->PendingArmyBudget) {
        break;
      }
      ValidFighters.Add(Def);
      TotalCost += Cost;
    }

    PS->PendingArmy = ValidFighters;
    PS->bArmyLockedIn = true;
  }

  if (ASkald_BattleGameMode *BattleGM = ResolveBattleGameMode()) {
    if (PS) {
      BattleGM->RegisterPlayerLockIn(ResolveStablePlayerId(PS));
    }
    BattleGM->TryLaunchBattle();
  }
}

void ASkaldPlayerController::InitializeBattleHUD() {
  if (IsAIControllerIdentity_PlayerController(this) || !Player || !GetLocalPlayer() || !CanCreateLocalUIWidget())
    return;

  if (!HasActiveBattleRuntimeContext()) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("InitializeBattleHUD: skipped outside active battle runtime (Controller=%s BattleMap=%d GIMap=%d TravelPending=%d Phase=%d HasGrid=%d)."),
           *GetNameSafe(this), bIsBattleMap ? 1 : 0,
           CachedGameInstance && CachedGameInstance->bIsInBattleMap ? 1 : 0,
           CachedGameInstance && CachedGameInstance->IsTravelPending() ? 1 : 0,
           CachedGameState ? static_cast<int32>(CachedGameState->BattlePhase) : -1,
           CachedGameInstance && CachedGameInstance->GridBattleManager ? 1 : 0);
    return;
  }

  if (!BattleHUDWidgetClass)
    return;
  if (!BattleHudWidget) {
    LogWidgetCreationContext(this, TEXT("InitializeBattleHUD"));
    BattleHudWidget =
        CreateWidget<UBattleHUDWidget>(this, BattleHUDWidgetClass);
    if (BattleHudWidget) {
      BattleHudWidget->AddToViewport(20);
      BattleHudWidget->SetVisibility(ESlateVisibility::Collapsed);

      // Hook HUD buttons to controller modes
      BattleHudWidget->OnMovePressed.AddDynamic(
          this, &ASkaldPlayerController::BeginMoveMode);
      BattleHudWidget->OnDisengagePressed.AddDynamic(
          this, &ASkaldPlayerController::BeginDisengageMode);
      BattleHudWidget->OnAttackPressed.AddDynamic(
          this, &ASkaldPlayerController::BeginAttackMode);
      BattleHudWidget->OnActivatePressed.AddDynamic(
          this, &ASkaldPlayerController::HandleActivatePressed);
      BattleHudWidget->OnEndTurnPressed.AddDynamic(
          this, &ASkaldPlayerController::HandleEndTurnPressed);
      BattleHudWidget->OnInitiativeRollRequested.AddDynamic(
          this, &ASkaldPlayerController::HandleInitiativeRollRequested);
      BattleHudWidget->OnAttackRollRequested.AddDynamic(
          this, &ASkaldPlayerController::HandleAttackRollRequested);
      BattleHudWidget->OnResolutionComplete.AddDynamic(
          this, &ASkaldPlayerController::HandleDiceResolutionComplete);
      BattleHudWidget->OnDiceOutcomeRevealed.AddDynamic(
          this, &ASkaldPlayerController::HandleDiceOutcomeRevealed);
      BattleHudWidget->OnAbilitySlotPressed.AddDynamic(
          this, &ASkaldPlayerController::HandleAbilityInput);
      OnSelectedFighterChanged.RemoveDynamic(
          BattleHudWidget, &UBattleHUDWidget::HandleSelectedFighterChanged);
      OnSelectedFighterChanged.AddDynamic(
          BattleHudWidget, &UBattleHUDWidget::HandleSelectedFighterChanged);
      BattleHudWidget->SetEndTurnVisibility(false);
      BattleHudWidget->SetActivateEnabled(false);
      BattleHudWidget->SetEndTurnEnabled(false);
      BattleHUD = BattleHudWidget;
    }
  }

  EnsureDiceWidgets();

  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  ASkaldGameState *GameState = CachedGameState;
  if (!GameState && GetWorld()) {
    GameState = GetWorld()->GetGameState<ASkaldGameState>();
    CachedGameState = GameState;
  }

  AFighterPawn *ActiveFighter = nullptr;
  bool bPendingInitiativePrompt = false;
  int32 PendingInitiativeRound = 0;
  // Bind to active-fighter changes
  if (GI && GI->GridBattleManager) {
    CachedBattleManager = GI->GridBattleManager;
    GI->GridBattleManager->OnActiveFighterChanged.RemoveAll(this);
    GI->GridBattleManager->OnActiveFighterChanged.AddDynamic(
        this, &ASkaldPlayerController::HandleActiveFighterChanged);
    GI->GridBattleManager->OnRoundStarted.RemoveAll(this);
    GI->GridBattleManager->OnRoundStarted.AddDynamic(
        this, &ASkaldPlayerController::HandleRoundStarted);
    GI->GridBattleManager->OnInitiativePhaseStarted.RemoveAll(this);
    GI->GridBattleManager->OnInitiativePhaseStarted.AddDynamic(
        this, &ASkaldPlayerController::HandleInitiativePhaseStarted);
    GI->GridBattleManager->OnInitiativeRollCompleted.RemoveAll(this);
    GI->GridBattleManager->OnInitiativeRollCompleted.AddDynamic(
        this, &ASkaldPlayerController::HandleInitiativeRollCompleted);
    GI->GridBattleManager->OnBattleEnded.RemoveDynamic(
        this, &ASkaldPlayerController::HandleBattleEnded);
    GI->GridBattleManager->OnBattleEnded.AddDynamic(
        this, &ASkaldPlayerController::HandleBattleEnded);
    GI->GridBattleManager->OnAttackResolved.RemoveAll(this);
    GI->GridBattleManager->OnAttackResolved.AddDynamic(
        this, &ASkaldPlayerController::HandleAttackResolved);
    GI->GridBattleManager->OnAttackRejected.RemoveAll(this);
    GI->GridBattleManager->OnAttackRejected.AddDynamic(
        this, &ASkaldPlayerController::HandleAttackRejected);
    ActiveFighter = GI->GridBattleManager->GetActiveFighter();

    const int32 CurrentRound = GI->GridBattleManager->GetCurrentRound();
    if (CurrentRound > 0) {
      UpdateBattleRoundDisplay(CurrentRound,
                               GI->GridBattleManager->GetInitiativeWinner());
    }

    bPendingInitiativePrompt = GI->GridBattleManager->IsAwaitingInitiativeRoll();
    PendingInitiativeRound = CurrentRound;
  } else {
    CachedBattleManager.Reset();
  }

  if (GameState) {
    GameState->OnBattleRoundUpdated.RemoveDynamic(
        this, &ASkaldPlayerController::HandleReplicatedBattleRound);
    GameState->OnBattleRoundUpdated.AddDynamic(
        this, &ASkaldPlayerController::HandleReplicatedBattleRound);

    if ((!GI || !GI->GridBattleManager) &&
        GameState->GetReplicatedBattleRound() > 0) {
      UpdateBattleRoundDisplay(GameState->GetReplicatedBattleRound(),
                               GameState->GetBattleInitiativeWinner());
    }
  }

  if (BattleHudWidget) {
    BattleHudWidget->HandleSelectedFighterChanged(SelectedFighter.Get());
  }

  DetermineControlledBattleSide();
  RefreshLockedInFighterList();
  UpdateBattleTerritoryLabel();
  HandleActiveFighterChanged(ActiveFighter);

  if (bPendingInitiativePrompt) {
    const int32 PromptRound = PendingInitiativeRound > 0 ? PendingInitiativeRound : 1;
    HandleInitiativePhaseStarted(PromptRound);
  }
}

void ASkaldPlayerController::ShowOverworldHUD() {
  ResetBattleOpening();
  const bool bBattleResultVisible =
      BattleResultWidget && BattleResultWidget->IsInViewport() &&
      BattleResultWidget->GetVisibility() != ESlateVisibility::Collapsed &&
      BattleResultWidget->GetVisibility() != ESlateVisibility::Hidden;

  if (!bAwaitingBattleResultCloseAck && !bBattleResultVisible) {
    ShowMainHUD();
  }

  if (BattleHudWidget) {
    BattleHudWidget->RemoveFromParent();
    BattleHudWidget = nullptr;
  }
  BattleHUD = nullptr;

  if (FighterSelectionWidget) {
    FighterSelectionWidget->RemoveFromParent();
    FighterSelectionWidget = nullptr;
  }

  bBattleHUDVisible = false;
  bBattleHUDReadyToShow = false;

  if (UWorld *World = GetWorld()) {
    if (AWorldMap *WorldMap = Cast<AWorldMap>(
            UGameplayStatics::GetActorOfClass(World, AWorldMap::StaticClass()))) {
      WorldMap->SetWorldActive(true);
    }
  }
}

void ASkaldPlayerController::HideOverworldHUDForBattle() {
  HideMainHUD();

  // Only tear down overworld presentation here. This function is called by
  // battle-map detection/reconciliation paths after fighter lock-in, so
  // collapsing the battle HUD here races with EnsureBattleHUDVisible() and can
  // leave the local player with no battle HUD or camera input once streaming
  // finishes. Battle HUD lifetime/visibility is managed by
  // EnsureBattleHUDVisible(), ShowOverworldHUD(), and battle-end cleanup.

  if (UWorld *World = GetWorld()) {
    if (AWorldMap *WorldMap = Cast<AWorldMap>(
            UGameplayStatics::GetActorOfClass(World, AWorldMap::StaticClass()))) {
      WorldMap->SetWorldActive(false);
    }
  }
}

void ASkaldPlayerController::EnsureBattleHUDVisible() {
  if (!IsLocalController()) {
    return;
  }

  bBattleHUDReadyToShow = false;

  InitializeBattleHUD();
  if (!BattleHudWidget) {
    return;
  }

  // The battle HUD spans the viewport. Keep it hit-testable so empty-space
  // clicks that Slate routes to the HUD can be forwarded explicitly into the
  // tactical grid handler, while child buttons still consume their own clicks.
  BattleHudWidget->SetVisibility(ESlateVisibility::Visible);
  bBattleHUDVisible = true;

  // After selection lock-in/deploy, restore the battle input policy. This keeps
  // Game+UI active for HUD buttons while letting the HUD forward empty-space
  // clicks to grid/fighter traces and preserve camera controls.
  ApplyBattleInteractionInputState(TEXT("EnsureBattleHUDVisible"));
}

UGridOverlayComponent *ASkaldPlayerController::FindGridOverlay() const {
  if (UWorld *World = GetWorld()) {
    return Skald::GridOverlay::FindActiveGridOverlay(World);
  }

  return nullptr;
}

AFighterPawn *ASkaldPlayerController::FindFighterAtCell(
    const FIntPoint &Cell) const {
  if (UWorld *World = GetWorld()) {
    for (TActorIterator<AFighterPawn> It(World); It; ++It) {
      AFighterPawn *Fighter = *It;
      if (Fighter && Fighter->OccupiesCell(Cell)) {
        return Fighter;
      }
    }
  }
  return nullptr;
}

UGridBattleManager *ASkaldPlayerController::GetBattleManager() const {
  if (CachedBattleManager.IsValid()) {
    return CachedBattleManager.Get();
  }

  USkaldGameInstance *GameInstance = CachedGameInstance;
  if (!GameInstance) {
    GameInstance = GetGameInstance<USkaldGameInstance>();
  }

  if (GameInstance && GameInstance->GridBattleManager) {
    CachedBattleManager = GameInstance->GridBattleManager;
    return CachedBattleManager.Get();
  }

  return nullptr;
}

void ASkaldPlayerController::HandleActiveFighterChanged(
    AFighterPawn *NewFighter) {
  AFighterPawn *PreviousActiveFighter = LockedActiveFighter.Get();
  const bool bHasValidNewFighter = NewFighter && NewFighter->IsAlive();
  const bool bHadActiveFighter = PreviousActiveFighter != nullptr;
  const bool bActiveFighterChanged = PreviousActiveFighter != NewFighter;
  if (BattleHudWidget && bHadActiveFighter && bActiveFighterChanged) {
    BattleHudWidget->HideInitiativeText();
  }

  if (bHasValidNewFighter) {
    LockedActiveFighter = NewFighter;
    SetSelectedFighter(NewFighter, true);
    if (bBattleHUDReadyToShow && !bBattleHUDVisible) {
      EnsureBattleHUDVisible();
    }
  } else {
    LockedActiveFighter = nullptr;
  }

  CancelCommandMode();
  UpdateBattleHUDButtons();
  UpdateBattlePlayersTurnDisplay();
  if (!bHasValidNewFighter) {
    UpdateBattleHUDSelection();
  }

  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    if (bHasValidNewFighter) {
      Grid->HighlightSelection(NewFighter);
    } else if (bHadActiveFighter || SelectedFighter == nullptr) {
      Grid->ClearSelectionHighlight();
    }
  }

  if (IsLocalController()) {
    if (ASkald_PlayerCharacter *CameraPawn = Cast<ASkald_PlayerCharacter>(GetPawn())) {
      // Replicated activation ownership is not a local camera selection.
      // Explicit roster/grid selections retain focus; a handoff must not
      // pull the waiting commander's camera into an enemy or scenery.
      if (bHadActiveFighter && bActiveFighterChanged &&
          CameraPawn->GetCurrentBattleCameraLockTarget() == PreviousActiveFighter) {
        CameraPawn->ClearCameraFocus();
      }
    }
  }

  if (!NewFighter && IsLocalController() && BattleTurnStartSound) {
    USkaldGameInstance *GI = CachedGameInstance;
    if (!GI) {
      GI = GetGameInstance<USkaldGameInstance>();
      CachedGameInstance = GI;
    }

    UGridBattleManager *BattleManager = GI ? GI->GridBattleManager : nullptr;
    if (BattleManager && !BattleManager->IsAwaitingInitiativeRoll()) {
      const bool bAttackerTurn = BattleManager->IsAttackerTurn();
      const bool bFriendlyTurn =
          (bAttackerTurn && bControlsAttackerSide) ||
          (!bAttackerTurn && bControlsDefenderSide);

      if (bFriendlyTurn) {
        int32 AvailableFriendlyFighters = 0;

        if (UWorld *World = GetWorld()) {
          for (TActorIterator<AFighterPawn> It(World); It; ++It) {
            AFighterPawn *Candidate = *It;
            if (!Candidate || !Candidate->IsAlive()) {
              continue;
            }

            if (!IsFriendlyFighter(Candidate)) {
              continue;
            }

            if (Candidate->bIsAttacker != bAttackerTurn) {
              continue;
            }

            if (Candidate->HasActivatedThisRound()) {
              continue;
            }

            ++AvailableFriendlyFighters;
          }
        }

        if (AvailableFriendlyFighters > 0) {
          const int32 CurrentRound =
              FMath::Max(BattleManager->GetCurrentRound(), 1);

          if (LastBattleTurnSoundRound != CurrentRound ||
              bLastBattleTurnSoundWasAttacker != bAttackerTurn ||
              LastBattleTurnSoundAvailableCount != AvailableFriendlyFighters) {
            UGameplayStatics::PlaySound2D(this, BattleTurnStartSound);
            LastBattleTurnSoundRound = CurrentRound;
            bLastBattleTurnSoundWasAttacker = bAttackerTurn;
            LastBattleTurnSoundAvailableCount = AvailableFriendlyFighters;
          }
        }
      }
    }
  }

  UpdateLockedInActiveHighlight();
  RefreshLockedInFighterTurnStates();
}

void ASkaldPlayerController::HandleActorSpawned(AActor *SpawnedActor) {
  if (!SpawnedActor || !BattleHudWidget) {
    return;
  }

  if (AFighterPawn *Fighter = Cast<AFighterPawn>(SpawnedActor)) {
    if (!Fighter->IsAlive()) {
      return;
    }

    if (IsFriendlyFighter(Fighter)) {
      RegisterObservedFighter(Fighter);
      RefreshLockedInFighterList();
    }
  }
}

void ASkaldPlayerController::RegisterObservedFighter(AFighterPawn *Fighter) {
  if (!Fighter || !IsFriendlyFighter(Fighter)) {
    return;
  }

  if (ObservedFriendlyFighters.Contains(Fighter)) {
    return;
  }

  Fighter->OnDestroyed.AddDynamic(
      this, &ASkaldPlayerController::HandleTrackedFighterDestroyed);
  ObservedFriendlyFighters.Add(Fighter);
}

void ASkaldPlayerController::HandleTrackedFighterDestroyed(
    AActor *DestroyedActor) {
  AFighterPawn *DestroyedFighter = Cast<AFighterPawn>(DestroyedActor);
  if (!DestroyedFighter) {
    return;
  }

  if (ObservedFriendlyFighters.Contains(DestroyedFighter)) {
    DestroyedFighter->OnDestroyed.RemoveDynamic(
        this, &ASkaldPlayerController::HandleTrackedFighterDestroyed);
    ObservedFriendlyFighters.Remove(DestroyedFighter);
  }

  RefreshLockedInFighterList();
}

void ASkaldPlayerController::RefreshLockedInFighterList() {
  if (!BattleHudWidget) {
    return;
  }

  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  TArray<AFighterPawn *> OrderedFighters;
  if (GI && GI->GridBattleManager) {
    OrderedFighters = GI->GridBattleManager->GetInitiativeOrderSnapshot();
  }

  TArray<AFighterPawn *> FriendlyFighters;
  TArray<AFighterPawn *> EnemyFighters;
  FriendlyFighters.Reserve(OrderedFighters.Num());
  EnemyFighters.Reserve(OrderedFighters.Num());

  auto ConsiderFighter = [&](AFighterPawn *Fighter) {
    if (!Fighter || !Fighter->IsAlive()) {
      return;
    }

    if (IsFriendlyFighter(Fighter)) {
      FriendlyFighters.AddUnique(Fighter);
    } else {
      EnemyFighters.AddUnique(Fighter);
    }
  };

  for (AFighterPawn *Fighter : OrderedFighters) {
    ConsiderFighter(Fighter);
  }

  if (UWorld *World = GetWorld()) {
    for (TActorIterator<AFighterPawn> It(World); It; ++It) {
      ConsiderFighter(*It);
    }
  }

  for (AFighterPawn *Fighter : FriendlyFighters) {
    RegisterObservedFighter(Fighter);
  }

  for (auto It = ObservedFriendlyFighters.CreateIterator(); It; ++It) {
    AFighterPawn *Tracked = It->Get();
    const bool bValid = Tracked && Tracked->IsAlive() && IsFriendlyFighter(Tracked);
    if (!bValid) {
      if (Tracked) {
        Tracked->OnDestroyed.RemoveDynamic(
            this, &ASkaldPlayerController::HandleTrackedFighterDestroyed);
      }
      It.RemoveCurrent();
    }
  }

  BattleHudWidget->SetLockedInFighters(FriendlyFighters);
  BattleHudWidget->SetEnemyLockedInFighters(EnemyFighters);
  UpdateLockedInActiveHighlight();
  UpdateLockedInSelectionHighlight();
  BattleHudWidget->RefreshLockedInFighterTurnStates();
}

void ASkaldPlayerController::RefreshLockedInFighterTurnStates() {
  if (BattleHudWidget) {
    BattleHudWidget->RefreshLockedInFighterTurnStates();
  }
}

void ASkaldPlayerController::UpdateLockedInSelectionHighlight() {
  if (!BattleHudWidget) {
    return;
  }

  AFighterPawn *Selected = SelectedFighter.Get();
  if (Selected && IsFriendlyFighter(Selected)) {
    BattleHudWidget->SetHighlightedLockedInFighter(Selected);
    BattleHudWidget->SetHighlightedEnemyLockedInFighter(nullptr);
  } else {
    BattleHudWidget->SetHighlightedLockedInFighter(nullptr);
    BattleHudWidget->SetHighlightedEnemyLockedInFighter(Selected);
  }
}

void ASkaldPlayerController::UpdateLockedInActiveHighlight() {
  if (!BattleHudWidget) {
    return;
  }

  AFighterPawn *Active = LockedActiveFighter.Get();
  if (Active && IsFriendlyFighter(Active)) {
    BattleHudWidget->SetActiveLockedInFighter(Active);
    BattleHudWidget->SetActiveEnemyLockedInFighter(nullptr);
  } else {
    BattleHudWidget->SetActiveLockedInFighter(nullptr);
    BattleHudWidget->SetActiveEnemyLockedInFighter(Active);
  }
}

void ASkaldPlayerController::RequestLockedInEntrySelection(AFighterPawn *Fighter) {
  HandleLockedInEntrySelected(Fighter);
}

void ASkaldPlayerController::RequestEnemyLockedInEntrySelection(
    AFighterPawn *Fighter) {
  HandleEnemyLockedInEntrySelected(Fighter);
}

void ASkaldPlayerController::HandleLockedInEntrySelected(AFighterPawn *Fighter) {
  if (!Fighter || !IsFriendlyFighter(Fighter)) {
    return;
  }

  SetSelectedFighter(Fighter, true);
  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    const FIntPoint FighterCell = Fighter->GetCurrentCell();
    if (Grid->IsCellInBounds(FighterCell)) {
      HighlightClickedCell(Grid, FighterCell);
    }
    Grid->HighlightSelection(Fighter);
  }
  UpdateLockedInSelectionHighlight();

  const USkaldBattleLevelManager* SelectBattleLevelManager =
      CachedGameInstance ? CachedGameInstance->GetBattleLevelManager() : nullptr;
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap) ||
      (SelectBattleLevelManager &&
       (SelectBattleLevelManager->IsBattleLevelActive() ||
        SelectBattleLevelManager->IsBattleLevelFullyReady()));

  if (IsLocalController() && bBattleMapActive) {
    UpdateBattleCameraMode();
    if (Fighter->IsAlive()) {
      if (ASkald_PlayerCharacter *CameraPawn = Cast<ASkald_PlayerCharacter>(GetPawn())) {
        CameraPawn->FocusCameraOnActor(Fighter);
      }
    }
  }
}

void ASkaldPlayerController::HandleEnemyLockedInEntrySelected(
    AFighterPawn *Fighter) {
  if (!Fighter || IsFriendlyFighter(Fighter)) {
    return;
  }

  SetSelectedFighter(Fighter, true);

  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    const FIntPoint FighterCell = Fighter->GetCurrentCell();
    if (Grid->IsCellInBounds(FighterCell)) {
      HighlightClickedCell(Grid, FighterCell);
    }
    Grid->HighlightSelection(Fighter);
  }
  UpdateLockedInSelectionHighlight();

  const USkaldBattleLevelManager* SelectBattleLevelManager =
      CachedGameInstance ? CachedGameInstance->GetBattleLevelManager() : nullptr;
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap) ||
      (SelectBattleLevelManager &&
       (SelectBattleLevelManager->IsBattleLevelActive() ||
        SelectBattleLevelManager->IsBattleLevelFullyReady()));

  if (IsLocalController() && bBattleMapActive) {
    UpdateBattleCameraMode();
    if (Fighter->IsAlive()) {
      if (ASkald_PlayerCharacter *CameraPawn = Cast<ASkald_PlayerCharacter>(GetPawn())) {
        CameraPawn->FocusCameraOnActor(Fighter);
      }
    }
  }
}

void ASkaldPlayerController::DetectBattleMap() {
  const bool bWasBattleMap = bIsBattleMap;

  bool bDetectedBattleMap = false;

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  // Battle maps are streamed into the persistent world, so the current UWorld
  // name is not a reliable indicator. Prefer the game-instance battle flag, but
  // only recover it once the streamed battle level is fully loaded and visible.
  // TriggerGridBattle creates GridBattleManager before requesting the stream;
  // treating that allocation (or a mere active streaming request) as proof that
  // the battle map is active bypasses the loading guard and can switch clients
  // into battle mode before the map is ready.
  if (CachedGameInstance) {
    bDetectedBattleMap = CachedGameInstance->bIsInBattleMap;

    if (!bDetectedBattleMap) {
      const bool bBattleTravelOrResolutionPending =
          CachedGameInstance->IsTravelPending() ||
          CachedGameInstance->bPendingBattleResolution ||
          CachedGameInstance->PendingBattleResolution.bValid;
      if (!bBattleTravelOrResolutionPending) {
        if (USkaldBattleLevelManager* BattleLevelManager =
                CachedGameInstance->GetBattleLevelManager()) {
          bDetectedBattleMap = BattleLevelManager->PromoteLoadedBattleLevelIfReady(
              TEXT("DetectBattleMap"));
        }
      }
    }

    // An active battle GameMode alone is not enough to promote the local battle
    // flag. Streamed GameMode actors can BeginPlay while Unreal is still
    // finalizing level visibility, so promotion remains owned by the streaming
    // manager readiness check above.

    if (bDetectedBattleMap && !CachedGameInstance->bIsInBattleMap) {
      UE_LOG(LogSkaldBattle, Warning,
             TEXT("DetectBattleMap: restoring streamed battle-map active flag for %s"),
             *GetName());
      CachedGameInstance->SetBattleMapActive(true);
    }
  }

  bIsBattleMap = bDetectedBattleMap;

  if (bIsBattleMap != bWasBattleMap) {
    UpdateBattleCameraMode();
  }

  if (bIsBattleMap && !bWasBattleMap) {
    LastStrategicInitiativeSoundRound = INDEX_NONE;
    LastBattleInitiativeSoundRound = INDEX_NONE;
    LastBattleTurnSoundRound = INDEX_NONE;
    bLastBattleTurnSoundWasAttacker = false;
    LastBattleTurnSoundAvailableCount = INDEX_NONE;
  }

  if (bIsBattleMap) {
    HideOverworldHUDForBattle();

    const bool bSelectionVisible =
        FighterSelectionWidget && FighterSelectionWidget->IsInViewport() &&
        FighterSelectionWidget->GetVisibility() != ESlateVisibility::Collapsed &&
        FighterSelectionWidget->GetVisibility() != ESlateVisibility::Hidden;
    const bool bBattlePhaseAllowsHud =
        !CachedGameState ||
        CachedGameState->BattlePhase != EBattlePhase::FighterSelection;

    // The battle manager is created after Deploy/TryLaunchBattle, while
    // streamed level callbacks can re-run DetectBattleMap in between. If a
    // previous pass already consumed bBattleHUDReadyToShow, still restore the
    // HUD once there is an active battle manager and no modal selection widget.
    if ((GetBattleManager() || (!HasAuthority() && CachedGameState &&
         CachedGameState->BattlePhase == EBattlePhase::Deploy)) &&
        !bSelectionVisible && bBattlePhaseAllowsHud &&
        (bBattleHUDReadyToShow || !bBattleHUDVisible)) {
      EnsureBattleHUDVisible();
    }
  } else {
    ShowOverworldHUD();
  }

  if (IsLocalController()) {
    InitializeFighterSelectionIfNeeded();
  }
}

void ASkaldPlayerController::HandleWorldBeginPlay(UWorld *LoadedWorld) {
  if (!LoadedWorld || LoadedWorld != GetWorld() || !IsLocalPlayerController()) {
    return;
  }

  DetectBattleMap();

  if (!bIsBattleMap) {
    InitializeHUDWidget();
    ShowOverworldHUD();
    TryBindWorldMap();
  }

  InitializeFighterSelectionIfNeeded();

  // Reconstruct HUD/turn ownership from replicated state immediately after
  // loading so clients don't wait for the next broadcast to gain control.
  RefreshTurnDataFromState();
  HandleReplicatedTurnOwnership();

  // On battle maps, rebuild the replicated battle context (HUD, camera,
  // selection UI) so travel timing doesn't leave the client waiting for a
  // host-driven kickoff.
  if (bIsBattleMap) {
    HandleReplicatedBattlePayload();
  }
}

void ASkaldPlayerController::ShowTurnAnnouncement(const FString &PlayerName,
                                                  bool bIsMyTurn) {
  if (!IsLocalController()) {
    ClientShowTurnAnnouncement(PlayerName, bIsMyTurn);
    return;
  }

  ShowTurnAnnouncementLocal(PlayerName, bIsMyTurn);
}

void ASkaldPlayerController::ShowTurnAnnouncementLocal(
    const FString &PlayerName, bool bIsMyTurn) {
  if (MainHUD) {
    MainHUD->ShowTurnAnnouncement(PlayerName);
    MainHUD->ShowTurnMessage(bIsMyTurn);
  } else if (GEngine) {
    const FString Message = FString::Printf(TEXT("%s's Turn"), *PlayerName);
    GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow, Message);
  }

  const bool bShouldPlayEnemyCue = !bIsMyTurn && EnemyTurnSFX;
  if (bShouldPlayEnemyCue) {
    const bool bOnWorldMap =
        !bIsBattleMap &&
        !(CachedGameInstance && CachedGameInstance->bIsInBattleMap);
    if (bOnWorldMap) {
      UGameplayStatics::PlaySound2D(this, EnemyTurnSFX);
    }
  }
}

void ASkaldPlayerController::NotifyTurnEnded(const FString &PlayerName) {
  if (!IsLocalController()) {
    ClientNotifyTurnEnded(PlayerName);
    return;
  }

  NotifyTurnEndedLocal(PlayerName);
}

void ASkaldPlayerController::NotifyTurnEndedLocal(const FString &PlayerName) {
  bLocalTurnActive = false;
  if (MainHUD) {
    MainHUD->ShowTurnEnded(PlayerName);
  }
}

void ASkaldPlayerController::ClientShowTurnAnnouncement_Implementation(
    const FString &PlayerName, bool bIsMyTurn) {
  ShowTurnAnnouncementLocal(PlayerName, bIsMyTurn);
}

void ASkaldPlayerController::ClientNotifyTurnEnded_Implementation(
    const FString &PlayerName) {
  NotifyTurnEndedLocal(PlayerName);
}

bool ASkaldPlayerController::IsMyTurn() const {
  const UWorld *World = GetWorld();
  if (!World) {
    return false;
  }

  const ASkaldGameState *GameState = World->GetGameState<ASkaldGameState>();
  const ASkaldPlayerState *MyPlayerState = GetPlayerState<ASkaldPlayerState>();
  const USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();
  if (!GameState || !MyPlayerState || MyPlayerState->IsEliminated ||
      GameState->HasTerminalMatchResult() || (GI && GI->HasTerminalMatchResult())) {
    return false;
  }

  // Startup guard for authority: block local-turn ownership until turns have
  // officially started. This must run before active-player/current-player
  // ownership checks; otherwise startup ordering can mark a host as active
  // while StartTurns has not run yet.
  if (HasAuthority()) {
    const ATurnManager* LocalTurnManager = TurnManager;
    if (!LocalTurnManager && World) {
      if (const ASkaldGameMode* LocalGameMode =
              World->GetAuthGameMode<ASkaldGameMode>()) {
        LocalTurnManager = LocalGameMode->GetTurnManager();
      }
    }
    if (LocalTurnManager && !LocalTurnManager->HasTurnsStarted() &&
        LocalTurnManager->GetCurrentPhase() != ETurnPhase::ArmyPlacement) {
      return false;
    }
  }

  const int32 MyStableId = MyPlayerState->GetStablePlayerId();
  if (GameState->ActivePlayerId != INDEX_NONE) {
    return GameState->ActivePlayerId == MyStableId;
  }

  // During startup, replicated active-id can transiently be INDEX_NONE while
  // CurrentTurnIndex still points at a default roster entry. Treat this state
  // as "no owner yet" so local HUD actions (e.g. initiative button paths) do
  // not run optimistic local-turn logic that server authority can reject.
  const ATurnManager* StartupTurnManager = TurnManager;
  if (!StartupTurnManager && World) {
    StartupTurnManager = World->GetAuthGameMode<ASkaldGameMode>()
                           ? World->GetAuthGameMode<ASkaldGameMode>()
                                 ->GetTurnManager()
                           : nullptr;
  }
  if (StartupTurnManager && !StartupTurnManager->HasTurnsStarted()) {
    return false;
  }

  if (ASkaldPlayerState *Current = GameState->GetCurrentPlayer()) {
    return Current->GetStablePlayerId() == MyStableId;
  }

  // Fallback startup guard: only apply the TurnManager started-state check on
  // authority. On remote clients, TurnManager doesn't replicate its started
  // flag, so HasTurnsStarted() can stay false while replicated CurrentTurnIndex
  // and CurrentPlayer are already valid.
  if (HasAuthority()) {
    const ATurnManager* LocalTurnManager = TurnManager;
    if (!LocalTurnManager && World) {
      if (const ASkaldGameMode* LocalGameMode =
              World->GetAuthGameMode<ASkaldGameMode>()) {
        LocalTurnManager = LocalGameMode->GetTurnManager();
      }
    }
    if (LocalTurnManager && !LocalTurnManager->HasTurnsStarted() &&
        LocalTurnManager->GetCurrentPhase() != ETurnPhase::ArmyPlacement) {
      return false;
    }
  }

  return false;
}

void ASkaldPlayerController::StartTurn() {
  if (HasAuthority()) {
    if (ASkaldGameState *GS = GetWorld()->GetGameState<ASkaldGameState>()) {
      if (ASkaldPlayerState *MyPS = GetPlayerState<ASkaldPlayerState>()) {
        int32 NewIndex = GS->FindTurnIndexForStableId(MyPS->GetStablePlayerId());
        if (NewIndex == INDEX_NONE) {
          NewIndex = GS->PlayerArray.IndexOfByKey(MyPS);
        }
        if (NewIndex != INDEX_NONE) {
          GS->CurrentTurnIndex = NewIndex;
          GS->SetActivePlayerId(MyPS->GetStablePlayerId());
          GS->OnTurnIndexChanged.Broadcast(NewIndex);
        }
      }
    }
  }

  if (IsLocalController()) {
    RefreshTurnDataFromState();
    HandleReplicatedTurnOwnership();
  }
}

void ASkaldPlayerController::ExecuteLocalTurnStart() {
  bLocalTurnActive = true;
  UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
      this, nullptr, EMouseLockMode::DoNotLock, false);
  bShowMouseCursor = true;
  bEnableClickEvents = true;
  bEnableMouseOverEvents = true;
  DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;

  const bool bOnWorldMap =
      !bIsBattleMap &&
      !(CachedGameInstance && CachedGameInstance->bIsInBattleMap);

  if (bOnWorldMap && WorldTurnStartSound) {
    UGameplayStatics::PlaySound2D(this, WorldTurnStartSound);
  }
}

void ASkaldPlayerController::EndTurn() {
  if (!EnsureTurnManager(TEXT("EndTurn"))) {
    return;
  }

  if (!HasAuthority()) {
    UE_LOG(LogSkald, Log,
           TEXT("[TurnState] %s requesting ServerEndTurn (ActivePlayerId=%d)"),
           *GetName(),
           GetWorld() && GetWorld()->GetGameState<ASkaldGameState>()
               ? GetWorld()->GetGameState<ASkaldGameState>()->ActivePlayerId
               : INDEX_NONE);
    ServerEndTurn();
    return;
  }

  ServerEndTurn_Implementation();
}

void ASkaldPlayerController::ServerEndTurn_Implementation() {
  if (!EnsureTurnManager(TEXT("ServerEndTurn"))) {
    return;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  const int32 PlayerId = PS ? PS->GetStablePlayerId() : INDEX_NONE;
  ASkaldGameState *GS = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>()
                                   : nullptr;

  if (!PS || !GS) {
    UE_LOG(LogSkald, Warning,
           TEXT("[TurnState] ServerEndTurn rejected: PS=%s GS=%s for %s"),
           PS ? TEXT("valid") : TEXT("null"), GS ? TEXT("valid") : TEXT("null"),
           *GetName());
    return;
  }

  const bool bOwnsTurnViaActiveId = GS->ActivePlayerId == PlayerId;
  const bool bOwnsTurnViaIndex =
      GS->GetCurrentPlayer() &&
      GS->GetCurrentPlayer()->GetStablePlayerId() == PlayerId;

  if (PS->Campaign.Version == 1 && TurnManager->GetActiveController() != this) return;
  if (!bOwnsTurnViaActiveId && !bOwnsTurnViaIndex) {
    UE_LOG(LogSkald, Warning,
           TEXT("[TurnState] ServerEndTurn rejected for %s: PlayerId=%d ActivePlayerId=%d IndexOwner=%s"),
           *GetName(), PlayerId, GS->ActivePlayerId,
           GS->GetCurrentPlayer()
               ? *GS->GetCurrentPlayer()->GetResolvedPlayerName(TEXT("ServerEndTurn"))
               : TEXT("none"));
    return;
  }

  UE_LOG(LogSkald, Log,
         TEXT("[TurnState] ServerEndTurn advancing turn for PlayerId=%d"),
         PlayerId);

  TurnManager->AdvanceTurn();
}

void ASkaldPlayerController::EndPhase() {
  if (!HasAuthority()) {
    if (TurnManager && TurnManager->HasPendingBattlePreparation()) {
      NotifyActionError_Implementation(PendingBattlePhaseError);
      return;
    }

    ServerEndPhase();
    return;
  }

  HandleEndPhaseInternal();
}

void ASkaldPlayerController::ServerEndPhase_Implementation() {
  HandleEndPhaseInternal();
}

void ASkaldPlayerController::ServerAcknowledgeBattleResults_Implementation() {
  if (!EnsureTurnManager(TEXT("ServerAcknowledgeBattleResults"))) {
    return;
  }

  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
    const int32 StableId = PS->GetStablePlayerId();
    const int32 PlayerId = StableId > 0 ? StableId : PS->GetPlayerId();
    if (PlayerId > 0) {
      TurnManager->NotifyBattleResultAcknowledged(PlayerId);
    }
  }
}

void ASkaldPlayerController::HandleEndPhaseInternal() {
  if (!EnsureTurnManager(TEXT("EndPhase"))) {
    return;
  }

  if (TurnManager->HasPendingBattlePreparation()) {
    if (IsLocalController()) {
      NotifyActionError_Implementation(PendingBattlePhaseError);
    } else {
      NotifyActionError(PendingBattlePhaseError);
    }
    return;
  }

  if (HasAuthority()) {
    ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
    if (!PS) {
      UE_LOG(LogSkald, Warning,
             TEXT("HandleEndPhaseInternal: %s has no PlayerState; rejecting."),
             *GetName());
      return;
    }

    if (ASkaldGameState *GS = GetWorld()->GetGameState<ASkaldGameState>()) {
      const int32 PlayerId = PS->GetStablePlayerId();
      const bool bOwnsTurnViaActiveId = GS->ActivePlayerId == PlayerId;
      int32 MyIndex = GS->FindTurnIndexForStableId(PlayerId);
      if (MyIndex == INDEX_NONE) {
        MyIndex = GS->PlayerArray.IndexOfByKey(PS);
      }
      const bool bOwnsTurnViaIndex =
          MyIndex != INDEX_NONE && GS->CurrentTurnIndex == MyIndex;
      if (PS->Campaign.Version == 1 && TurnManager->GetActiveController() != this) return;
      if (!bOwnsTurnViaActiveId && !bOwnsTurnViaIndex) {
        const FString IndexOwner =
            GS->GetCurrentPlayer()
                ? GS->GetCurrentPlayer()->GetResolvedPlayerName(
                      TEXT("HandleEndPhaseInternal"))
                : TEXT("none");
        UE_LOG(LogSkald, Warning,
               TEXT("HandleEndPhaseInternal: %s attempted to end phase out of turn (PlayerId=%d ActivePlayerId=%d CurrentIndex=%d Owner=%s)"),
               *GetName(), PlayerId, GS->ActivePlayerId, GS->CurrentTurnIndex,
               *IndexOwner);
        return;
      }
    } else {
      UE_LOG(LogSkald, Warning,
             TEXT("HandleEndPhaseInternal: %s missing GameState; rejecting."),
             *GetName());
      return;
    }
  }

  ETurnPhase Phase = TurnManager->GetCurrentPhase();
  if (Phase == ETurnPhase::ArmyPlacement) {
    if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
      if (PS->bTabletopSetup) {
        NotifyActionError(TEXT("Confirm a deployment of 1 to 5 points to pass the turn."));
        return;
      }
      if (HasAuthority() && PS->DeployableUnits > 0) {
        const int32 Distributed = TurnManager->DistributeArmyPlacementUnits(PS);
        if (Distributed > 0) {
          TurnManager->BroadcastDeployableUnits(PS);
        }
      }
      if (PS->DeployableUnits < 0) {
        PS->DeployableUnits = 0;
      }
      TurnManager->BroadcastDeployableUnits(PS);
    }
  }

  // A duplicate End Attack request must not discard the entire action window.
  if (Phase == ETurnPhase::EndActions) return;
  TurnManager->EndCurrentPhase();
}

bool ASkaldPlayerController::ValidateAttack(int32 FromID, int32 ToID,
                                            int32 ArmySent, bool bUseSiege,
                                            FString *OutError) {
  if (TurnManager && TurnManager->HasPendingBattlePreparation()) {
    if (OutError) {
      *OutError = PendingBattleAttackError;
    }
    return false;
  }

  if (!TurnManager) {
    if (OutError) {
      *OutError = TEXT("Turn system unavailable");
    }
    return false;
  }

  if (!IsMyTurn()) {
    if (OutError) {
      *OutError = TEXT("It is not your turn");
    }
    return false;
  }

  if (TurnManager->GetCurrentPhase() != ETurnPhase::Attack) {
    if (OutError) {
      *OutError = TEXT("Attacks can only be made during the attack phase");
    }
    return false;
  }

  AWorldMap *WorldMap = Cast<AWorldMap>(
      UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
  if (!WorldMap) {
    if (OutError) {
      *OutError = TEXT("World map not found");
    }
    return false;
  }

  ATerritory *Source = WorldMap->GetTerritoryById(FromID);
  ATerritory *Target = WorldMap->GetTerritoryById(ToID);
  if (!Source || !Target) {
    if (OutError) {
      *OutError = TEXT("Invalid territory selection");
    }
    return false;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS) {
    if (OutError) {
      *OutError = TEXT("Missing player state");
    }
    return false;
  }

  if (PS->Campaign.Version == 1 && !SkaldCampaign::CanTarget(PS->Campaign.Turn,
      PS->Campaign.AttackTargets.Num(), PS->Campaign.AttackTargets.Contains(ToID))) {
    if (OutError) *OutError = TEXT("First turn limit reached. Attack one of the two previously chosen territories.");
    return false;
  }
  if (Source == Target) {
    if (OutError) {
      *OutError = TEXT("Cannot attack the same territory");
    }
    return false;
  }

  if (Source->OwningPlayer != PS) {
    if (OutError) {
      *OutError = TEXT("You may only attack from territories you control");
    }
    return false;
  }

  if (Target->OwningPlayer == PS) {
    if (OutError) {
      *OutError = TEXT("You may only attack enemy territories");
    }
    return false;
  }

  if (!WorldMap->AreTerritoriesAdjacent(Source, Target) &&
      !(PS->Campaign.Version == 1 && SkaldSea::Between(Source,Target) == SkaldSea::Route::Ocean)) {
    if (OutError) {
      *OutError = TEXT("Cannot attack non-adjacent territory");
    }
    return false;
  }

  if (ArmySent <= 0 || ArmySent > Source->MobilePoints()) {
    if (OutError) {
      *OutError = TEXT("Invalid army count for attack");
    }
    return false;
  }

  if (PS->Campaign.Version == 1) {
    const auto Route = SkaldSea::Between(Source, Target);
    if (Route != SkaldSea::Route::Inland && SkaldSea::Boats(Source) < SkaldSea::Required(ArmySent)) {
      if (OutError) *OutError = FString::Printf(TEXT("Embark %d points with %d boats at %s. Each carries 20."),
          ArmySent, SkaldSea::Required(ArmySent), *Source->TerritoryName);
      return false;
    }
    if (Route == SkaldSea::Route::Ocean && PS->Campaign.Fleet.Points) {
      if (OutError) *OutError = TEXT("A fleet is already crossing the great ocean.");
      return false;
    }
  }
  if (PS->Campaign.Version == 1 && Target->bIsCapital) {
    const auto Stock = Source->Equipment.Read();
    if (!Stock.CanAssault(ArmySent)) {
      if (OutError) *OutError = TEXT("A capital assault needs 20 mobile points and scaling ladders at the origin.");
      return false;
    }
    if (Target->Equipment.Read().Qty[Stock.LadderToken()] == MAX_int32) {
      if (OutError) *OutError = TEXT("The destination cannot hold another ladder set.");
      return false;
    }
  }
  if (!SkaldHelpers::MeetsCapitalAttackRequirement(Target->bIsCapital,
                                                   ArmySent)) {
    if (OutError) {
      *OutError = TEXT("Insufficient forces to attack capital");
    }
    return false;
  }

  return true;
}

bool ASkaldPlayerController::ValidateMoveRequest(
    AWorldMap *WorldMap, int32 FromID, int32 ToID, int32 Troops,
    ATerritory *&OutSource, ATerritory *&OutTarget, FString &OutError) const {
  OutSource = nullptr;
  OutTarget = nullptr;

  if (!WorldMap) {
    OutError = TEXT("World map not found");
    return false;
  }

  OutSource = WorldMap->GetTerritoryById(FromID);
  OutTarget = WorldMap->GetTerritoryById(ToID);
  if (!OutSource || !OutTarget) {
    OutError = TEXT("Invalid territory selection");
    return false;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS) {
    OutError = TEXT("Missing player state");
    return false;
  }

  if (OutSource->OwningPlayer != PS || OutTarget->OwningPlayer != PS) {
    OutError = TEXT("You may only move between your territories");
    return false;
  }

  const int32 MaxMovable = PS->Campaign.Fortifiable(FromID, OutSource->MobilePoints());
  if (Troops <= 0 || Troops > MaxMovable) {
    OutError = TEXT("Invalid troop count for movement");
    return false;
  }

  TArray<ATerritory *> Path;
  if (PS->Campaign.Version == 1 && SkaldSea::Between(OutSource,OutTarget) == SkaldSea::Route::Ocean)
    return true;
  if (!WorldMap->FindPath(OutSource, OutTarget, Path) || Path.Num() < 2) {
    OutError =
        TEXT("Selected territories must be connected by a friendly path");
    return false;
  }

  return true;
}

void ASkaldPlayerController::HandleAttackRequested(int32 FromID, int32 ToID,
                                                   int32 ArmySent,
                                                   bool bUseSiege) {
  UE_LOG(LogSkald, Log, TEXT("HUD attack from %d to %d with %d"), FromID, ToID,
         ArmySent);

  if (TurnManager && TurnManager->HasPendingBattlePreparation()) {
    NotifyActionError_Implementation(PendingBattleAttackError);
    return;
  }

  FString Error;
  if (!ValidateAttack(FromID, ToID, ArmySent, bUseSiege, &Error)) {
    NotifyActionError(Error);
    return;
  }

  ServerHandleAttack(FromID, ToID, ArmySent, bUseSiege);
}

void ASkaldPlayerController::HandlePrepareForBattleReady()
{
    ServerSetReadyForBattle(true);
}

void ASkaldPlayerController::HandleRetreatRequested() {
  ServerRequestRetreat();
}

void ASkaldPlayerController::HandleRetreatDestinationSelected(int32 TerritoryID) {
  ServerConfirmRetreatDestination(TerritoryID);
}

void ASkaldPlayerController::ServerHandleAttack_Implementation(int32 FromID,
    int32 ToID,
    int32 ArmySent,
    bool bUseSiege)
{
    if (TurnManager && TurnManager->HasPendingBattlePreparation())
    {
        NotifyActionError(PendingBattleAttackError);
        return;
    }

    FString Error;
    if (!ValidateAttack(FromID, ToID, ArmySent, bUseSiege, &Error))
    {
        NotifyActionError(Error);
        return;
    }

    // ===== original attack logic (all inside the function) =====
    AWorldMap* WorldMap = Cast<AWorldMap>(
        UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
    ATerritory* Source = WorldMap ? WorldMap->GetTerritoryById(FromID) : nullptr;
    ATerritory* Target = WorldMap ? WorldMap->GetTerritoryById(ToID) : nullptr;
    if (!Source || !Target)
    {
        return;
    }

    ASkaldPlayerState* AttackerPS = Source->OwningPlayer;
    ASkaldPlayerState* DefenderPS = Target->OwningPlayer;
    if (AttackerPS && AttackerPS->Campaign.Version == 1 &&
        (!TurnManager->CanAcceptStrategicCommand() || TurnManager->GetActiveController() != this ||
         (!DefenderPS && !Target->Unrest.bNeutral))) {
        NotifyActionError(TEXT("This attack is unavailable while the campaign updates."));
        return;
    }
    TArray<FSkaldWarrior> Marching;
    int32 StayingKit=0;
    if (AttackerPS && AttackerPS->Campaign.Version==1) {
      auto& Book=AttackerPS->Campaign;
      if (Book.bPhysicians) {
        NotifyActionError(TEXT("Resolve Field Physicians in Warbands first."));
        return;
      }
      if (Book.HasCompany(FromID)) {
        std::vector<int> Indices;
        const int32 Paid=SkaldMarch::Select(Book.Warband,FromID,ArmySent,SkaldMarch::ReserveFor(Book.Warband,Source->TerritoryID,Source->ArmyUnits,Source->bIsCapital ? 10 : 1),Indices);
        if (Paid!=ArmySent || Paid<=0) {
          NotifyActionError(TEXT("Select whole survivors in Warbands. Leave 10 points in a capital or 1 elsewhere."));
          return;
        }
        const auto Profiles=UFighterDataLibrary::GetFightersForFaction(this,AttackerPS->Faction);
        for (int32 I : Indices) {
          const auto& Member=Book.Warband[I];
          if (!Profiles.ContainsByPredicate([&](const FFighterDefinition& D) {
            return D.Id==Member.Profile && D.Stats.ArmyCost==Member.Cost && D.Stats.Health==Member.Maximum;
          })) {
            NotifyActionError(TEXT("A locked fighter no longer matches the faction data. End this turn to release the roster."));
            return;
          }
        }
        for (int32 I : Indices) Marching.Add(Book.Warband[I]);
        for (const auto& Row : Book.Warband)
          if (Row.Site==FromID && !Marching.ContainsByPredicate([&](const FSkaldWarrior& M){return M.Identity==Row.Identity;}))
            StayingKit |= Row.Kit;
      }
    }
    const bool Neutral = AttackerPS && AttackerPS->Campaign.Version == 1 && !DefenderPS && Target->Unrest.bNeutral;
    if (Neutral && Target->ArmyUnits > 0) {
      for (auto *Other : TurnManager->GetControllers()) {
        auto *Rival = Other ? Other->GetPlayerState<ASkaldPlayerState>() : nullptr;
        if (Rival && Rival != AttackerPS && !Rival->IsEliminated) { DefenderPS = Rival; break; }
      }
      if (!DefenderPS) { NotifyActionError(TEXT("Waiting for the neutral commander.")); return; }
    }
    const int32 LadderToken = Target->bIsCapital && AttackerPS && AttackerPS->Campaign.Version == 1
        ? Source->Equipment.Read().LadderToken() : INDEX_NONE;
    if (AttackerPS && AttackerPS->Campaign.Version == 1 &&
        SkaldSea::Between(Source,Target) == SkaldSea::Route::Ocean) {
      FSkaldStores Hold;
      SkaldWorks::Stock Load;
      if (LadderToken >= 0) Load.Qty[LadderToken] = 1;
      Hold.Write(Load);
      Hold.Artifacts = Source->Relics.Held & ~StayingKit;
      if (!SkaldSea::Embark(AttackerPS, Source, Target, ArmySent, Hold, false))
        NotifyActionError(TEXT("The fleet needs enough boats and mobile escorts."));
      else {
        AttackerPS->Campaign.CommitMarch(Marching,FromID,0,false);
        AttackerPS->ForceNetUpdate();
        ClientEngineeringMessage(FString::Printf(TEXT("Sailing for %s  /  %d troops  /  D10 next turn"),
          *Target->TerritoryName, ArmySent));
      }
      return;
    }
    if (Neutral && Target->bIsCapital && Target->ArmyUnits == 0) {
      auto OriginStock = Source->Equipment.Read();
      auto TargetStock = Target->Equipment.Read();
      if (!SkaldWorks::LandLadders(OriginStock, TargetStock, LadderToken)) return;
      Source->Equipment.Write(OriginStock);
      Target->Equipment.Write(TargetStock);
    }
    if (AttackerPS && AttackerPS->Campaign.Version == 1 && AttackerPS->Campaign.Turn == 1) {
        AttackerPS->Campaign.AttackTargets.AddUnique(ToID);
        AttackerPS->ForceNetUpdate();
    }

    if (Neutral && Target->ArmyUnits == 0) {
      Source->ArmyUnits -= ArmySent;
      Target->RecordConquest(AttackerPS);
      AttackerPS->Campaign.CommitMarch(Marching,FromID,ToID,true);
      for (const auto& Row : Marching) {
        Target->Relics.Held |= Row.Kit & Source->Relics.Held;
        Source->Relics.Held &= ~Row.Kit;
      }
      AttackerPS->ForceNetUpdate();
      Target->OwningPlayer = AttackerPS;
      Target->ArmyUnits = ArmySent;
      Source->ForceNetUpdate();
      Target->ForceNetUpdate();
      Source->RefreshAppearance();
      Target->RefreshAppearance();
      if (auto *Mode = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) Mode->CheckVictoryConditions();
      return;
    }
    // === TurnManager-driven battle (grid / advanced flow) ===
    if (TurnManager)
    {
    FS_BattlePayload Battle;
    Battle.AttackerPlayerID = ResolveStablePlayerId(AttackerPS);
    Battle.DefenderPlayerID = ResolveStablePlayerId(DefenderPS);
        Battle.FromTerritoryID = FromID;
        Battle.TargetTerritoryID = ToID;
        Battle.AttackerTerritoryName = Source->TerritoryName;
        Battle.DefenderTerritoryName = Target->TerritoryName;
        Battle.ArmyCountSent = ArmySent;
        Battle.IsCapitalAttack = Target->bIsCapital;
        Battle.AssaultLadderToken = LadderToken;

        if (AttackerPS)
        {
            Battle.AttackerFaction = AttackerPS->Faction;
            Battle.AttackerDisplayName =
                ResolvePlayerName(AttackerPS, TEXT("ServerHandleAttack_Attacker"));
            Battle.bAttackerIsAI = AttackerPS->bIsAI;
        }

        if (DefenderPS)
        {
            Battle.DefenderFaction = DefenderPS->Faction;
            if (Neutral) {
                Battle.bNeutralDefence = true;
                Battle.CampaignFaction = DefenderPS->Faction;
                Battle.DefenderFaction = Target->Unrest.NeutralFaction;
            }
            Battle.DefenderDisplayName =
                ResolvePlayerName(DefenderPS, TEXT("ServerHandleAttack_Defender"));
            Battle.bDefenderIsAI = DefenderPS->bIsAI;
        }

        if (USkaldGameInstance* GI = GetGameInstance<USkaldGameInstance>())
        {
            if (!Battle.AttackerFactionEmblem.ToSoftObjectPath().IsValid() &&
                Battle.AttackerFaction != ESkaldFaction::None)
            {
                Battle.AttackerFactionEmblem =
                    GI->GetFactionEmblem(Battle.AttackerFaction);
            }
            if (!Battle.DefenderFactionEmblem.ToSoftObjectPath().IsValid() &&
                Battle.DefenderFaction != ESkaldFaction::None)
            {
                Battle.DefenderFactionEmblem =
                    GI->GetFactionEmblem(Battle.DefenderFaction);
            }
        }

        if (bUseSiege && CachedGameMode && AttackerPS && AttackerPS->Campaign.Version != 1)
        {
            const int32 SiegeID = CachedGameMode->ConsumeSiege(FromID);
            if (SiegeID > 0)
            {
                Battle.AssignedSiegeIDs.Add(SiegeID);
            }
        }

        Battle.DefenderArmyCount = Target ? Target->ArmyUnits : 0;

        if (!CachedGameMode)
        {
            CachedGameMode = GetWorld()->GetAuthGameMode<ASkaldGameMode>();
        }

        if (CachedGameInstance)
        {
            CachedGameInstance->CacheWorldMapSnapshot(GetWorld());
        }
        else if (UWorld* World = GetWorld())
        {
            if (USkaldGameInstance* GI =
                World->GetGameInstance<USkaldGameInstance>())
            {
                GI->CacheWorldMapSnapshot(World);
            }
        }

        // Hand off to turn managerÂ’s battle flow and exit.
        TurnManager->HandleAttackConfirmed(Battle);
        return;
    }

    // === Legacy / fallback auto-resolve battle logic ===
    int32 AttackingForces = ArmySent;
    int32 DefendingForces = Target->ArmyUnits;
    if (bUseSiege && CachedGameMode)
    {
        CachedGameMode->ConsumeSiege(FromID);
    }

    // The attacking army leaves its origin territory
    Source->ArmyUnits -= ArmySent;

    FRandomStream* CombatStream = nullptr;
    if (CachedGameInstance)
    {
        CachedGameInstance->SeedCombatRandomStream(FMath::Rand());
        CombatStream = &CachedGameInstance->CombatRandomStream;
    }
    else
    {
        static FRandomStream FallbackStream;
        FallbackStream.Initialize(FMath::Rand());
        CombatStream = &FallbackStream;
    }

    while (AttackingForces > 0 && DefendingForces > 0)
    {
        const int32 AttackRoll = CombatStream->RandRange(1, 6);
        const int32 DefendRoll = CombatStream->RandRange(1, 6);
        if (AttackRoll > DefendRoll)
        {
            --DefendingForces;
        }
        else
        {
            --AttackingForces;
        }
    }

    if (DefendingForces <= 0)
    {
        Target->OwningPlayer = AttackerPS;
        Target->ArmyUnits = AttackingForces;
    }
    else
    {
        Target->ArmyUnits = DefendingForces;
    }

    Source->RefreshAppearance();
    Target->RefreshAppearance();

    // Refresh only an existing inspection of the changed territory.
    // The overview tracks source and target independently on each client.
}

// ============================================================
// Manual Dice Roll RPC
// ============================================================
void ASkaldPlayerController::ServerSubmitManualAttackRoll_Implementation(AFighterPawn* Attacker, int32 RollValue)
{
    if (!Attacker)
    {
        return;
    }

    if (UGridBattleManager* BM = GetBattleManager())
    {
        // Feed the player's manual roll to the battle manager.
        BM->ApplyManualRollFromPlayer(this, Attacker, RollValue);
    }
}

void ASkaldPlayerController::ServerChooseRefuge_Implementation(int32 Site,int32 Destination) {
  if (EnsureTurnManager(TEXT("ServerChooseRefuge")))
    TurnManager->ChooseRefuge(ResolveStablePlayerId(GetPlayerState<ASkaldPlayerState>()),Site,Destination);
}

void ASkaldPlayerController::ServerSetReadyForBattle_Implementation(bool bReady) {
    if (!EnsureTurnManager(TEXT("ServerSetReadyForBattle"))) {
        return;
    }

    ASkaldPlayerState* PS = GetPlayerState<ASkaldPlayerState>();
    const int32 PlayerID = ResolveStablePlayerId(PS);
    if (PlayerID < 0) {
        UE_LOG(LogSkald, Warning,
            TEXT("ServerSetReadyForBattle called with invalid PlayerID"));
        return;
    }

    TurnManager->NotifyPlayerReadyForBattle(PlayerID, bReady);
}

void ASkaldPlayerController::ServerRequestRetreat_Implementation() {
  if (!EnsureTurnManager(TEXT("ServerRequestRetreat"))) {
    return;
  }

  TurnManager->RequestDefenderRetreat(this);
}

void ASkaldPlayerController::ServerConfirmRetreatDestination_Implementation(
    int32 TerritoryID) {
  if (!EnsureTurnManager(TEXT("ServerConfirmRetreatDestination"))) {
    ClientRetreatFailed(NSLOCTEXT("SkaldHUD", "RetreatManagerUnavailable",
        "Unable to confirm retreat. Please try again."));
    return;
  }

  TurnManager->ConfirmDefenderRetreatDestination(this, TerritoryID);
}

void ASkaldPlayerController::HandleMoveRequested(int32 FromID, int32 ToID,
    int32 Troops) {
    UE_LOG(LogSkald, Log, TEXT("HUD move from %d to %d with %d"), FromID, ToID,
        Troops);

    const auto ResetSelectionForRetry = [this]() {
        if (MainHUD && IsFortificationPhase(MainHUD->CurrentPhase)) {
            MainHUD->ResetMoveSelectionAfterInvalidAttempt();
        }
        };

    if (!IsMyTurn()) {
        NotifyActionError(TEXT("You can only move troops during your turn"));
        ResetSelectionForRetry();
        return;
    }

    const bool bInMovementPhase =
        (TurnManager && IsFortificationPhase(TurnManager->GetCurrentPhase())) ||
        (MainHUD && IsFortificationPhase(MainHUD->CurrentPhase));
    if (!bInMovementPhase) {
        NotifyActionError(TEXT("Troops can only move during the movement phase"));
        ResetSelectionForRetry();
        return;
    }

    AWorldMap* WorldMap = Cast<AWorldMap>(
        UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
    FString Error;
    ATerritory* Source = nullptr;
    ATerritory* Target = nullptr;
    if (!ValidateMoveRequest(WorldMap, FromID, ToID, Troops, Source, Target,
        Error)) {
        NotifyActionError(Error);
        ResetSelectionForRetry();
        return;
    }

    ServerHandleMove(FromID, ToID, Troops);
}


void ASkaldPlayerController::ServerHandleMove_Implementation(int32 FromID,
                                                             int32 ToID,
                                                             int32 Troops) {
  ResolveFortification(FromID, ToID, Troops, FSkaldStores{});
}

void ASkaldPlayerController::ServerFortifyWithEquipment_Implementation(
    int32 FromID, int32 ToID, int32 Troops, const FSkaldStores& Cargo) {
  ResolveFortification(FromID, ToID, Troops, Cargo);
}

void ASkaldPlayerController::ResolveFortification(
    int32 FromID, int32 ToID, int32 Troops, const FSkaldStores& Cargo) {
  FString Error;
  if (!HasAuthority()) return;
  if (!EnsureTurnManager(TEXT("ServerHandleMove"))) {
    Error = TEXT("Unable to resolve turn manager");
    ClientHandleMoveOutcome(false, FromID, ToID, Error);
    return;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  const int32 PlayerID = ResolveStablePlayerId(PS);
  if (PlayerID <= 0) {
    Error = TEXT("Unable to resolve player for movement");
    ClientHandleMoveOutcome(false, FromID, ToID, Error);
    return;
  }

  if (!IsFortificationPhase(TurnManager->GetCurrentPhase())) {
    Error = TEXT("Troops can only move during the movement phase");
    ClientHandleMoveOutcome(false, FromID, ToID, Error);
    return;
  }

  if (!IsMyTurn()) {
    Error = TEXT("You can only move troops during your turn");
    ClientHandleMoveOutcome(false, FromID, ToID, Error);
    return;
  }

  if (!TurnManager->CanPerformMovementAction(PlayerID, &Error)) {
    ClientHandleMoveOutcome(false, FromID, ToID, Error);
    return;
  }

  AWorldMap *WorldMap = Cast<AWorldMap>(
      UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
  ATerritory *Source = nullptr;
  ATerritory *Target = nullptr;
  if (!ValidateMoveRequest(WorldMap, FromID, ToID, Troops, Source, Target,
                           Error)) {
    ClientHandleMoveOutcome(false, FromID, ToID, Error);
    return;
  }

  if (!WorldMap || !WorldMap->FortifyWithEquipment(Source, Target, Troops, Cargo)) {
    Error = Cargo.Counts.IsEmpty() ? TEXT("Unable to move troops right now")
        : TEXT("Check equipment and escorts. Each token needs one mobile point and may move once per turn.");
    ClientHandleMoveOutcome(false, FromID, ToID, Error);
    return;
  }

  TurnManager->RecordMovementAction(PlayerID);
  const int32 RemainingMoves = TurnManager->GetMovementActionsRemaining(PlayerID);
  FString SuccessMessage;
  if (TurnManager->GetCurrentPhase() == ETurnPhase::EndActions) {
    SuccessMessage = SkaldSea::Between(Source,Target) == SkaldSea::Route::Ocean ?
        FString::Printf(TEXT("Fleet underway. D10 next turn. Actions left: %d"), RemainingMoves) :
        FString::Printf(TEXT("Fortified. Actions left: %d"), RemainingMoves);
  } else if (RemainingMoves > 0) {
    SuccessMessage =
        FString::Printf(TEXT("Troops moved. %d movement%s remaining this phase."),
                        RemainingMoves,
                        RemainingMoves == 1 ? TEXT("") : TEXT("s"));
  } else {
    SuccessMessage = TEXT("Troops moved. No movements remaining this phase.");
  }

  ClientHandleMoveOutcome(true, FromID, ToID, SuccessMessage);

  // Territory replication refreshes each viewer's own selection. A remote
  // movement must never replace the host's inspection card.

}

void ASkaldPlayerController::ServerBuildSiege_Implementation(
    int32 TerritoryID, ESiegeWeapon SiegeType) {
  FString Error = TEXT("The match is unavailable.");
  ASkaldGameMode *Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASkaldGameMode>() : nullptr;
  if (!Mode || Mode->BuildSiegeForPlayer(this, TerritoryID, SiegeType, Error) == 0) {
    NotifyActionError(Error);
  }
}

void ASkaldPlayerController::ServerScuttle_Implementation(int32 SiteId, int32 ExpectedTurn, int32 ExpectedBoats) {
  auto *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS || PS->IsEliminated || PS->Campaign.Version != 1 || PS->Campaign.Turn != ExpectedTurn ||
      !TurnManager || TurnManager->GetActiveController() != this || !TurnManager->CanAcceptStrategicCommand() ||
      TurnManager->GetCurrentPhase() != ETurnPhase::EndActions) return;
  auto *Map = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
  auto *Site = Map ? Map->GetTerritoryById(SiteId) : nullptr;
  if (!Site || Site->OwningPlayer != PS || ExpectedBoats <= 0 || SkaldSea::Boats(Site) != ExpectedBoats) return;
  auto Stock = Site->Equipment.Read();
  --Stock.Qty[SkaldWorks::Boat];
  Site->Equipment.Write(Stock);
  Site->ForceNetUpdate();
  ClientEngineeringMessage(FString::Printf(TEXT("Boat scuttled at %s   /   %d remain"), *Site->TerritoryName, ExpectedBoats-1));
}

void ASkaldPlayerController::ServerAutoDeploy_Implementation(int32 ExpectedTurn, bool bSetup) {
  auto *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS || PS->IsEliminated || !TurnManager || TurnManager->GetActiveController() != this ||
      PS->DeployableUnits <= 0 || ExpectedTurn != PS->Campaign.Turn || !IsMyTurn()) return;
  if (bSetup) {
    if (PS->bTabletopSetup && TurnManager->GetCurrentPhase() == ETurnPhase::ArmyPlacement)
      if (auto *Mode = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) Mode->AutoPlace(this);
    return;
  }
  if (PS->bTabletopSetup || PS->Campaign.Version != 1 ||
      TurnManager->GetCurrentPhase() != ETurnPhase::Reinforcement ||
      !TurnManager->CanAcceptStrategicCommand()) return;
  auto *Map = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
  if (!Map) return;
  // Allocate only the reserve. Re-evaluate garrison obligations after each grant.
  while (PS->DeployableUnits > 0) {
    ATerritory *Best = nullptr;
    int32 Grant = 0;
    for (ATerritory *Site : Map->Territories) {
      const int32 Allowed = SkaldCampaign::DeploymentLimit(Map, PS, Site);
      if (Allowed > 0 && (!Best || Site->ArmyUnits < Best->ArmyUnits ||
          (Site->ArmyUnits == Best->ArmyUnits && Site->TerritoryID < Best->TerritoryID))) {
        Best = Site;
        Grant = FMath::Min(Allowed, 5);
      }
    }
    if (!Best || Best->ArmyUnits > MAX_int32 - Grant) break;
    const int32 Before = PS->DeployableUnits;
    ServerDeployUnits_Implementation(Best->TerritoryID, Grant);
    if (PS->DeployableUnits >= Before) break;
    Best->ForceNetUpdate();
  }
  PS->ForceNetUpdate();
}

void ASkaldPlayerController::ServerDeployUnits_Implementation(int32 TerritoryID,
                                                              int32 Amount) {
  if (Amount <= 0) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerDeployUnits called with non-positive amount: %d"),
           Amount);
    NotifyActionError(TEXT("Invalid deploy amount"));
    return;
  }

  if (!TurnManager) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerDeployUnits: TurnManager not available for %s"),
           *GetName());
    NotifyActionError(TEXT("Cannot deploy units right now"));
    return;
  }

  if (!IsMyTurn()) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerDeployUnits: %s attempted to deploy out of turn"),
           *GetName());
    NotifyActionError(TEXT("You may only deploy units during your turn"));
    return;
  }

  const ETurnPhase CurrentPhase = TurnManager->GetCurrentPhase();
  const bool bIsArmyPlacementPhase = CurrentPhase == ETurnPhase::ArmyPlacement;
  const bool bIsReinforcementPhase = CurrentPhase == ETurnPhase::Reinforcement;
  if (!bIsArmyPlacementPhase && !bIsReinforcementPhase) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerDeployUnits: %s attempted to deploy during phase %d"),
           *GetName(), static_cast<int32>(CurrentPhase));
    NotifyActionError(
        TEXT("Units can only be deployed during Army Placement or Reinforcement"));
    return;
  }

  AWorldMap *WorldMap = Cast<AWorldMap>(
      UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
  if (!WorldMap) {
    UE_LOG(LogSkald, Warning, TEXT("ServerDeployUnits: World map not found"));
    NotifyActionError(TEXT("World map not found"));
    return;
  }

  ATerritory *Terr = WorldMap->GetTerritoryById(TerritoryID);
  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!Terr || !PS) {
    UE_LOG(LogSkald, Warning, TEXT("ServerDeployUnits: Invalid territory %d"),
           TerritoryID);
    NotifyActionError(TEXT("Invalid territory selection"));
    return;
  }

  if (!WorldMap->IsOwnedBy(Terr, PS)) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerDeployUnits: Player %d does not own territory %d"),
           PS->GetPlayerId(), TerritoryID);
    NotifyActionError(TEXT("You do not own this territory"));
    return;
  }

  if (PS->bTabletopSetup) {
    auto *Mode = GetWorld()->GetAuthGameMode<ASkaldGameMode>();
    if (!bIsArmyPlacementPhase || !Mode || !Mode->PlaceBatch(this, Terr, Amount))
      NotifyActionError(TEXT("Place up to five remaining points on your turn."));
    return;
  }

  if (!bIsArmyPlacementPhase && !Terr->bIsCapital) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerDeployUnits: Territory %d is not a capital"),
           TerritoryID);
    NotifyActionError(TEXT("Reinforcements can only be placed on owned capitals"));
    return;
  }

  if (PS->DeployableUnits < Amount) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerDeployUnits: Insufficient units. Have %d need %d"),
           PS->DeployableUnits, Amount);
    NotifyActionError(TEXT("Not enough deployable units"));
    return;
  }

  const int32 TerritoryId = Terr->GetTerritoryId();
  if (bIsArmyPlacementPhase) {
    const int32 AlreadyPlaced =
        PS->GetArmyPlacementDeploymentForTerritory(TerritoryId);
    const int32 MaxPerTerritory = Skald::ArmyPlacement::DeployPerTerritoryLimit;
    if (AlreadyPlaced >= MaxPerTerritory) {
      UE_LOG(LogSkald, Warning,
             TEXT("ServerDeployUnits: Territory %d already reached placement limit"),
             TerritoryID);
      NotifyActionError(TEXT("This territory has already received the maximum deployments this phase"));
      return;
    }

    if (AlreadyPlaced + Amount > MaxPerTerritory) {
      UE_LOG(LogSkald, Warning,
             TEXT("ServerDeployUnits: Placement exceeds limit. Territory=%d Current=%d Requested=%d"),
             TerritoryID, AlreadyPlaced, Amount);
      NotifyActionError(TEXT("You may only deploy up to 10 units to a territory during army placement"));
      return;
    }
  }

  if (PS->Campaign.Version == 1 && Amount > SkaldCampaign::DeploymentLimit(WorldMap,PS,Terr)) {
    NotifyActionError(TEXT("Restore understrength capital garrisons before placing extra troops."));
    return;
  }
  Terr->ArmyUnits += Amount;
  Terr->RefreshAppearance();
  Terr->MulticastShowDeploymentFloat(Amount);

  PS->DeployableUnits -= Amount;
  if (PS->Campaign.Version == 1) PS->Campaign.Unplaced = PS->DeployableUnits;

  if (bIsArmyPlacementPhase) {
    PS->AddArmyPlacementDeployment(TerritoryId, Amount);
  }

  if (TurnManager) {
    TurnManager->BroadcastDeployableUnits(PS);
  }
}

void ASkaldPlayerController::HandleOverviewTerritoryPress(ATerritory *Territory) {
  if (MainHUD && MainHUD->HasTroopDialog()) return;
  // The mesh click delegate and controller trace can fire for the same press.
  if (!IsLocalController() || !IsValid(Territory) || LastOverviewPressFrame == GFrameCounter ||
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap) ||
      IsCursorOverInteractableSlateWidget(MainHUD.Get())) {
    return;
  }
  AcceptMapClick(Territory);
}

void ASkaldPlayerController::ServerBattleOrder_Implementation(AFighterPawn* Unit,FGuid Stamp,
    AFighterPawn* First,AFighterPawn* Second,bool Enhance,bool Fury) {
  if (!ControlsClashSide(Unit) || !Unit->IssueOrder(Stamp,First,Second,Enhance,Fury))
    ClientEngineeringMessage(TEXT("Order unavailable. Check the active fighter, target and range."));
}

bool ASkaldPlayerController::ControlsClashSide(AFighterPawn* Unit) {
  if (!HasAuthority() || !IsValid(Unit) || Unit->GetWorld()!=GetWorld()) return false;
  DetermineControlledBattleSide();
  return bControlsAttackerSide!=bControlsDefenderSide && IsFriendlyFighter(Unit);
}

void ASkaldPlayerController::ClientClashOffer_Implementation(AFighterPawn* Source, FGuid Token, const FString& Prompt) {
  if (Prompt.IsEmpty()) {
    if (BattleHUD) BattleHUD->DismissClash(Token);
    return;
  }
#if WITH_DEV_AUTOMATION_TESTS
  FString TestRole;
  if (FParse::Value(FCommandLine::Get(),TEXT("SkaldNetworkMatch="),TestRole)) {
    FString DisconnectAt;
    if (TestRole==TEXT("Client") && FParse::Value(FCommandLine::Get(),TEXT("SkaldNetworkDisconnect="),DisconnectAt) &&
        DisconnectAt==TEXT("clash")) {
      UE_LOG(LogTemp,Display,TEXT("[NetworkMatch] DisconnectRequested Stage=clash"));
      FPlatformMisc::RequestExit(false);
      return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("SkaldTimeoutClash"))) return;
    if (!FParse::Param(FCommandLine::Get(),TEXT("SkaldCaptureClash"))) {
      const bool bAccept = !FParse::Param(FCommandLine::Get(),TEXT("SkaldDeclineClash"));
      ServerClashAnswer(Source,Token,bAccept);
      ServerClashAnswer(Source,Token,!bAccept);
      return;
    }
  }
#endif
  if (!BattleHUD || !BattleHUD->OfferClash(Source,Token,Prompt))
    ServerClashAnswer(Source,Token,false);
}

void ASkaldPlayerController::ServerClashAnswer_Implementation(AFighterPawn* Source, FGuid Token, bool Accept) {
  if (IsValid(Source) && Source->GetWorld()==GetWorld()) Source->AnswerClash(this,Token,Accept);
}

bool ASkaldPlayerController::IsRollOnScreen() const {
  return DiceView && DiceView->IsInViewport() && DiceView->IsVisible();
}

void ASkaldPlayerController::AcceptMapClick(ATerritory* Site) {
  if (!IsLocalController() || !IsValid(Site) || bIsBattleMap ||
      LastOverviewPressFrame==GFrameCounter || (MainHUD && MainHUD->HasTroopDialog())) return;
  LastOverviewPressFrame=GFrameCounter;
  const double Now=FPlatformTime::Seconds();
  if (MainHUD && SkaldPresentation::Center(LastMapSite.Get()==Site,Now-LastMapTime,
      MainHUD->IsPickingRetreatDestination())) {
    LastMapSite.Reset();
    if (auto* CameraPawn=Cast<ASkald_PlayerCharacter>(GetPawn())) CameraPawn->CenterHolding(Site);
    return;
  }
  LastMapTime=Now;
  LastMapSite=Site;
  RequestSelectTerritory(Site);
}

bool ASkaldPlayerController::IsPrintedForeignDeploymentInspection(const ATerritory *Territory) const {
  const auto *Seat = GetPlayerState<ASkaldPlayerState>();
  return IsValid(Territory) && Territory->bPrintedAnchor && Seat && Territory->OwningPlayer != Seat && TurnManager &&
      (TurnManager->GetCurrentPhase() == ETurnPhase::ArmyPlacement || TurnManager->GetCurrentPhase() == ETurnPhase::Reinforcement);
}

void ASkaldPlayerController::RequestSelectTerritory(ATerritory *Territory) {
  if (!IsLocalController()) {
    return;
  }

  if (!HasResolvedLocalPlayerId()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("RequestSelectTerritory ignored for %s because the player has not finished registration."),
           *GetName());
    return;
  }

  // The defender chooses during the attacker's turn. Only an explicit
  // local pick may issue the existing server-validated retreat RPC.
  if (MainHUD && MainHUD->IsPickingRetreatDestination()) {
    if (IsValid(Territory)) {
      MainHUD->OnTerritoryClickedUI(Territory);
    }
    return;
  }

  const FString TerrDesc = IsValid(Territory)
                               ? FString::Printf(TEXT("%s (%d)"),
                                                 *Territory->GetName(),
                                                 Territory->TerritoryID)
                               : FString(TEXT("None"));

  // Printed counters expose public map information even while deployment
  // restricts authoritative selection to friendly holdings.
  const bool bForeignInspection = IsMyTurn() && IsPrintedForeignDeploymentInspection(Territory);
  if (!IsMyTurn() || bForeignInspection) {
    if (bForeignInspection) {
      const auto *Seat = GetPlayerState<ASkaldPlayerState>();
      if (Seat && Seat->GetSelectedTerritory()) ServerSelectTerritory(nullptr);
    }
    if (ATerritory *PreviousVisual = VisualOnlySelectedTerritory.Get()) {
      if (PreviousVisual != Territory) {
        PreviousVisual->SetLocalVisualSelection(false);
      }
    }
    VisualOnlySelectedTerritory = IsValid(Territory) ? Territory : nullptr;
    if (ATerritory *Inspected = VisualOnlySelectedTerritory.Get()) {
      Inspected->SetLocalVisualSelection(true);
      if (MainHUD) {
        MainHUD->InspectOverviewTerritory(Inspected);
      }
    } else if (MainHUD) {
      MainHUD->ClearTerritoryInfo();
    }

    UE_LOG(LogSkald, Verbose,
           TEXT("RequestSelectTerritory applied visual-only inspection of %s for %s"),
           *TerrDesc, *GetName());
    return;
  }

  if (ATerritory *PreviousVisual = VisualOnlySelectedTerritory.Get()) {
    PreviousVisual->SetLocalVisualSelection(false);
    VisualOnlySelectedTerritory.Reset();
    if (!Territory && MainHUD) MainHUD->ClearTerritoryInfo();
  }

  UE_LOG(LogSkald, Log,
         TEXT("RequestSelectTerritory forwarding %s from client controller %s"),
         *TerrDesc, *GetName());

  ServerSelectTerritory(Territory);
}

void ASkaldPlayerController::ServerSelectTerritory_Implementation(
    ATerritory *Territory) {
  const FString TerrDesc = IsValid(Territory)
                               ? FString::Printf(TEXT("%s (%d)"),
                                                 *Territory->GetName(),
                                                 Territory->TerritoryID)
                               : FString(TEXT("None"));

  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    if (GI->bIsInBattleMap && Territory) {
      UE_LOG(LogSkald, Verbose,
             TEXT("ServerSelectTerritory ignoring %s during battle map for %s"),
             *TerrDesc, *GetName());
      return;
    }
  }

  UE_LOG(LogSkald, Log,
         TEXT("ServerSelectTerritory called with %s from controller %s"),
         *TerrDesc, *GetName());
  AWorldMap *WorldMap = Cast<AWorldMap>(
      UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
  if (!WorldMap) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerSelectTerritory: no world map available for %s"),
           *GetName());
    return;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerSelectTerritory failed because PlayerState was missing for %s"),
           *GetName());
    return;
  }

  const int32 SelectingPlayerId = ResolveStablePlayerId(PS);
  if (SelectingPlayerId == INDEX_NONE) {
    UE_LOG(LogSkald, Warning,
           TEXT("ServerSelectTerritory could not resolve a stable player id for %s; ignoring selection."),
           *GetName());
    return;
  }

  const bool bHasWorldEntries = WorldMap->GetTerritoryCount() > 0;
  if (Territory && !bHasWorldEntries) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ServerSelectTerritory received %s before the world map finished registering territories; queuing retry."),
           *TerrDesc);
    PendingTerritorySelectionId = Territory->TerritoryID;
    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().SetTimer(
          PendingTerritorySelectionHandle, this,
          &ASkaldPlayerController::RetryPendingTerritorySelection, 0.05f, true);
    }
    return;
  }

  PendingTerritorySelectionId = INDEX_NONE;
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(PendingTerritorySelectionHandle);
  }

  if (!WorldMap->IsWorldActive() && Territory) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ServerSelectTerritory ignoring %s while world map is inactive for player %s."),
           *TerrDesc, *GetName());
    return;
  }

  if (Territory && !WorldMap->Territories.Contains(Territory)) {
    if (ATerritory *WorldOwned =
            WorldMap->GetTerritoryById(Territory->TerritoryID)) {
      Territory = WorldOwned;
    } else {
      UE_LOG(LogSkald, Warning,
             TEXT("ServerSelectTerritory rejected %s because it is not registered with the active world map for %s"),
             *TerrDesc, *GetName());
      return;
    }
  }

  const ETurnPhase Phase =
      TurnManager ? TurnManager->GetCurrentPhase() : ETurnPhase::Reinforcement;
  const bool bOwnershipRequired = TurnManager &&
      (Phase == ETurnPhase::Reinforcement || Phase == ETurnPhase::ArmyPlacement);
  if (Territory && bOwnershipRequired && Territory->OwningPlayer != PS) {
    const UEnum *TurnPhaseEnum = StaticEnum<ETurnPhase>();
    const FString PhaseName = TurnPhaseEnum
                                  ? TurnPhaseEnum->GetNameStringByValue(
                                        static_cast<int64>(Phase))
                                  : TEXT("UnknownPhase");

    UE_LOG(LogSkald, Warning,
           TEXT("ServerSelectTerritory rejected selection of %s for %s during %s because the player does not own the territory."),
           *TerrDesc, *GetName(),
           *PhaseName);
    NotifyActionError(TEXT("You can only select your own territory during this phase."));
    return;
  }

  if (!Territory) {
    UE_LOG(LogSkald, Log,
           TEXT("ServerSelectTerritory clearing selection for player %s (id %d)"),
           *GetName(), SelectingPlayerId);
    PS->SetSelectedTerritory(nullptr);
    return;
  }

  if (PS->GetSelectedTerritory() == Territory) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ServerSelectTerritory ignoring duplicate selection of %s for player %s (id %d)."),
           *TerrDesc, *GetName(), SelectingPlayerId);
    return;
  }

  PS->SetSelectedTerritory(Territory);
  UE_LOG(LogSkald, Log,
         TEXT("ServerSelectTerritory applied selection of %s for player %s (StableId=%d)"),
         *TerrDesc, *GetName(), SelectingPlayerId);
}

void ASkaldPlayerController::RetryPendingTerritorySelection() {
  if (PendingTerritorySelectionId == INDEX_NONE) {
    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().ClearTimer(PendingTerritorySelectionHandle);
    }
    return;
  }

  AWorldMap *WorldMap = Cast<AWorldMap>(
      UGameplayStatics::GetActorOfClass(GetWorld(), AWorldMap::StaticClass()));
  if (!WorldMap) {
    return;
  }

  if (WorldMap->GetTerritoryCount() == 0) {
    return;
  }

  const int32 QueuedSelection = PendingTerritorySelectionId;
  PendingTerritorySelectionId = INDEX_NONE;
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(PendingTerritorySelectionHandle);
  }

  UE_LOG(LogSkald, Verbose,
         TEXT("Retrying queued territory selection %d now that the world map is ready."),
         QueuedSelection);
  ServerSelectTerritory(WorldMap->GetTerritoryById(QueuedSelection));
}

void ASkaldPlayerController::ServerRequestPendingBattleState_Implementation() {
  USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();
  if (!GI) {
    return;
  }

  const FS_BattlePayload BattlePayload = GI->PendingBattle;
  const FSkaldTravelState TravelState = GI->GetTravelState();

  bool bBattleMapActive = GI->bIsInBattleMap;

  const bool bHasPendingBattleResolution =
      GI->bPendingBattleResolution || GI->PendingBattleResolution.bValid;

  // Late-joining clients may ask for battle state before the GameInstance has
  // been marked as being on a battle map. Guard against this by deriving the
  // battle-map flag from the current level as well so we do not clear their
  // local battle flow (e.g. fighter selection UI) with a false negative.
  // However, when the server has already cleared the battle-map flag after a
  // resolution while still on the battle map, preserve that state so we do not
  // resurrect completed battles for reconnecting clients.
  if (!bBattleMapActive && !bHasPendingBattleResolution) {
    if (UWorld *World = GetWorld()) {
      const FString CurrentLevel =
          UGameplayStatics::GetCurrentLevelName(World, /*bRemovePrefixString=*/true);
      bBattleMapActive = CurrentLevel.Equals(TEXT("BattleMap"), ESearchCase::IgnoreCase);
    }
  }

  ClientApplyPendingBattleState(BattlePayload, TravelState, bBattleMapActive);
}

void ASkaldPlayerController::ClientApplyPendingBattleState_Implementation(
    const FS_BattlePayload &Battle, const FSkaldTravelState &TravelState,
    bool bBattleMapActive) {
  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }

  if (CachedGameInstance) {
    CachedGameInstance->SetTravelState(TravelState);
    CachedGameInstance->PendingBattle = Battle;
    if (CachedGameInstance->PendingBattle.AttackerPlayerID <= 0 &&
        TravelState.AttackerPlayerId > 0) {
      CachedGameInstance->PendingBattle.AttackerPlayerID =
          TravelState.AttackerPlayerId;
    }
    if (CachedGameInstance->PendingBattle.DefenderPlayerID <= 0 &&
        TravelState.DefenderPlayerId > 0) {
      CachedGameInstance->PendingBattle.DefenderPlayerID =
          TravelState.DefenderPlayerId;
    }
    if (CachedGameInstance->PendingBattle.ArmyCountSent <= 0 &&
        TravelState.AttackerArmyBudget > 0) {
      CachedGameInstance->PendingBattle.ArmyCountSent =
          TravelState.AttackerArmyBudget;
    }
    if (CachedGameInstance->PendingBattle.DefenderArmyCount <= 0 &&
        TravelState.DefenderArmyBudget > 0) {
      CachedGameInstance->PendingBattle.DefenderArmyCount =
          TravelState.DefenderArmyBudget;
    }
    CachedGameInstance->SetBattleMapActive(bBattleMapActive);
  }

  // A standalone/listen controller can receive this reply synchronously.
  // Keep the request outstanding through both refreshes: an empty payload
  // must not request itself again before this call has unwound.
  DetectBattleMap();
  InitializeFighterSelectionIfNeeded();
  bPendingBattleStateRequest = false;
}

void ASkaldPlayerController::ClientStartPhysicalDiceRoll_Implementation(
    const FGuid &RollId, int32 PlayerDice, int32 EnemyDice, bool bForInitiative,
    FLinearColor PlayerColor, FLinearColor EnemyColor, const TArray<FTransform> &InitialPoses,
    int32 HitTarget, int32 StrategicRound, const FString &Roller) {
  if (!RollId.IsValid() || HasAuthority()) {
    return;
  }
  if (bForInitiative && !bIsBattleMap) {
    CacheStrategicInitiativeRollId(RollId);
  }

  if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
    EnsureDiceManagerBindings();
    DiceManager->StartRemoteRoll(RollId, PlayerDice, EnemyDice, bForInitiative,
                                PlayerColor, EnemyColor, InitialPoses);
    if (DiceView) DiceView->Describe(RollId, HitTarget, StrategicRound, Roller);
  }
}

void ASkaldPlayerController::ClientUpdatePhysicalDiceRoll_Implementation(
    const FGuid &RollId, const TArray<FTransform> &Poses) {
  if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
    DiceManager->UpdateRemoteRoll(RollId, Poses);
  }
}

void ASkaldPlayerController::ClientFinishPhysicalDiceRoll_Implementation(
    const FGuid &RollId, const TArray<FTransform> &Poses, const TArray<int32> &Results) {
  if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
    DiceManager->FinishRemoteRoll(RollId, Poses, Results);
  }
}

void ASkaldPlayerController::HandleEndAttackRequested(bool bConfirmed) {
  UE_LOG(LogSkald, Log, TEXT("HUD end attack %s"),
         bConfirmed ? TEXT("confirmed") : TEXT("cancelled"));

  if (!bConfirmed) {
    return;
  }

  if (!IsMyTurn()) {
    NotifyActionError(TEXT("You can only end the phase during your turn"));
    return;
  }

  if ((TurnManager && TurnManager->GetCurrentPhase() != ETurnPhase::Attack) ||
      (!TurnManager && MainHUD &&
       MainHUD->CurrentPhase != ETurnPhase::Attack)) {
    NotifyActionError(TEXT("You are not in the attack phase"));
    return;
  }

  EndPhase();
}

void ASkaldPlayerController::HandleEndMovementRequested(bool bConfirmed) {
  UE_LOG(LogSkald, Log, TEXT("HUD end move %s"),
         bConfirmed ? TEXT("confirmed") : TEXT("cancelled"));

  if (!bConfirmed) {
    return;
  }

  if (!IsMyTurn()) {
    NotifyActionError(TEXT("You can only end the phase during your turn"));
    return;
  }

  if ((TurnManager && !IsFortificationPhase(TurnManager->GetCurrentPhase())) ||
      (!TurnManager && MainHUD &&
       !IsFortificationPhase(MainHUD->CurrentPhase))) {
    NotifyActionError(TEXT("You are not in the movement phase"));
    return;
  }

  EndPhase();
}

void ASkaldPlayerController::HandleEngineeringRequested(int32 CapitalID,
                                                        uint8 UpgradeType) {
  ServerRequestCapitalEngineering(CapitalID, UpgradeType);
}

void ASkaldPlayerController::ServerRequestCapitalEngineering_Implementation(
    int32 TerritoryID, uint8 UpgradeType) {
  FString Error = TEXT("The match is unavailable.");
  ASkaldGameMode *Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASkaldGameMode>() : nullptr;
  if (!Mode || !Mode->ApplyCapitalEngineering(this, TerritoryID, UpgradeType, Error)) {
    NotifyActionError(Error);
  }
}

void ASkaldPlayerController::HandleBuildSiegeRequested(int32 TerritoryID,
                                                       ESiegeWeapon SiegeType) {
  ServerBuildSiege(TerritoryID, SiegeType);
}

void ASkaldPlayerController::HandleDigTreasureRequested(int32 TerritoryID) {
  ServerDigTreasure(TerritoryID);
}

void ASkaldPlayerController::ServerDigTreasure_Implementation(int32 TerritoryID) {
  FString Error = TEXT("The match is unavailable.");
  ASkaldGameMode *Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASkaldGameMode>() : nullptr;
  if (!Mode || !Mode->DigTreasureForPlayer(this, TerritoryID, Error)) {
    NotifyActionError(Error);
  }
}

void ASkaldPlayerController::HandleAttackPhase() {
  if (!IsLocalController()) {
    ClientHandlePhaseChanged(ETurnPhase::Attack);
    return;
  }

  HandleAttackPhaseLocal();
}

void ASkaldPlayerController::HandleAttackPhaseLocal() {
  if (const UWorld *W = GetWorld()) {
    if (const auto *GI = W->GetGameInstance<USkaldGameInstance>()) {
      if (GI->bTravelPending) {
        return;
      }
    }
  }

  UE_LOG(LogSkald, Log, TEXT("Attack phase started"));
  if (MainHUD) {
    MainHUD->CancelMoveSelection();
    MainHUD->CancelAttackSelection();
    MainHUD->UpdateInitiativeText(TEXT("Attack Phase"));
  }
}

void ASkaldPlayerController::HandleEngineeringPhase() {
  if (!IsLocalController()) {
    ClientHandlePhaseChanged(ETurnPhase::Engineering);
    return;
  }

  HandleEngineeringPhaseLocal();
}

void ASkaldPlayerController::HandleEngineeringPhaseLocal() {
  if (const UWorld *W = GetWorld()) {
    if (const auto *GI = W->GetGameInstance<USkaldGameInstance>()) {
      if (GI->bTravelPending) {
        return;
      }
    }
  }

  UE_LOG(LogSkald, Log, TEXT("Engineering phase started"));
  if (MainHUD) {
    MainHUD->CancelAttackSelection();
    MainHUD->CancelMoveSelection();
    MainHUD->UpdateInitiativeText(TEXT("Engineering Phase"));
  }
}

void ASkaldPlayerController::HandleTreasurePhase() {
  if (!IsLocalController()) {
    ClientHandlePhaseChanged(ETurnPhase::Treasure);
    return;
  }

  HandleTreasurePhaseLocal();
}

void ASkaldPlayerController::HandleTreasurePhaseLocal() {
  if (const UWorld *W = GetWorld()) {
    if (const auto *GI = W->GetGameInstance<USkaldGameInstance>()) {
      if (GI->bTravelPending) {
        return;
      }
    }
  }

  UE_LOG(LogSkald, Log, TEXT("Treasure phase started"));
  if (MainHUD) {
    MainHUD->CancelAttackSelection();
    MainHUD->CancelMoveSelection();
    MainHUD->UpdateInitiativeText(TEXT("Treasure Phase"));
  }
}

void ASkaldPlayerController::HandleMovementPhase() {
  if (!IsLocalController()) {
    ClientHandlePhaseChanged(ETurnPhase::Movement);
    return;
  }

  HandleMovementPhaseLocal();
}

void ASkaldPlayerController::HandleMovementPhaseLocal() {
  if (const UWorld *W = GetWorld()) {
    if (const auto *GI = W->GetGameInstance<USkaldGameInstance>()) {
      if (GI->bTravelPending) {
        return;
      }
    }
  }

  UE_LOG(LogSkald, Log, TEXT("Movement phase started"));
  if (MainHUD) {
    MainHUD->CancelAttackSelection();
    MainHUD->CancelMoveSelection();
    MainHUD->UpdateInitiativeText(MainHUD->CurrentPhase == ETurnPhase::EndActions
        ? TEXT("End-of-Turn Actions") : TEXT("Movement Phase"));
  }
}

void ASkaldPlayerController::HandleEndTurnPhase() {
  if (!IsLocalController()) {
    ClientHandlePhaseChanged(ETurnPhase::EndTurn);
    return;
  }

  HandleEndTurnPhaseLocal();
}

void ASkaldPlayerController::HandleEndTurnPhaseLocal() {
  if (const UWorld *W = GetWorld()) {
    if (const auto *GI = W->GetGameInstance<USkaldGameInstance>()) {
      if (GI->bTravelPending) {
        return;
      }
    }
  }

  UE_LOG(LogSkald, Log, TEXT("EndTurn phase started"));
  if (MainHUD) {
    MainHUD->CancelAttackSelection();
    MainHUD->CancelMoveSelection();
    MainHUD->ShowEndingTurn();
    MainHUD->UpdateInitiativeText(TEXT("End Turn Phase"));
  }
}

void ASkaldPlayerController::HandleRevoltPhase() {
  if (!IsLocalController()) {
    ClientHandlePhaseChanged(ETurnPhase::Revolt);
    return;
  }

  HandleRevoltPhaseLocal();
}

void ASkaldPlayerController::HandleRevoltPhaseLocal() {
  if (const UWorld *W = GetWorld()) {
    if (const auto *GI = W->GetGameInstance<USkaldGameInstance>()) {
      if (GI->bTravelPending) {
        return;
      }
    }
  }

  UE_LOG(LogSkald, Log, TEXT("Revolt phase started"));
  if (MainHUD) {
    MainHUD->CancelAttackSelection();
    MainHUD->CancelMoveSelection();
    MainHUD->HideEndingTurn();
    MainHUD->UpdateInitiativeText(TEXT("Revolt Phase"));
  }
}

void ASkaldPlayerController::ClientHandlePhaseChanged_Implementation(
    ETurnPhase NewPhase) {
  switch (NewPhase) {
  case ETurnPhase::Attack:
    HandleAttackPhaseLocal();
    break;
  case ETurnPhase::Engineering:
    HandleEngineeringPhaseLocal();
    break;
  case ETurnPhase::Treasure:
    HandleTreasurePhaseLocal();
    break;
  case ETurnPhase::EndActions:
  case ETurnPhase::Movement:
    HandleMovementPhaseLocal();
    break;
  case ETurnPhase::EndTurn:
    HandleEndTurnPhaseLocal();
    break;
  case ETurnPhase::Revolt:
    HandleRevoltPhaseLocal();
    break;
  default:
    break;
  }
}

void ASkaldPlayerController::HandleTerritorySelected(ATerritory *Terr) {
  if (!MainHUD || MainHUD->IsPickingRetreatDestination() || !IsMyTurn()) {
    return;
  }

  if (!Terr) {
    MainHUD->ClearTerritoryInfo();
    if (auto *Inspected = VisualOnlySelectedTerritory.Get(); IsPrintedForeignDeploymentInspection(Inspected))
      MainHUD->InspectOverviewTerritory(Inspected);
    return;
  }

  if (!Terr->IsSelectionVisibleToLocalPlayer()) {
    return;
  }

  MainHUD->InspectOverviewTerritory(Terr);
  MainHUD->OnTerritoryClickedUI(Terr);
}

void ASkaldPlayerController::NotifyActionError_Implementation(
    const FString &Message) {
  const bool bArmyPlacementLimitMessage =
      Message.Contains(TEXT("maximum deployments")) ||
      Message.Contains(TEXT("deploy up to 10"));
  UE_LOG(LogSkald, Warning, TEXT("%s"), *Message);
  if (MainHUD) {
    if (bArmyPlacementLimitMessage) {
      MainHUD->ShowArmyPlacementLimitWarning(FText::FromString(Message));
    } else {
      MainHUD->ShowErrorMessage(Message);
    }
  } else if (GEngine) {
    const float DisplayTime = bArmyPlacementLimitMessage ? 2.f : 4.f;
    GEngine->AddOnScreenDebugMessage(-1, DisplayTime, FColor::Red, Message);
  }
}

void ASkaldPlayerController::ClientCouncilRoll_Implementation(const FString& Heading,const FString& Detail,
    const TArray<int32>& RollPairs,int32 Discovery) {
  if (IsLocalController() && MainHUD) MainHUD->QueueCouncilRoll(Heading,Detail,RollPairs,Discovery);
}

void ASkaldPlayerController::ClientBattlePulse_Implementation(const FString& BattleToken,const FString& Label,int32 Face) {
  const auto* Game=GetGameInstance<USkaldGameInstance>();
  if (!IsLocalController() || !Game || !Game->bIsInBattleMap || BattleToken.IsEmpty() ||
      Game->GetTravelSessionToken()!=BattleToken || !BattleHUD) return;
  BattleHUD->QueueBattlePulse(Label,Face);
}

void ASkaldPlayerController::ClientAttackRecap_Implementation(const FString& BattleToken,
    const FString& TargetName, const FDiceRollResult& Result) {
  const auto* Game = GetGameInstance<USkaldGameInstance>();
  if (!IsLocalController() || HasAuthority() || !Game || !Game->bIsInBattleMap ||
      BattleToken.IsEmpty() || Game->GetTravelSessionToken() != BattleToken || !BattleHUD) return;
  // The remote recap is entirely passive. The authoritative battle manager
  // retains its existing attack completion and per-die gameplay callbacks.
  BattleHUD->PresentAttackRecap(Result, TargetName);
  UE_LOG(LogSkald, Verbose, TEXT("[AttackRecap] Battle=%s Target=%s Dice=%d Hits=%d Critical=%d Damage=%d"),
      *BattleToken, *TargetName, Result.DiceOutcomes.Num(), Result.HitCount, Result.CriticalHitCount, Result.TotalDamage);
}

void ASkaldPlayerController::ClientEngineeringMessage_Implementation(const FString &Message) {
  if (IsLocalController() && MainHUD) MainHUD->ShowStatusMessage(FText::FromString(Message), 4.f);
}

void ASkaldPlayerController::ClientHandleMoveOutcome_Implementation(
    bool bSuccess, int32 /*FromID*/, int32 /*ToID*/, const FString &Message) {
  if (MainHUD) {
    MainHUD->HandleMoveOutcome(bSuccess, Message);
  } else if (GEngine) {
    GEngine->AddOnScreenDebugMessage(-1, 4.f,
                                     bSuccess ? FColor::Green : FColor::Red,
                                     Message);
  }
  if (!bSuccess) {
    UE_LOG(LogSkald, Warning, TEXT("Move request failed: %s"), *Message);
  }
}

bool ASkaldPlayerController::EnsureTurnManager(const TCHAR *Caller) {
  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  if (CachedGameInstance && CachedGameInstance->HasTerminalMatchResult()) {
    return false;
  }
  const ASkaldGameState *State = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
  if (State && State->HasTerminalMatchResult()) {
    return false;
  }
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);
  if (bBattleMapActive) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("%s ignored while battle map flow is active; GridBattleManager owns tactical turns."),
           Caller);
    return false;
  }

  if (TurnManager) {
    return true;
  }

  UE_LOG(LogSkald, Warning,
         TEXT("%s called without a TurnManager. Attempting to reacquire."),
         Caller);

  if (!CachedGameMode) {
    CachedGameMode = GetWorld()->GetAuthGameMode<ASkaldGameMode>();
  }

  if (CachedGameMode) {
    SetTurnManager(CachedGameMode->GetTurnManager());
  }

  if (!TurnManager) {
    if (ATurnManager *WorldManager = FindTurnManagerActor()) {
      SetTurnManager(WorldManager);
    }
  }

  if (!TurnManager) {
    UE_LOG(LogSkald, Warning, TEXT("TurnManager still missing; aborting %s."),
           Caller);
    return false;
  }

  return true;
}

void ASkaldPlayerController::BuildPlayerDataArray(
    TArray<FS_PlayerData> &OutPlayers) const {
  OutPlayers.Reset();
  if (!CachedGameState) {
    return;
  }

  TMap<int32, int32> TerritoryCounts;
  auto AccumulateOwnerId = [&TerritoryCounts](int32 OwnerPlayerId) {
    if (OwnerPlayerId > 0) {
      TerritoryCounts.FindOrAdd(OwnerPlayerId) += 1;
    }
  };
  auto AccumulateOwner =
      [this, &AccumulateOwnerId](const ASkaldPlayerState *OwnerPlayer) {
        AccumulateOwnerId(ResolveStablePlayerId(OwnerPlayer));
      };

  bool bResolvedTerritories = false;
  if (AWorldMap *WorldMap = CachedWorldMap.Get()) {
    for (ATerritory *Territory : WorldMap->Territories) {
      if (Territory && Territory->OwningPlayer) {
        AccumulateOwner(Territory->OwningPlayer);
        bResolvedTerritories = true;
      }
    }
  }

  if (!bResolvedTerritories) {
    if (UWorld *World = GetWorld()) {
      if (AWorldMap *WorldMap =
              Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(
                  World, AWorldMap::StaticClass()))) {
        for (ATerritory *Territory : WorldMap->Territories) {
          if (Territory && Territory->OwningPlayer) {
            AccumulateOwner(Territory->OwningPlayer);
            bResolvedTerritories = true;
          }
        }
      }
    }
  }

  if (!bResolvedTerritories) {
    const USkaldGameInstance *GameInstance = CachedGameInstance;
    if (!GameInstance) {
      GameInstance = GetGameInstance<USkaldGameInstance>();
    }

    if (GameInstance) {
      auto AccumulateFromSnapshots =
          [&AccumulateOwnerId, &bResolvedTerritories](
              const TArray<FS_Territory> &Snapshots) {
            bool bFoundData = false;
            for (const FS_Territory &Snapshot : Snapshots) {
              if (Snapshot.OwnerPlayerID > 0) {
                AccumulateOwnerId(Snapshot.OwnerPlayerID);
                bFoundData = true;
              }
            }
            if (bFoundData) {
              bResolvedTerritories = true;
            }
          };

      AccumulateFromSnapshots(GameInstance->GetPendingTravelSnapshot());
      if (!bResolvedTerritories) {
        AccumulateFromSnapshots(GameInstance->CachedWorldMapTerritories);
      }
      if (!bResolvedTerritories) {
        AccumulateFromSnapshots(GameInstance->GetTravelState().CachedTerritories);
      }
    }
  }

  for (APlayerState *PSBase : CachedGameState->PlayerArray) {
    if (ASkaldPlayerState *PS = Cast<ASkaldPlayerState>(PSBase)) {
      FS_PlayerData Data;
      Data.PlayerID = ResolveStablePlayerId(PS);
      Data.PlayerName = PS->GetResolvedPlayerName(TEXT("BuildPlayerDataArray"));
      Data.IsAI = PS->bIsAI;
      Data.Faction = PS->Faction;
      Data.Resources = PS->Resources;
      Data.IsEliminated = PS->IsEliminated;
      Data.TerritoriesOwned = TerritoryCounts.FindRef(Data.PlayerID);
      OutPlayers.Add(Data);
    }
  }
}

void ASkaldPlayerController::HandlePlayersUpdated() {
  if (CachedGameState && MainHUD) {
    TArray<FS_PlayerData> Players;
    BuildPlayerDataArray(Players);
    MainHUD->RefreshPlayerList(Players);

    if (ASkaldPlayerState *LocalPS = GetPlayerState<ASkaldPlayerState>()) {
      MainHUD->UpdateResources(LocalPS->Resources);
    }
  }

  if (CachedGameInstance && CachedGameState) {
    TArray<ESkaldFaction> ReplicatedFactions;
    ReplicatedFactions.Reserve(CachedGameState->PlayerArray.Num());

    for (APlayerState *PSBase : CachedGameState->PlayerArray) {
      if (ASkaldPlayerState *PS = Cast<ASkaldPlayerState>(PSBase)) {
        if (PS->Faction != ESkaldFaction::None) {
          ReplicatedFactions.AddUnique(PS->Faction);
        }
      }
    }

    ReplicatedFactions.Sort();

    TArray<ESkaldFaction> LocalFactions = CachedGameInstance->TakenFactions;
    LocalFactions.Sort();

    if (ReplicatedFactions != LocalFactions) {
      CachedGameInstance->TakenFactions = MoveTemp(ReplicatedFactions);
      CachedGameInstance->OnFactionsUpdated.Broadcast();
    }
  }

  // Player registration changes can occur while traveling or reconnecting;
  // reevaluate turn ownership and HUD state locally so the newly active
  // controller enables its own UI without depending on host-side prompts.
  if (IsLocalController()) {
    RefreshTurnDataFromState();
    HandleReplicatedTurnOwnership();
  }

  InitializeFighterSelectionIfNeeded();
}

void ASkaldPlayerController::HandleBattleEntriesUpdated() {
  DetermineControlledBattleSide();
  InitializeFighterSelectionIfNeeded();
}

void ASkaldPlayerController::HandleTurnIndexChanged(int32 NewIndex) {
  UE_LOG(LogSkald, Log, TEXT("[TurnState] Controller %s observed turn index %d"),
         *GetName(), NewIndex);
  if (IsLocalController()) {
    InitializeHUDWidget();
  }
  RefreshTurnDataFromState();

  HandleReplicatedTurnOwnership();
}

void ASkaldPlayerController::HandleActivePlayerChanged(
    int32 NewActivePlayerId) {
  const UWorld *World = GetWorld();
  if (!World || World->bIsTearingDown) {
    return;
  }

  UE_LOG(LogSkald, Log,
         TEXT("[TurnState] Controller %s observed active player id %d"),
         *GetName(), NewActivePlayerId);
  if (IsLocalController()) {
    InitializeHUDWidget();
  }
  RefreshTurnDataFromState();

  HandleReplicatedTurnOwnership();
}

void ASkaldPlayerController::HandleReplicatedPhaseChange(
    ETurnPhase NewPhase) {
  UE_LOG(LogSkald, Log,
         TEXT("[TurnState] Controller %s handling replicated phase %s"),
         *GetName(), *UEnum::GetValueAsString(NewPhase));

  if (IsLocalController()) {
    InitializeHUDWidget();
  }

  if (MainHUD) {
    MainHUD->UpdatePhaseBanner(NewPhase);
  }

  // Ensure turn ownership is reevaluated before phase-specific UI toggles run
  // so the active player immediately gains control even if the server-side
  // broadcast was skipped or delayed (e.g., after travel).
  HandleReplicatedTurnOwnership();

  switch (NewPhase) {
  case ETurnPhase::Attack:
    HandleAttackPhaseLocal();
    break;
  case ETurnPhase::Engineering:
    HandleEngineeringPhaseLocal();
    break;
  case ETurnPhase::Treasure:
    HandleTreasurePhaseLocal();
    break;
  case ETurnPhase::EndActions:
  case ETurnPhase::Movement:
    HandleMovementPhaseLocal();
    break;
  case ETurnPhase::EndTurn:
    HandleEndTurnPhaseLocal();
    break;
  case ETurnPhase::Revolt:
    HandleRevoltPhaseLocal();
    break;
  default:
    break;
  }
}

void ASkaldPlayerController::HandleReplicatedBattlePayload() {
  if (!IsLocalController()) {
    return;
  }

  // AI controllers can be considered local on the server but have no attached
  // local player, so they must never attempt to spawn UI widgets.
  if (!CanCreateLocalUIWidget()) {
    RefreshTurnDataFromState();
    return;
  }

  DetectBattleMap();
  if (HasActiveBattleRuntimeContext()) {
    InitializeBattleHUD();
  }
  RefreshFactionCursorFromState();
  RequestBattleStateIfNeeded();
  DetermineControlledBattleSide();
  InitializeFighterSelectionIfNeeded();
  UpdateBattleCameraMode();

  // Battle travel can race with phase/turn updates; refresh from replicated
  // state so the active participant immediately regains control when arriving
  // on the battle map.
  RefreshTurnDataFromState();
  HandleReplicatedTurnOwnership();
  HandleReplicatedTurnStart();
  ReconcileBattleInputState(TEXT("HandleReplicatedBattlePayload"));
}

void ASkaldPlayerController::HandleReplicatedTurnOwnership() {
  if (BattleResultWidget && BattleResultWidget->IsInViewport()) return;
  CacheGameReferences();

  // Turn-ownership UI updates must never run on controllers without an attached
  // local player (notably AI controllers in PIE listen-server sessions).
  if (!Player || !GetLocalPlayer() || IsAIControllerIdentity_PlayerController(this) || !CanCreateLocalUIWidget()) {
    return;
  }

  InitializeHUDWidget();

  const bool bIsMyTurn = IsMyTurn();
  const ETurnPhase Phase = TurnManager ? TurnManager->GetCurrentPhase()
                                       : ETurnPhase::Reinforcement;
  const EBattlePhase BattlePhase =
      CachedGameState ? CachedGameState->BattlePhase : EBattlePhase::None;
  const bool bBattleTravelPending =
      CachedGameInstance && CachedGameInstance->IsTravelPending();
  const USkaldBattleLevelManager* BattleLevelManager =
      CachedGameInstance ? CachedGameInstance->GetBattleLevelManager() : nullptr;
  const bool bStreamedBattleLevelActive =
      BattleLevelManager && (BattleLevelManager->IsBattleLevelActive() ||
                             BattleLevelManager->IsBattleLevelFullyReady());
  const bool bFrozenForBattleTravel =
      CachedGameInstance && CachedGameInstance->bTurnStateFrozenForTravel;
  const bool bPendingBattleTravelContext =
      CachedGameInstance && CachedGameInstance->IsTravelPending() &&
      CachedGameInstance->HasPendingBattleTravelContext();
  const bool bActiveBattleRuntime =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap) ||
      bStreamedBattleLevelActive || (CachedGameInstance && CachedGameInstance->GridBattleManager);
  const bool bInBattleInputFlow =
      bActiveBattleRuntime || bFrozenForBattleTravel ||
      (bPendingBattleTravelContext && bBattleTravelPending) ||
      bBattleHUDReadyToShow || bBattleHUDVisible ||
      (FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) ||
      (BattleHudWidget && BattleHudWidget->IsInViewport());
  const int32 ReportedActiveId =
      CachedGameState ? CachedGameState->ActivePlayerId : INDEX_NONE;

  const bool bTurnOwnershipStateUnchanged =
      LastTurnOwnershipActivePlayerId == ReportedActiveId &&
      LastTurnOwnershipPhase == Phase &&
      LastTurnOwnershipBattlePhase == BattlePhase &&
      bLastTurnOwnershipIsMyTurn == bIsMyTurn &&
      bLastTurnOwnershipBattleTravelPending == bBattleTravelPending;

  LastTurnOwnershipActivePlayerId = ReportedActiveId;
  LastTurnOwnershipPhase = Phase;
  LastTurnOwnershipBattlePhase = BattlePhase;
  bLastTurnOwnershipIsMyTurn = bIsMyTurn;
  bLastTurnOwnershipBattleTravelPending = bBattleTravelPending;

  if (!bTurnOwnershipStateUnchanged) {
    UE_LOG(LogSkald, Log,
           TEXT("[TurnState] Controller %s turn ownership check: Phase=%s ActiveId=%d IsMyTurn=%s LocalTurnActive=%s"),
           *GetName(), *UEnum::GetValueAsString(Phase), ReportedActiveId,
           bIsMyTurn ? TEXT("true") : TEXT("false"),
           bLocalTurnActive ? TEXT("true") : TEXT("false"));
    UE_LOG(LogSkald, Log,
           TEXT("[StartupAudit] TurnOwnership Controller=%s LocalStableId=%d CurrentPSStableId=%d ActiveId=%d Phase=%s BattlePhase=%s"),
           *GetNameSafe(this), GetResolvedLocalPlayerId(),
           GetPlayerState<ASkaldPlayerState>()
               ? GetPlayerState<ASkaldPlayerState>()->GetStablePlayerId()
               : INDEX_NONE,
           ReportedActiveId, *UEnum::GetValueAsString(Phase),
           *UEnum::GetValueAsString(BattlePhase));
  }

  if (MainHUD && !bTurnOwnershipStateUnchanged) {
    MainHUD->SyncPhaseButtons(bIsMyTurn);
  }

  const bool bHudAwaitingStrategicInitiative =
      MainHUD && MainHUD->IsAwaitingStrategicInitiative();
  const bool bNeedsStrategicInitiativeUI =
      bAwaitingStrategicInitiativeRoll || PendingStrategicInitiativeRoll > 0 ||
      bHudAwaitingStrategicInitiative;
  auto ApplyHudCapturePolicy = [this](bool /*bModalUIActive*/) {
    const EMouseCaptureMode DesiredCaptureMode = EMouseCaptureMode::NoCapture;
    if (DefaultMouseCaptureMode != DesiredCaptureMode) {
      DefaultMouseCaptureMode = DesiredCaptureMode;
      UE_LOG(LogSkald, Verbose,
             TEXT("[InputPolicy] %s capture mode -> %s"),
             *GetName(),
             DesiredCaptureMode == EMouseCaptureMode::NoCapture
                 ? TEXT("NoCapture")
                 : TEXT("CaptureDuringMouseDown"));
    }
    if (UGameViewportClient* GameViewport =
            GetWorld() ? GetWorld()->GetGameViewport() : nullptr) {
      GameViewport->SetMouseCaptureMode(DefaultMouseCaptureMode);
    }
  };

  // Strategic initiative can become active while turn ownership is still
  // settling. Force UI-focused input mode whenever that overlay is visible so
  // the first click is consumed by the button action instead of just restoring
  // focus/capture to the PIE viewport.
  if (bNeedsStrategicInitiativeUI && MainHUD && MainHUD->IsInViewport()) {
    ApplyHudCapturePolicy(/*bModalUIActive*/ true);
    UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
        this, MainHUD, EMouseLockMode::DoNotLock,
        /*bHideCursorDuringCapture*/ false);
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
    SetIgnoreMoveInput(false);
    SetIgnoreLookInput(false);
  }

  // Keep fighter-selection interaction stable even if replicated turn/battle
  // flags momentarily lag. Without this guard, turn-ownership refreshes can
  // fall through to the non-active-player branch and force GameOnly input,
  // which hides the cursor on click until focus changes.
  if (FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) {
    if (!bShowMouseCursor || !bEnableClickEvents || !bEnableMouseOverEvents) {
      ApplyHudCapturePolicy(/*bModalUIActive*/ true);
      UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
          this, FighterSelectionWidget, EMouseLockMode::DoNotLock,
          /*bHideCursorDuringCapture*/ false);
    }
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
    return;
  }

  // Battle preparation/selection controls are managed by battle flow. Avoid
  // having overworld turn ownership logic steal input mode or cursor state.
  if (bInBattleInputFlow) {
    const bool bOnBattleMapNow =
        bIsBattleMap ||
        (CachedGameInstance && CachedGameInstance->bIsInBattleMap);

    if (bOnBattleMapNow) {
      ApplyBattleInteractionInputState(
          TEXT("HandleReplicatedTurnOwnershipBattleFlow"));
    } else {
      ApplyHudCapturePolicy(/*bModalUIActive*/ false);
    }

    // Battle interaction (camera pan/rotate + world picks) must stay enabled
    // for both participants while streamed battle state settles. Without this
    // guard, a stale non-active-turn update can leave look/move input ignored
    // after lock-in and make the battle map appear frozen.
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
    SetIgnoreMoveInput(false);
    SetIgnoreLookInput(false);
    if (!bIsMyTurn && bLocalTurnActive) {
      UE_LOG(LogSkald, Verbose,
             TEXT("[TurnState] Controller %s clearing stale local turn while battle flow is active."),
             *GetName());
      bLocalTurnActive = false;
    }
    return;
  }

  if (bIsMyTurn && !IsPrintedForeignDeploymentInspection(VisualOnlySelectedTerritory.Get())) {
    if (ATerritory *PreviousVisual = VisualOnlySelectedTerritory.Get()) {
      PreviousVisual->SetLocalVisualSelection(false);
      VisualOnlySelectedTerritory.Reset();
      if (MainHUD) {
        MainHUD->ClearTerritoryInfo();
      }
    }
  }

  if (bIsMyTurn && !bLocalTurnActive) {
    UE_LOG(LogSkald, Log,
           TEXT("[TurnState] Controller %s starting local turn from replicated state."),
           *GetName());
    ExecuteLocalTurnStart();
  }

  if (!bIsMyTurn) {
    bLocalTurnActive = false;

    bool bNeedsBattlePrepUI = bPendingReadyPrompt;
    if (!bNeedsBattlePrepUI && FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) {
      bNeedsBattlePrepUI = true;
    }

    if (!bNeedsBattlePrepUI && CachedGameInstance) {
      const FS_BattlePayload PendingBattle = CachedGameState
                                                 ? CachedGameState->GetActiveBattlePayload()
                                                 : CachedGameInstance->PendingBattle;
      if (PendingBattle.AttackerPlayerID > 0 && PendingBattle.DefenderPlayerID > 0) {
        if (ASkaldPlayerState* LocalPS = GetPlayerState<ASkaldPlayerState>()) {
          const int32 LocalPlayerId = ResolveStablePlayerId(LocalPS);
          bNeedsBattlePrepUI =
              (PendingBattle.AttackerPlayerID == LocalPlayerId ||
               PendingBattle.DefenderPlayerID == LocalPlayerId) &&
              !LocalPS->bArmyLockedIn;
        }
      }
    }

    if (!bNeedsBattlePrepUI && CachedGameInstance) {
      const bool bOnBattleMapNow = bIsBattleMap || CachedGameInstance->bIsInBattleMap;
      const bool bHasBattleHudContext = bBattleHUDVisible || bBattleHUDReadyToShow;
      if (bOnBattleMapNow && bHasBattleHudContext) {
        bNeedsBattlePrepUI = true;
      }
    }

    if (bNeedsBattlePrepUI || bNeedsStrategicInitiativeUI) {
      // Keep focus anchored to the active UI surface when strategic initiative
      // is awaiting input. Passing nullptr can leave focus on the viewport and
      // make clicks appear to register (SFX) without driving widget actions
      // until OS focus is toggled (e.g. Win key).
      UWidget* InputFocusWidget = nullptr;
      if (bNeedsStrategicInitiativeUI && MainHUD && MainHUD->IsInViewport()) {
        InputFocusWidget = MainHUD;
      } else if (FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) {
        InputFocusWidget = FighterSelectionWidget;
      } else if (BattleHUD && BattleHUD->IsInViewport()) {
        InputFocusWidget = BattleHUD;
      }
      UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
          this, InputFocusWidget, EMouseLockMode::DoNotLock,
          /*bHideCursorDuringCapture*/ false);
      ApplyHudCapturePolicy(/*bModalUIActive*/ true);
      bShowMouseCursor = true;
      bEnableClickEvents = true;
      bEnableMouseOverEvents = true;
      // Battle prep UI (fighter lock-in, streamed battle travel, etc.) still
      // needs world interaction for camera movement and grid picks. If input
      // was previously suppressed by a UI-only flow, explicitly re-enable it
      // here so replicated turn ownership updates cannot strand the local
      // player in a non-interactive state.
      SetIgnoreMoveInput(false);
      SetIgnoreLookInput(false);
    } else if (MainHUD && MainHUD->IsInViewport() && MainHUD->IsVisible() &&
               !bIsBattleMap && !(CachedGameInstance && CachedGameInstance->bIsInBattleMap)) {
      // Keep navigation and inspection available. Phase actions remain disabled.
      if (!bShowMouseCursor || !bEnableClickEvents || !bEnableMouseOverEvents) {
        ShowMainHUD();
      }
    } else {
      ApplyHudCapturePolicy(/*bModalUIActive*/ false);
      // Ensure non-active players fully release world input and phase buttons
      // instead of inheriting the host's UI state.
      if (bShowMouseCursor || bEnableClickEvents || bEnableMouseOverEvents) {
        UWidgetBlueprintLibrary::SetInputMode_GameOnly(this);
      }
      bShowMouseCursor = false;
      bEnableClickEvents = false;
      bEnableMouseOverEvents = false;
    }

    if (MainHUD) {
      MainHUD->SyncPhaseButtons(false);
    }
  }
}

void ASkaldPlayerController::HandleReplicatedTurnStart()
{
  if (!IsLocalController())
  {
    return;
  }

  InitializeHUDWidget();

  const ASkaldGameState* GS = CachedGameState;
  if (!GS)
  {
    GS = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
  }

  if (!GS || GS->ActivePlayerId == INDEX_NONE)
  {
    LastAnnouncedActivePlayerId = INDEX_NONE;
    return;
  }

  if (LastAnnouncedActivePlayerId == GS->ActivePlayerId)
  {
    return;
  }

  const ASkaldPlayerState* ActivePS = GS->GetPlayerByStableId(GS->ActivePlayerId);
  if (!ActivePS)
  {
    return;
  }

  const FString PlayerName = ActivePS->GetResolvedPlayerName(TEXT("HandleReplicatedTurnStart"));
  const bool bIsMyTurn = IsMyTurn();
  ShowTurnAnnouncementLocal(PlayerName, bIsMyTurn);
  LastAnnouncedActivePlayerId = GS->ActivePlayerId;

  // Clear any lingering initiative overlays or dice holds now that the owning
  // client is starting a replicated turn, ensuring UI setup does not depend on
  // host-driven calls.
  if (MainHUD)
  {
    MainHUD->SetAwaitingStrategicInitiative(false);
  }

  if (USkaldDiceManager* DiceManager = ResolveDiceManager())
  {
    DiceManager->SetHoldInitiativeDice(false);
  }
}

void ASkaldPlayerController::RefreshTurnDataFromState() {
  if (!MainHUD || !CachedGameState) {
    return;
  }

  int32 CurrentStableId = -1;
  if (CachedGameState->ActivePlayerId != INDEX_NONE) {
    if (ASkaldPlayerState *ActivePS = CachedGameState->GetPlayerByStableId(
            CachedGameState->ActivePlayerId)) {
      CurrentStableId = ActivePS->GetStablePlayerId();
    }
  } else if (ASkaldPlayerState *CurrentPS = CachedGameState->GetCurrentPlayer()) {
    CurrentStableId = CurrentPS->GetStablePlayerId();
  }

  const int32 TurnNumber = CachedGameState->OverviewTurnNumber;
  MainHUD->UpdateTurnBanner(CurrentStableId, TurnNumber);
  MainHUD->SyncPhaseButtons(CurrentStableId == MainHUD->LocalPlayerID);

  if (TurnManager) {
    MainHUD->UpdatePhaseBanner(TurnManager->GetCurrentPhase());
  }
}

void ASkaldPlayerController::HandleFactionsUpdated() {
  if (!MainHUD || !CachedGameState) {
    return;
  }

  TArray<FS_PlayerData> Players;
  BuildPlayerDataArray(Players);
  MainHUD->RefreshPlayerList(Players);

  if (ASkaldPlayerState *LocalPS = GetPlayerState<ASkaldPlayerState>()) {
    MainHUD->UpdateResources(LocalPS->Resources);
  }
}

void ASkaldPlayerController::HandleBattleMapStateChanged(bool /*bInBattleMap*/) {
  DetectBattleMap();
  if (HasActiveBattleRuntimeContext()) {
    InitializeBattleHUD();
  } else if (!bAwaitingBattleResultCloseAck) {
    ShowOverworldHUD();
  }
  InitializeFighterSelectionIfNeeded();
  RefreshFactionCursorFromState();
  RequestBattleStateIfNeeded();
  DetermineControlledBattleSide();
  UpdateBattleCameraMode();

  // Re-evaluate turn/phase ownership when swapping maps so clients re-enable
  // their own HUD and controls without waiting for host-driven prompts.
  RefreshTurnDataFromState();
  HandleReplicatedTurnOwnership();
  HandleReplicatedTurnStart();

  // Ensure battle-map travel reconstructs any replicated payload data so the
  // local player regains fighter selection, HUD, and camera context even if
  // the original travel RPC was missed.
  HandleReplicatedBattlePayload();
  ReconcileBattleInputState(TEXT("HandleBattleMapStateChanged"));
}

void ASkaldPlayerController::HandleWorldStateChanged() {
  if (!bAwaitingBattleResultCloseAck) {
    ClearBattleResultWidget();
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  const bool bShouldShowOverworldHUD =
      !bIsBattleMap || (CachedGameInstance && !CachedGameInstance->bIsInBattleMap);
  if (bShouldShowOverworldHUD) {
    ShowOverworldHUD();
  }

  if (!MainHUD) {
    return;
  }

  ShowMainHUD();

  // Replicated phase changes and turn owner swaps can arrive while we are
  // rebuilding the HUD after travel. Refresh here so clients evaluate turn
  // ownership locally instead of depending on host-driven button toggles.
  RefreshTurnDataFromState();
  HandleReplicatedTurnOwnership();
  HandleReplicatedTurnStart();

  if (bPendingOverworldBattleResults) PresentCachedReport();

  // Update territory info for the currently selected territory if available.
  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
      PS && !MainHUD->IsPickingRetreatDestination()) {
    if (ATerritory *Terr = IsMyTurn() && !IsPrintedForeignDeploymentInspection(VisualOnlySelectedTerritory.Get()) ? PS->SelectedTerritory.Get() : VisualOnlySelectedTerritory.Get()) {
      MainHUD->InspectOverviewTerritory(Terr);
    }
  }

  // Refresh player list from the game state.
  if (CachedGameState) {
    TArray<FS_PlayerData> Players;
    BuildPlayerDataArray(Players);
    MainHUD->RefreshPlayerList(Players);
  }

  // Update deploy/phase banners.
  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
    MainHUD->UpdateDeployableUnits(PS->DeployableUnits);
    MainHUD->UpdateResources(PS->Resources);
  }
  if (TurnManager) {
    MainHUD->UpdatePhaseBanner(TurnManager->GetCurrentPhase());
  }

  RefreshTurnDataFromState();
}

void ASkaldPlayerController::HandlePlayerLockedIn() { HandleFactionLockedIn(); }

void ASkaldPlayerController::HandleFactionLockedIn() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(LobbyAutoInitHandle);
  }

  if (bHasInitialized) {
    UE_LOG(LogTemp, Verbose, TEXT("[SP_AUDIT] HandleFactionLockedIn ignored; already initialized for %s"), *GetName());
    return;
  }
  bHasInitialized = true;
  UE_LOG(LogTemp, Log, TEXT("[SP_AUDIT] HandleFactionLockedIn completed for %s"), *GetName());

  if (ChoosePlayerWidget) {
    ChoosePlayerWidget->OnPlayerLockedIn.RemoveDynamic(
        this, &ASkaldPlayerController::HandleFactionLockedIn);
    ChoosePlayerWidget->RemoveFromParent();
    ChoosePlayerWidget = nullptr;
  }

  if (MainHUD) {
    ShowMainHUD();
    if (CachedGameState) {
      TArray<FS_PlayerData> Players;
      BuildPlayerDataArray(Players);
      MainHUD->RefreshPlayerList(Players);
    }
    if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>()) {
      MainHUD->LocalPlayerID = ResolveStablePlayerId(PS);
      MainHUD->UpdateDeployableUnits(PS->DeployableUnits);
      MainHUD->UpdateResources(PS->Resources);
      MainHUD->SyncPhaseButtons(MainHUD->CurrentPlayerID ==
                                      MainHUD->LocalPlayerID);
    }
    if (TurnManager) {
      MainHUD->UpdatePhaseBanner(TurnManager->GetCurrentPhase());
    }
  }

  bShowMouseCursor = true;
  bEnableClickEvents = true;
  bEnableMouseOverEvents = true;
  // Never permanently capture in overview; that can trap focus/clicks in PIE
  // and block interaction with initiative UI and even the editor window.
  DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;
  if (UGameViewportClient* GameViewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr) {
    GameViewport->SetMouseCaptureMode(DefaultMouseCaptureMode);
  }
  SetIgnoreMoveInput(false);
  SetIgnoreLookInput(false);
  RefreshFactionCursorFromState();
  TryBindWorldMap();

  // Refresh the HUD after any AI opponents have been spawned by the game
  // mode's PopulateAIPlayers call. This ensures the local player sees the
  // full roster once lock-in is complete.
  if (CachedGameState) {
    FTimerDelegate RefreshDelegate = FTimerDelegate::CreateUObject(
        this, &ASkaldPlayerController::HandlePlayersUpdated);
    GetWorldTimerManager().SetTimerForNextTick(RefreshDelegate);
  }
}

void ASkaldPlayerController::ReleaseOpeningCamera() {
  if (auto* Temporary = OpeningCamera.Get()) {
    if (GetViewTarget() == Temporary) {
      AActor* Restore = GetPawn();
      if (!Restore) Restore = PreviousOpeningView.Get();
      SetViewTarget(Restore ? Restore : this);
    }
    Temporary->Destroy();
  }
  OpeningCamera.Reset();
  PreviousOpeningView.Reset();
}

// Local visibility only. Opt in individual foreground actors, never whole
// landscape components. Physics, terrain sampling and weapon traces stay intact.
void ASkaldPlayerController::UpdateMarchCutaway(AFighterPawn* Focus) {
  // Keep ownership local. HiddenActors may also contain actors hidden by other systems.
  TArray<AActor*,TInlineAllocator<4>> Occluders;
  if (IsValid(Focus) && Focus->IsAlive() && PlayerCameraManager && GetWorld()) {
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SkaldMarchCutaway),false,Focus);
    const FVector Eye=PlayerCameraManager->GetCameraLocation();
    const FVector Aim=Focus->GetActorLocation()+FVector(0,0,35);
    for (int32 Layer=0;Layer<4;++Layer) {
      FHitResult Hit;
      if (!GetWorld()->LineTraceSingleByChannel(Hit,Eye,Aim,ECC_Visibility,Params)) break;
      AActor* Blocker=Hit.GetActor();
      if (!IsValid(Blocker) || !Blocker->ActorHasTag(TEXT("SkaldCutaway")) ||
          Blocker->IsA<AFighterPawn>() || Blocker->IsA<AGridOverlayActor>()) break;
      Occluders.Add(Blocker);
      Params.AddIgnoredActor(Blocker);
    }
  }
  for (int32 I=MarchCutaways.Num()-1;I>=0;--I) {
    AActor* Previous=MarchCutaways[I].Get();
    if (Previous && Occluders.Contains(Previous)) continue;
    if (Previous) HiddenActors.RemoveSingle(Previous);
    MarchCutaways.RemoveAtSwap(I);
  }
  for (AActor* Blocker:Occluders) {
    if (!HiddenActors.Contains(Blocker)) {
      HiddenActors.Add(Blocker);
      MarchCutaways.AddUnique(TWeakObjectPtr<AActor>(Blocker));
    }
  }
}

void ASkaldPlayerController::ResetBattleOpening() {
  UpdateMarchCutaway(nullptr);
  ReleaseOpeningCamera();
  OpeningPawn.Reset();
  OpeningSession.Reset();
  bOpeningRequested = bOpeningVerified = bOpeningProvisional = false;
  OpeningProbe = 0.f;
  OpeningStable = 0.f;
  OpeningAttempts = 0;
  OpeningAge = 0.f;
}

void ASkaldPlayerController::TickBattleOpening(float Seconds) {
  if (!PlayerCameraManager || !GetWorld()) return;
  const FString Token = CachedGameInstance ? CachedGameInstance->GetTravelSessionToken() : FString();
  auto* Rig = Cast<ASkald_PlayerCharacter>(GetPawn());
  if (!Rig) Rig = Cast<ASkald_PlayerCharacter>(GetViewTarget());
  if (OpeningSession != Token || OpeningPawn.Get() != Rig || OpeningPawn.IsStale()) {
    ResetBattleOpening();
    OpeningSession = Token;
    OpeningPawn = Rig;
  }
  const bool Manual = Rig && Rig->HasManualBattleView();
  if (Rig && (bOpeningVerified || Manual)) return;
  if (Rig && Rig->IsBattleCameraActive() && GetViewTarget() != Rig) SetViewTarget(Rig);
  if (!Rig && OpeningCamera.IsValid() && GetViewTarget() != OpeningCamera.Get())
    SetViewTarget(OpeningCamera.Get());
  if (bOpeningVerified) return;

  OpeningAge += Seconds;
  int32 W = 0, H = 0;
  GetViewportSize(W,H);
  // Fighters may arrive before the guest's streamed terrain. Do not spend
  // the three framing attempts on a projected pivot in an unloaded level.
  if (SkaldWar::Enabled() && GetNetMode()==NM_Client) {
    if (OpeningAge<OpeningProbe && !bOpeningRequested) return;
    auto* Surface=FindGridOverlay();
    const auto* SurfaceOwner=Surface ? Surface->GetOwner() : nullptr;
    if (!SurfaceOwner || !SurfaceOwner->GetLevel() || !SurfaceOwner->GetLevel()->bIsVisible ||
        !Surface->HasInitializedGrid() || (SurfaceOwner->IsA<AGridOverlayActor>() &&
        !Surface->HasHostSurface() && OpeningAge<4.f)) {
      OpeningProbe=OpeningAge+.12f;
      OpeningStable=0.f;
      return;
    }
  }
  const bool Ready = W > 0 && H > 0 && (!Rig || Rig->IsBattleCameraActive());
  FVector2D Screen = FVector2D::ZeroVector;
  const FRotator POV = PlayerCameraManager->GetCameraRotation();
  const bool Visible = bOpeningRequested && !bOpeningProvisional &&
      ProjectWorldLocationToScreen(OpeningPivot, Screen) &&
      SkaldOpening::Visible(Screen.X, Screen.Y, W, H, -POV.Vector().Z);
  OpeningStable = Visible ? OpeningStable + Seconds : 0.f;
  const auto Next = SkaldOpening::Decide(Ready, Manual, bOpeningVerified, bOpeningRequested, Visible, OpeningAge);
  if (Next == SkaldOpening::Action::Verify) {
    // Require a settled view rather than a single frame passing through the board.
    if (OpeningStable < .35f) return;
    bOpeningVerified = true;
    UE_LOG(LogSkald, Log, TEXT("[BattleOpening] verified session=%s pawn=%s view=%s pivot=%s camera=%s rot=%s screen=%s"),
        *Token, *GetNameSafe(Rig), *GetNameSafe(GetViewTarget()), *OpeningPivot.ToString(),
        *PlayerCameraManager->GetCameraLocation().ToString(), *POV.ToString(), *Screen.ToString());
    return;
  }
  if (Next != SkaldOpening::Action::Frame) return;
  if (OpeningAge < OpeningProbe) return;
  OpeningProbe = OpeningAge + .12f;
  if (OpeningAttempts >= 3) {
    if (OpeningAttempts == 3) {
      ++OpeningAttempts;
      UE_LOG(LogSkald, Warning, TEXT("[BattleOpening] unresolved session=%s pawn=%s view=%s pivot=%s camera=%s rot=%s"),
          *Token, *GetNameSafe(Rig), *GetNameSafe(GetViewTarget()), *OpeningPivot.ToString(),
          *PlayerCameraManager->GetCameraLocation().ToString(), *POV.ToString());
    }
    return;
  }
  auto* Grid = FindGridOverlay();
  const bool HasGrid = Grid && Skald::GridOverlay::IsComponentFromVisibleLevel(Grid) &&
      Grid->GetWidth() > 0 && Grid->GetLength() > 0 && Grid->GetCellSize() > 0;
  FBox Bounds(ForceInit);
  int32 Count = 0;
  AActor* Lock = Rig ? Rig->GetCurrentBattleCameraLockTarget() : nullptr;
  bool Locked = false;
  for (TActorIterator<AFighterPawn> It(GetWorld()); It; ++It) {
    const FVector Pos = It->GetActorLocation();
    if (It->IsActorBeingDestroyed() || It->IsHidden() || !It->IsAlive() || Pos.ContainsNaN()) continue;
    // Streamed clients may receive the fighter transforms before grid initialization.
    if (HasGrid) {
      if (!Grid->IsCellInBounds(Grid->WorldToGrid(Pos))) continue;
    } else if (Pos.IsNearlyZero()) continue;
    if (*It == Lock) { Locked = true; OpeningPivot = Pos; }
    Bounds += Pos;
    ++Count;
  }
  // A grid can stream before the replicated units. Provide a provisional view,
  // but wait for deployment before certifying it.
  if (!Count && (!HasGrid || bOpeningRequested)) return;
  if (!Locked) OpeningPivot = Count ? Bounds.GetCenter() :
      Grid->GridToWorld(FIntPoint(Grid->GetWidth()/2, Grid->GetLength()/2));
  if (OpeningPivot.ContainsNaN()) return;
  const float Distance = Locked ? 850.f : Count ?
      FMath::Clamp(float(Bounds.GetExtent().Size()) * 2.8f + 650.f, 1100.f,
                   SkaldWar::Enabled() ? 3800.f : 3200.f) : 2200.f;
  if (Rig) {
    Rig->FrameBattleOpening(OpeningPivot, Distance);
  } else {
    // A listen client can receive the tactical HUD before possession.
    if (!OpeningCamera.IsValid()) {
      FActorSpawnParameters Params;
      Params.ObjectFlags |= RF_Transient;
      Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
      OpeningCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
      if (!OpeningCamera.IsValid()) return;
      PreviousOpeningView = GetViewTarget();
      OpeningCamera->GetCameraComponent()->bConstrainAspectRatio = false;
    }
    const FRotator Tilt(-65.f,0.f,0.f);
    OpeningCamera->SetActorLocationAndRotation(OpeningPivot - Tilt.Vector()*Distance, Tilt);
    SetViewTarget(OpeningCamera.Get());
  }
  OpeningAge = OpeningProbe = OpeningStable = 0.f;
  bOpeningRequested = true;
  bOpeningProvisional = Count == 0;
  ++OpeningAttempts;
  UE_LOG(LogSkald, Log, TEXT("[BattleOpening] request=%d session=%s pawn=%s view=%s fighters=%d pivot=%s"),
      OpeningAttempts, *Token, *GetNameSafe(Rig), *GetNameSafe(GetViewTarget()), Count, *OpeningPivot.ToString());
}

void ASkaldPlayerController::UpdateBattleCameraMode() {
  if (!IsLocalController()) {
    return;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  if (!CachedGameState && GetWorld()) {
    CachedGameState = GetWorld()->GetGameState<ASkaldGameState>();
  }

  ASkald_PlayerCharacter *CameraPawn = Cast<ASkald_PlayerCharacter>(GetPawn());
  if (!CameraPawn) {
    CameraPawn = Cast<ASkald_PlayerCharacter>(GetViewTarget());
  }
  if (!CameraPawn) {
    return;
  }

  const bool bPendingBattleTravelContext =
      CachedGameInstance && CachedGameInstance->IsTravelPending() &&
      CachedGameInstance->HasPendingBattleTravelContext();
  USkaldBattleLevelManager* BattleLevelManager =
      CachedGameInstance ? CachedGameInstance->GetBattleLevelManager() : nullptr;
  const bool bStreamedBattleLevelActive =
      BattleLevelManager && (BattleLevelManager->IsBattleLevelActive() ||
                             BattleLevelManager->IsBattleLevelFullyReady());
  const bool bStreamedBattleLevelReady =
      BattleLevelManager && BattleLevelManager->IsBattleLevelFullyReady();
  const bool bBattleCameraContext =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap) ||
      bStreamedBattleLevelActive || bPendingBattleTravelContext ||
      (CachedGameInstance && CachedGameInstance->GridBattleManager) ||
      bBattleHUDReadyToShow || bBattleHUDVisible ||
      (FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) ||
      (BattleHudWidget && BattleHudWidget->IsInViewport());

  if (bStreamedBattleLevelReady) {
    bIsBattleMap = true;
    if (CachedGameInstance && !CachedGameInstance->bIsInBattleMap) {
      CachedGameInstance->SetBattleMapActive(true);
    }
  }

  // Keep battle camera availability tied to battle context only. Do not gate it
  // on replicated phase ordering or fighter selection state; those systems can
  // lag behind streaming and make the camera appear frozen even though the
  // player has already entered battle flow.
  CameraPawn->SetBattleCameraActive(bBattleCameraContext);

  if (bBattleCameraContext && GetViewTarget() != CameraPawn) {
    SetViewTarget(CameraPawn);
  }

  if (!bBattleCameraContext) {
    CameraPawn->ClearCameraFocus();
    ResetBattleOpening();
    return;
  }

}

bool ASkaldPlayerController::ApplyBattleInteractionInputState(
    const TCHAR* Context) {
  if (!IsLocalController() || !CanCreateLocalUIWidget()) {
    return false;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }

  DetectBattleMap();
  if (!CachedGameState && GetWorld()) {
    CachedGameState = GetWorld()->GetGameState<ASkaldGameState>();
  }

  const USkaldBattleLevelManager* BattleLevelManager =
      CachedGameInstance ? CachedGameInstance->GetBattleLevelManager() : nullptr;
  const bool bStreamedBattleMapActive =
      BattleLevelManager && (BattleLevelManager->IsBattleLevelActive() ||
                             BattleLevelManager->IsBattleLevelFullyReady());
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap) ||
      bStreamedBattleMapActive;
  const bool bFrozenForBattleTravel =
      CachedGameInstance && CachedGameInstance->bTurnStateFrozenForTravel;
  const bool bPendingBattleTravelContext =
      CachedGameInstance && CachedGameInstance->IsTravelPending() &&
      CachedGameInstance->HasPendingBattleTravelContext();
  const bool bActiveBattleRuntime =
      bBattleMapActive || (CachedGameInstance && CachedGameInstance->GridBattleManager);
  const bool bBattleInputContext =
      bActiveBattleRuntime || bFrozenForBattleTravel ||
      (bPendingBattleTravelContext && bBattleMapActive) ||
      bBattleHUDReadyToShow || bBattleHUDVisible ||
      (FighterSelectionWidget && FighterSelectionWidget->IsInViewport()) ||
      (BattleHudWidget && BattleHudWidget->IsInViewport());
  if (!bBattleInputContext) {
    return false;
  }

  UpdateBattleCameraMode();

  const ASkald_PlayerCharacter* CameraPawn =
      Cast<ASkald_PlayerCharacter>(GetPawn());
  const bool bCameraReady =
      CameraPawn && CameraPawn->IsBattleCameraActive();

  auto IsVisibleInViewport = [](const UUserWidget* Widget) {
    return Widget && Widget->IsInViewport() &&
           Widget->GetVisibility() != ESlateVisibility::Collapsed &&
           Widget->GetVisibility() != ESlateVisibility::Hidden;
  };

  UUserWidget* ModalFocusWidget = nullptr;
  const TCHAR* ModalReason = TEXT("None");
  if (IsVisibleInViewport(FighterSelectionWidget)) {
    ModalFocusWidget = FighterSelectionWidget;
    ModalReason = TEXT("FighterSelection");
  } else if (IsVisibleInViewport(InGameMenuWidget)) {
    ModalFocusWidget = InGameMenuWidget;
    ModalReason = TEXT("InGameMenu");
  } else if (IsVisibleInViewport(BattleResultWidget)) {
    ModalFocusWidget = BattleResultWidget;
    ModalReason = TEXT("BattleResult");
  } else if (IsVisibleInViewport(MainHUD) &&
             (MainHUD->IsAwaitingStrategicInitiative() ||
              MainHUD->HasActivePrepareForBattlePrompt())) {
    ModalFocusWidget = MainHUD;
    ModalReason = MainHUD->HasActivePrepareForBattlePrompt()
                      ? TEXT("PrepareForBattle")
                      : TEXT("StrategicInitiative");
  } else if (IsVisibleInViewport(BattleHudWidget) &&
             BattleHudWidget->IsInitiativePromptActive()) {
    ModalFocusWidget = BattleHudWidget;
    ModalReason = TEXT("BattleInitiative");
  }

  if (ModalFocusWidget) {
    // Replicated battle payloads/map-state changes can show a modal battle UI
    // and then immediately reconcile input in the same frame. Preserve Game+UI
    // focus for that modal instead of switching to GameOnly and starving normal
    // widget input before the player can lock in or respond to the prompt.
    UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
        this, ModalFocusWidget, EMouseLockMode::DoNotLock,
        /*bHideCursorDuringCapture*/ false);
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
    DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;
  } else {
    // Normal battle play still needs a live Game+UI input mode: unhandled WASD,
    // mouse-axis, and wheel input fall through to the camera pawn, while the
    // visible UBattleHUDWidget buttons continue to receive UI clicks. Empty
    // HUD-space left clicks are forwarded by the HUD into HandleGridClick(),
    // which keeps grid/fighter traces alive even when Slate owns the click.
    //
    // Keep the viewport in NoCapture for battle interaction.  Using
    // CaptureDuringMouseDown makes landscape/empty-grid clicks capture the PIE
    // viewport when Slate does not consume the press, which hides the cursor
    // and drops the first intended grid click until input is reconciled again.
    UWidget* BattleFocusWidget =
        IsVisibleInViewport(BattleHudWidget) ? BattleHudWidget.Get() : nullptr;
    UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
        this, BattleFocusWidget, EMouseLockMode::DoNotLock,
        /*bHideCursorDuringCapture*/ false);
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
    DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;
  }

  if (UGameViewportClient* GameViewport =
          GetWorld() ? GetWorld()->GetGameViewport() : nullptr) {
    GameViewport->SetMouseCaptureMode(DefaultMouseCaptureMode);
  }
  SetIgnoreMoveInput(false);
  SetIgnoreLookInput(false);

  const bool bInputReady =
      bShowMouseCursor && bEnableClickEvents && bEnableMouseOverEvents &&
      !IsMoveInputIgnored() && !IsLookInputIgnored();

  UE_LOG(LogSkaldBattle, Verbose,
         TEXT("BattleInputReconciler[%s]: Controller=%s BattleContext=%d BattleMap=%d CameraReady=%d InputReady=%d Modal=%s Pawn=%s"),
         Context ? Context : TEXT("Unknown"), *GetName(),
         bBattleInputContext ? 1 : 0, bBattleMapActive ? 1 : 0,
         bCameraReady ? 1 : 0, bInputReady ? 1 : 0, ModalReason,
         GetPawn() ? *GetPawn()->GetName() : TEXT("null"));

  return bCameraReady && bInputReady;
}

void ASkaldPlayerController::ReconcileBattleInputState(const TCHAR* Context) {
  ApplyBattleInteractionInputState(Context);
}

void ASkaldPlayerController::ReconcileBattleInputStateNextTick() {
  ApplyBattleInteractionInputState(TEXT("BattleHudCommandNextTick"));
}

void ASkaldPlayerController::ReconcileBattleInputStateAfterHudCommand(
    const TCHAR* Context) {
  if (!IsLocalController()) {
    return;
  }

  ApplyBattleInteractionInputState(Context);

  // Slate/PIE can restore the project default viewport capture policy after a
  // UButton click finishes its press/release sequence.  In battle this is fatal
  // because the very next empty-grid click is interpreted as viewport capture:
  // the cursor hides and the click never reaches HandleGridClick().  Re-assert
  // the battle interaction policy on the next tick, after Slate has unwound, so
  // HUD button clicks can safely hand off to world/grid clicks.
  if (UWorld* World = GetWorld()) {
    FTimerDelegate ReconcileDelegate = FTimerDelegate::CreateUObject(
        this, &ASkaldPlayerController::ReconcileBattleInputStateNextTick);
    World->GetTimerManager().SetTimerForNextTick(ReconcileDelegate);
  }
}

void ASkaldPlayerController::SchedulePostLockInBattleInputReconcile() {
  UWorld* World = GetWorld();
  if (!World || !IsLocalController()) {
    return;
  }

  PostLockInBattleInputRetryCount = 0;
  World->GetTimerManager().ClearTimer(PostLockInBattleInputRetryHandle);
  World->GetTimerManager().SetTimer(
      PostLockInBattleInputRetryHandle, this,
      &ASkaldPlayerController::HandlePostLockInBattleInputReconcileTick,
      0.2f, true, 0.2f);
}

void ASkaldPlayerController::HandlePostLockInBattleInputReconcileTick() {
  UWorld* World = GetWorld();
  if (!World) {
    return;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }

  if (CachedGameInstance && !CachedGameInstance->bIsInBattleMap) {
    CachedGameInstance->SetBattleMapActive(true);
    DetectBattleMap();
    UE_LOG(LogSkaldBattle, Log,
           TEXT("PostLockInReconcile: Promoted battle-map active after lock-in for %s"),
           *GetName());
  }

  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);

  if (bBattleMapActive) {
    InitializeBattleHUD();
    if (CachedGameInstance && CachedGameInstance->GridBattleManager &&
        !bBattleHUDVisible) {
      EnsureBattleHUDVisible();
    }
    UpdateBattleHUDButtons();
  }

  const bool bBattleInteractionReady =
      ApplyBattleInteractionInputState(TEXT("PostLockInBattleInputRetry"));

  constexpr int32 MaxRetries = 20;
  ++PostLockInBattleInputRetryCount;

  if ((bBattleMapActive && bBattleInteractionReady) ||
      PostLockInBattleInputRetryCount >= MaxRetries) {
    World->GetTimerManager().ClearTimer(PostLockInBattleInputRetryHandle);
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("PostLockInReconcile: Completed for %s (BattleMapActive=%d InteractionReady=%d Retries=%d)"),
           *GetName(), bBattleMapActive ? 1 : 0,
           bBattleInteractionReady ? 1 : 0, PostLockInBattleInputRetryCount);
  }
}

void ASkaldPlayerController::HandleFighterSelectionLockedIn() {
  UE_LOG(LogSkaldUI, Log,
         TEXT("HandleFighterSelectionLockedIn: Controller=%s Local=%s Pawn=%s"),
         *GetName(), IsLocalController() ? TEXT("true") : TEXT("false"),
         GetPawn() ? *GetPawn()->GetName() : TEXT("null"));

  if (UFighterSelectionWidget *Selection = FighterSelectionWidget) {
    Selection->RemoveFromParent();
    FighterSelectionWidget = nullptr;
  }

  bBattleHUDReadyToShow = true;

  SelectedFighter = nullptr;
  LockedActiveFighter = nullptr;
  CancelCommandMode();

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }

  // Fighter lock-in is the only local gate for transitioning camera/input to
  // battle mode. Do not wait on streamed-level readiness here; the overview
  // camera has already carried the player into the battle context, and
  // post-lock-in reconciliation will settle HUD/input as actors arrive.
  if (CachedGameInstance && !CachedGameInstance->bIsInBattleMap) {
    CachedGameInstance->SetBattleMapActive(true);
  }

  DetectBattleMap();
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);

  if (bBattleMapActive) {
    // Ensure the HUD/camera/input stack is initialized only after battle-map
    // activation is visible on this controller.
    InitializeBattleHUD();
    if (CachedGameInstance && CachedGameInstance->GridBattleManager &&
        !bBattleHUDVisible) {
      EnsureBattleHUDVisible();
    }
    UpdateBattleHUDButtons();
    ApplyBattleInteractionInputState(TEXT("HandleFighterSelectionLockedIn"));
  } else {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("HandleFighterSelectionLockedIn: Waiting for battle-map active flag before HUD/camera/input setup on %s"),
           *GetName());
  }

  SchedulePostLockInBattleInputReconcile();

  if (CachedGameInstance && CachedGameInstance->GridBattleManager)
  {
    UE_LOG(LogSkaldUI, Verbose,
           TEXT("HandleFighterSelectionLockedIn: GridBattleManager ready (%s)"),
           *CachedGameInstance->GridBattleManager->GetName());
  }
  else if (CachedGameInstance)
  {
    UE_LOG(LogSkaldUI, Warning,
           TEXT("HandleFighterSelectionLockedIn: GridBattleManager missing (GI=%s)"),
           *CachedGameInstance->GetName());
  }
  else
  {
    UE_LOG(LogSkaldUI, Warning,
           TEXT("HandleFighterSelectionLockedIn: GameInstance missing on %s"),
           *GetName());
  }

  if (ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>())
  {
    UE_LOG(LogSkaldUI, Log,
           TEXT("HandleFighterSelectionLockedIn: PlayerId=%d PendingArmy=%d PendingBudget=%d ArmyLocked=%s"),
           PS->GetPlayerId(), PS->PendingArmy.Num(), PS->PendingArmyBudget,
           PS->bArmyLockedIn ? TEXT("true") : TEXT("false"));
  }
  else
  {
    UE_LOG(LogSkaldUI, Warning,
           TEXT("HandleFighterSelectionLockedIn: PlayerState missing for %s"),
           *GetName());
  }
}

void ASkaldPlayerController::SetupInputComponent() {
  Super::SetupInputComponent();

  if (InputComponent) {
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this,
                            &ASkaldPlayerController::HandleGridClick);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_DoubleClick, this,
                            &ASkaldPlayerController::HandleMapDoubleClick);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this,
                            &ASkaldPlayerController::HandleCursorClickSound);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this,
                            &ASkaldPlayerController::ReleaseInspect);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this,
                            &ASkaldPlayerController::HandleRightClick);
    InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this,
                            &ASkaldPlayerController::HandleClearSelectionPressed);
    InputComponent->BindKey(EKeys::O, IE_Pressed, this,
                            &ASkaldPlayerController::ToggleInGameMenu);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this,
                            &ASkaldPlayerController::ToggleInGameMenu);
  }
}

void ASkaldPlayerController::BeginPursuit() {
  CancelCommandMode();
  if (!LockedActiveFighter || !(LockedActiveFighter->LionFlags & SkaldOrders::Pursuit) ||
      !IsFriendlyFighter(LockedActiveFighter) || LockedActiveFighter->IsEngaged()) return;
  PursuitStamp=LockedActiveFighter->OrderStamp;
  CurrentCommandMode=EBattleCommandMode::Move;
}

void ASkaldPlayerController::ServerPursue_Implementation(AFighterPawn* Unit,FGuid Stamp,FIntPoint Cell) {
  auto* Battle=GetBattleManager();
  if (!Battle || !ControlsClashSide(Unit) || !Stamp.IsValid() || Stamp!=Unit->OrderStamp ||
      Battle->GetActiveFighter()!=Unit || Battle->HasBroadcastBattleConclusion() ||
      Battle->IsAwaitingAttackPresentation() || !Unit->TryPursuit(Cell,true))
    ClientEngineeringMessage(TEXT("Pursuit unavailable. Check engagement and distance."));
}

void ASkaldPlayerController::BeginMoveMode() {
  PursuitStamp.Invalidate();
  ReconcileBattleInputStateAfterHudCommand(TEXT("BeginMoveMode"));

  if (!LockedActiveFighter || !IsFriendlyFighter(LockedActiveFighter))
    return;
  if (LockedActiveFighter->IsEngaged()) {
    BeginDisengageMode();
    return;
  }
  if (LockedActiveFighter->ActionsRemaining <= 0) {
    return;
  }
  CurrentCommandMode = EBattleCommandMode::Move;
  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    Grid->HighlightMovement(LockedActiveFighter);
  }
}

void ASkaldPlayerController::BeginDisengageMode() {
  ReconcileBattleInputStateAfterHudCommand(TEXT("BeginDisengageMode"));

  if (!LockedActiveFighter || !IsFriendlyFighter(LockedActiveFighter))
    return;
  if (!LockedActiveFighter->IsEngaged()) {
    BeginMoveMode();
    return;
  }
  if (LockedActiveFighter->ActionsRemaining <= 0) {
    return;
  }
  CurrentCommandMode = EBattleCommandMode::Disengage;
  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    Grid->HighlightDisengage(LockedActiveFighter,
                             LockedActiveFighter->GetDisengageRange());
  }
}

void ASkaldPlayerController::BeginAttackMode() {
  ReconcileBattleInputStateAfterHudCommand(TEXT("BeginAttackMode"));

  if (!LockedActiveFighter || !IsFriendlyFighter(LockedActiveFighter))
    return;
  CurrentCommandMode = EBattleCommandMode::Attack;
  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    Grid->HighlightAttack(LockedActiveFighter);
  }
}

void ASkaldPlayerController::HandleBattleHudWorldClick() {
  if (!IsLocalController()) {
    return;
  }

  TGuardValue<bool> ForwardedClickGuard(bHandlingBattleHudForwardedClick, true);
  HandleGridClick();
}

// Hover and click use exactly the same fighter, footprint and terrain hits.
bool ASkaldPlayerController::PickBattleCell(UGridOverlayComponent *Grid, FHitResult &Hit,
    FIntPoint &Cell, AFighterPawn *&CellFighter) const {
  // Terrain/grid clicks can arrive while the viewport is in Game+UI mode and no
  // visible actor blocks the cursor trace. Trace the whole cursor ray so fighter
  // capsules on streamed battle sublevels win over terrain, while stale
  // overworld WorldMap/Territory hits are ignored during tactical play. If the
  // ray does not hit usable battle geometry, fall back to intersecting the grid
  // plane so empty movement cells remain valid targets.
  FVector MouseWorldLocation = FVector::ZeroVector;
  FVector MouseWorldDirection = FVector::ZeroVector;
  if (!DeprojectMousePositionToWorld(MouseWorldLocation, MouseWorldDirection)) {
    return false;
  }

  FVector TraceStart = MouseWorldLocation;
  if (APlayerCameraManager *CameraManager = PlayerCameraManager) {
    TraceStart = CameraManager->GetCameraLocation();
  }
  const FVector TraceEnd = TraceStart + MouseWorldDirection * 100000.f;

  AFighterPawn *DirectHitFighter = nullptr;
  FVector WorldLocation = FVector::ZeroVector;
  bool bHasUsableBattleHit = false;

  if (UWorld *World = GetWorld()) {
    TArray<FHitResult> CursorHits;
    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HandleGridClickBattle),
                                      /*bTraceComplex*/ false);
    for (const auto& Cutaway:MarchCutaways)
      if (AActor* Hidden=Cutaway.Get()) QueryParams.AddIgnoredActor(Hidden);
    if (World->LineTraceMultiByChannel(CursorHits, TraceStart, TraceEnd,
                                       ECC_Visibility, QueryParams)) {
      for (const FHitResult &CandidateHit : CursorHits) {
        AActor *HitActor = CandidateHit.GetActor();
        if (!HitActor) {
          continue;
        }

        if (!DirectHitFighter) {
          if (AFighterPawn *Fighter = Cast<AFighterPawn>(HitActor)) {
            if (Fighter->IsAlive()) {
              DirectHitFighter = Fighter;
            }
          }
        }

        if (!bHasUsableBattleHit &&
            !HitActor->IsA<AWorldMap>() &&
            !HitActor->IsA<ATerritory>()) {
          Hit = CandidateHit;
          WorldLocation = CandidateHit.bBlockingHit ? CandidateHit.ImpactPoint
                                                    : CandidateHit.Location;
          bHasUsableBattleHit = true;
        }

        if (DirectHitFighter && bHasUsableBattleHit) {
          break;
        }
      }
    }
  }

  if (!bHasUsableBattleHit) {
    if (FMath::IsNearlyZero(MouseWorldDirection.Z)) {
      return false;
    }

    const float GridPlaneZ = Grid->GetOrigin().Z;
    const float DistanceAlongRay =
        (GridPlaneZ - MouseWorldLocation.Z) / MouseWorldDirection.Z;
    if (DistanceAlongRay < 0.f) {
      return false;
    }

    WorldLocation = MouseWorldLocation + MouseWorldDirection * DistanceAlongRay;
    Hit.TraceStart = TraceStart;
    Hit.TraceEnd = TraceEnd;
    Hit.Location = WorldLocation;
    Hit.ImpactPoint = WorldLocation;
  }

  Cell = DirectHitFighter ? DirectHitFighter->GetCurrentCell()
                          : Grid->WorldToGrid(WorldLocation);
  if (!Grid->IsCellInBounds(Cell)) {
    return false;
  }

  CellFighter = DirectHitFighter ? DirectHitFighter
                                 : FindFighterAtCell(Cell);
  return true;
}

AFighterPawn *ASkaldPlayerController::PickEnemy(UGridOverlayComponent *Grid,
    const FHitResult &Hit, AFighterPawn *CellFighter) const {
  const auto IsValidEnemyTarget = [&](AFighterPawn *Candidate) {
    return Candidate && Candidate != LockedActiveFighter &&
           Candidate->IsAlive() && !IsFriendlyFighter(Candidate);
  };

  AFighterPawn *TargetPawn = CellFighter;

  if (!IsValidEnemyTarget(TargetPawn)) {
    TargetPawn = nullptr;

    FVector AttackTraceStart = Hit.TraceStart;
    FVector AttackTraceEnd = Hit.TraceEnd;

    if (AttackTraceStart == AttackTraceEnd) {
      FVector AttackMouseWorldLocation = FVector::ZeroVector;
      FVector AttackMouseWorldDirection = FVector::ZeroVector;
      if (DeprojectMousePositionToWorld(AttackMouseWorldLocation,
                                        AttackMouseWorldDirection)) {
        if (APlayerCameraManager *CameraManager = PlayerCameraManager) {
          AttackTraceStart = CameraManager->GetCameraLocation();
        } else {
          AttackTraceStart = AttackMouseWorldLocation;
        }
        AttackTraceEnd = AttackTraceStart + AttackMouseWorldDirection * 100000.f;
      }
    }

    if (UWorld *World = GetWorld()) {
      TArray<FHitResult> AdditionalHits;
      FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HandleGridClickAttack),
                                        /*bTraceComplex*/ false);
      if (LockedActiveFighter) {
        QueryParams.AddIgnoredActor(LockedActiveFighter);
      }

      for (const auto& Cutaway:MarchCutaways)
        if (AActor* Hidden=Cutaway.Get()) QueryParams.AddIgnoredActor(Hidden);
      if (World->LineTraceMultiByChannel(AdditionalHits, AttackTraceStart,
                                         AttackTraceEnd, ECC_Visibility,
                                         QueryParams)) {
        for (const FHitResult &CandidateHit : AdditionalHits) {
          AFighterPawn *CandidatePawn =
              Cast<AFighterPawn>(CandidateHit.GetActor());
          if (!IsValidEnemyTarget(CandidatePawn)) {
            continue;
          }

          const FIntPoint CandidateCell = CandidatePawn->GetCurrentCell();
          if (!Grid->IsCellInBounds(CandidateCell)) {
            continue;
          }

          TargetPawn = CandidatePawn;
          break;
        }
      }
    }
  }

  return IsValidEnemyTarget(TargetPawn) ? TargetPawn : nullptr;
}

FString ASkaldPlayerController::GetBattleCommandHint(bool bOverBoard,TArray<FVector>& OutRibbon, TArray<FVector>& OutBase) const {
  OutRibbon.Reset();
  OutBase.Reset();
  if (!IsLocalController() || IsBattlePointerBlocked() || (DiceView && DiceView->IsVisible())) return {};
  if (SkaldWar::Enabled() && bOverBoard && CurrentCommandMode==EBattleCommandMode::Move) {
    AFighterPawn* Source=LockedActiveFighter;
    auto* Grid=FindGridOverlay();
    FHitResult Hit;
    FIntPoint Cell;
    AFighterPawn* Candidate=nullptr;
    if (!Grid || !IsValid(Source) || !PickBattleCell(Grid,Hit,Cell,Candidate)) return {};
    if (PursuitStamp.IsValid()) return Source->TryPursuit(Cell,false) ?
        TEXT("Savage Pursuit   /   Free move here") : FString::Printf(TEXT("Savage Pursuit   /   Move up to %d in"),SkaldWood::Allowance(3,Source->LionFlags,false));
    if (Source->IsMoving() || Source->IsResolvingQueuedAttack()) return {};
    if (Cell==Source->GetCurrentCell()) return TEXT("Choose a destination");
    TArray<FIntPoint> Path;
    int32 Ticks=0;
    bool UsedPendant=false,Contact=false;
    if (!Source->PreviewMarch(Cell,Path,Ticks,UsedPendant,Contact)) {
      if (Grid->IsObscured(Cell) || Grid->HasStaticBlock(Cell)) return TEXT("Blocked terrain");
      if (Grid->IsOccupied(Cell)) return TEXT("Occupied    /    Choose a clear landing");
      return TEXT("No legal route within movement allowance");
    }
    for (const FIntPoint Anchor:Path)
      OutRibbon.Add(SkaldWar::CenterOf(Grid,Anchor,Source->GetFighterId())+FVector(0,0,6));
    SkaldWar::LandingOutline(Grid,Cell,Source->GetFighterId(),OutBase);
    double Travel=0;
    for (int32 I=1;I<OutRibbon.Num();++I)
      Travel+=FVector::Dist(OutRibbon[I-1],OutRibbon[I])/101.6;
    const double Cost=double(Ticks)/SkaldWar::Precision;
    return FString::Printf(TEXT("%.2f in   /   %.2f MOV   /   %.2f unused%s%s"),Travel,Cost,
        FMath::Max(0.,Source->NormalAllowance()-Cost),Contact ? TEXT("   Engage") : TEXT(""),
        UsedPendant ? TEXT("   Pendant") : TEXT(""));
  }
  if (CurrentCommandMode == EBattleCommandMode::Attack) {
    AFighterPawn *Source = LockedActiveFighter;
    if (!bOverBoard || !IsValid(Source) || !Source->IsAlive() || !IsFriendlyFighter(Source)) return {};
    UGridOverlayComponent *Grid = FindGridOverlay();
    FHitResult Hit;
    FIntPoint Cell;
    AFighterPawn *Candidate = nullptr;
    if (!Grid || !PickBattleCell(Grid, Hit, Cell, Candidate)) return {};
    AFighterPawn *Enemy = PickEnemy(Grid, Hit, Candidate);
    if (!Enemy) return {};
    if (SkaldWar::Enabled()) {
      const auto Order=SkaldWar::Resolve(Source,Enemy);
      if (!Order.Legal()) return Order.Describe();
      const auto Attack=Order.Apply(Source->KitDisplayStats(),Source->GetFighterId());
      const auto Defence=Order.Guard(Enemy->KitDisplayStats(Order.Melee()));
      return FString::Printf(TEXT("%s    POW %d vs ARM %d    Hit %d+    Wound %d/%d"),
          *Order.Describe(),Attack.Strength,Defence.Defence,
          AFighterPawn::HitTarget(Attack,Defence,Source->GetCriticalHitThreshold()),
          Attack.AttackDamage,Attack.AttackDamage+Attack.CriticalBonusDamage);
    }
    const auto Offence = Source->KitDisplayStats();
    const auto Guard = Enemy->KitDisplayStats(Source->GetAttackType()==EFighterAttackType::Melee);
    return FString::Printf(TEXT("STR %d    vs    %s    DEF %d      Hit on %d+"),
        Offence.Strength, *SkaldArmies::Name(Enemy->GetFighterId()).ToString(), Guard.Defence,
        AFighterPawn::HitTarget(Offence, Guard, Source->GetCriticalHitThreshold()));
  }

  if (HasCommittedBattleCommand() || LockedActiveFighter) return {};
  const UGridBattleManager *Manager = CachedGameInstance ? CachedGameInstance->GridBattleManager : nullptr;
  const ASkaldGameState *State = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
  bool bAttackerTurn;
  if (HasAuthority() && Manager) {
    if (Manager->GetActiveFighter() || Manager->IsAwaitingInitiativeRoll() ||
        Manager->GetInitiativeWinner() == ESkaldFaction::None) return {};
    bAttackerTurn = Manager->IsAttackerTurn();
  } else {
    if (!State || State->GetReplicatedBattleRound() <= 0 ||
        State->GetBattleInitiativeWinner() == ESkaldFaction::None) return {};
    bAttackerTurn = State->IsBattleAttackerTurn();
    if (State->GetRemainingActivations(bAttackerTurn) <= 0) return {};
  }
  if (!(bAttackerTurn ? bControlsAttackerSide : bControlsDefenderSide)) return {};
  if (IsValid(SelectedFighter) && IsFriendlyFighter(SelectedFighter) &&
      SelectedFighter->IsAlive() && !SelectedFighter->HasActivatedThisRound() &&
      SelectedFighter->bIsAttacker == bAttackerTurn &&
      (!HasAuthority() || (Manager && Manager->CanActivateFighter(SelectedFighter)))) {
    return TEXT("YOUR TURN     Choose Activate to command this fighter");
  }
  if (!HasAuthority()) {
    return TEXT("YOUR TURN     Pick a ready fighter");
  }
  if (Manager) {
    for (AFighterPawn *Unit : Manager->GetInitiativeOrderSnapshot()) {
      if (IsValid(Unit) && IsFriendlyFighter(Unit) && Unit->IsAlive() &&
          !Unit->HasActivatedThisRound() && Manager->CanActivateFighter(Unit)) {
        return TEXT("YOUR TURN     Pick a ready fighter");
      }
    }
  }
  return {};
}

void ASkaldPlayerController::HandleMapDoubleClick() {
  DetectBattleMap();
  if (!bIsBattleMap && !(CachedGameInstance && CachedGameInstance->bIsInBattleMap)) HandleGridClick();
}

void ASkaldPlayerController::HandleGridClick() {
  if (!IsLocalController())
    return;

  DetectBattleMap();
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);

  if (bBattleMapActive && BattleHudWidget && BattleHudWidget->IsBattleOrderPickerOpen()) {
    return;
  }
  if (bBattleMapActive && !bHandlingBattleHudForwardedClick &&
      IsCursorOverInteractableSlateWidget()) {
    return;
  }

  // Non-battle map handling
  FHitResult Hit;
  if (!bBattleMapActive) {
    if (!HasResolvedLocalPlayerId()) {
      UE_LOG(LogSkald, Verbose,
             TEXT("HandleGridClick ignoring world map click until the controller finishes registration."));
      return;
    }

    GetHitResultUnderCursor(ECC_Visibility, /*bTraceComplex*/ true, Hit);
    if (ATerritory *Terr = Cast<ATerritory>(Hit.GetActor())) {
      HandleOverviewTerritoryPress(Terr);
    }
    return;
  }

  ApplyBattleInteractionInputState(TEXT("HandleGridClickBattle"));

  UGridOverlayComponent *Grid = FindGridOverlay();
  if (!Grid) {
    return;
  }

  FIntPoint Cell;
  AFighterPawn *CellFighter = nullptr;
  if (!PickBattleCell(Grid, Hit, Cell, CellFighter)) {
    ApplyBattleInteractionInputState(TEXT("HandleGridClickTraceFailed"));
    return;
  }

  switch (CurrentCommandMode) {
  case EBattleCommandMode::Move: {
    if (PursuitStamp.IsValid()) {
      if (LockedActiveFighter && LockedActiveFighter->OrderStamp==PursuitStamp)
        ServerPursue(LockedActiveFighter,PursuitStamp,Cell);
      CancelCommandMode();
      break;
    }
    if (!LockedActiveFighter) {
      CancelCommandMode();
      break;
    }
    if (!IsFriendlyFighter(LockedActiveFighter)) {
      CancelCommandMode();
      break;
    }
    FIntPoint TargetAnchor = Cell;
    if (Grid) {
      const int32 FootprintSize = LockedActiveFighter->GetFootprintSideLength();
      const FIntPoint StartCell = LockedActiveFighter->GetCurrentCell();
      const int32 MovementRange = LockedActiveFighter->NormalAllowance();
      const TArray<FIntPoint> PreviousCells = LockedActiveFighter->GetOccupiedCells();

      int32 BestDistanceToStart = MAX_int32;
      int32 BestDistanceToClicked = MAX_int32;
      bool bFoundValidAnchor = false;
      bool bBestAnchorMoves = false;

      for (int32 Dy = 0; Dy < FootprintSize; ++Dy) {
        for (int32 Dx = 0; Dx < FootprintSize; ++Dx) {
          const FIntPoint CandidateAnchor = Cell - FIntPoint(Dx, Dy);

          if (!Grid->IsCellInBounds(CandidateAnchor)) {
            continue;
          }

          const int32 DistanceToStart = FMath::Max(
              FMath::Abs(CandidateAnchor.X - StartCell.X),
              FMath::Abs(CandidateAnchor.Y - StartCell.Y));
          if (!SkaldWar::Enabled() && DistanceToStart > MovementRange) {
            continue;
          }

          const TArray<FIntPoint> CandidateCells =
              LockedActiveFighter->GetOccupiedCells(CandidateAnchor);

          bool bCanOccupyCandidate = true;
          for (const FIntPoint &CandidateCell : CandidateCells) {
            if (!Grid->IsCellInBounds(CandidateCell) ||
                Grid->IsObscured(CandidateCell)) {
              bCanOccupyCandidate = false;
              break;
            }

            const bool bCellPreviouslyOccupied =
                PreviousCells.Contains(CandidateCell);
            if (!bCellPreviouslyOccupied && Grid->IsOccupied(CandidateCell)) {
              bCanOccupyCandidate = false;
              break;
            }
          }

          if (!bCanOccupyCandidate) {
            continue;
          }

          const bool bCandidateMoves = DistanceToStart > 0;
          const int32 CandidateAnchorDistance = FMath::Max(
              FMath::Abs(CandidateAnchor.X - Cell.X),
              FMath::Abs(CandidateAnchor.Y - Cell.Y));

          bool bUseCandidate = false;
          if (!bFoundValidAnchor) {
            bUseCandidate = true;
          } else if (bCandidateMoves != bBestAnchorMoves) {
            bUseCandidate = bCandidateMoves && !bBestAnchorMoves;
          } else if (DistanceToStart < BestDistanceToStart) {
            bUseCandidate = true;
          } else if (DistanceToStart == BestDistanceToStart &&
                     CandidateAnchorDistance < BestDistanceToClicked) {
            bUseCandidate = true;
          }

          if (bUseCandidate) {
            BestDistanceToStart = DistanceToStart;
            BestDistanceToClicked = CandidateAnchorDistance;
            TargetAnchor = CandidateAnchor;
            bBestAnchorMoves = bCandidateMoves;
            bFoundValidAnchor = true;
          }
        }
      }

      if (!bFoundValidAnchor) {
        TargetAnchor = Cell;
      }
    }

    ServerExecuteTacticalCommand(LockedActiveFighter, EBattleCommandMode::Move, TargetAnchor, nullptr);
    CancelCommandMode();
    UpdateBattleHUDButtons();
    break;
  }
  case EBattleCommandMode::VeilStep: {
    if (!PendingVeilStepFighter.IsValid() || !PendingVeilStepSlot.IsSet()) {
      CancelCommandMode();
      break;
    }

    AFighterPawn *VeilStepFighter = PendingVeilStepFighter.Get();
    FIntPoint TargetAnchor = Cell;
    bool bHasValidAnchor =
        FindBestVeilStepAnchor(VeilStepFighter, Grid, Cell, TargetAnchor);

    if (bHasValidAnchor) {
      if (HasAuthority()) {
        FText Error;
        if (!ExecuteVeilStepInternal(VeilStepFighter,
                                     PendingVeilStepSlot.GetValue(),
                                     TargetAnchor, &Error)) {
          if (!Error.IsEmpty()) {
            NotifyActionError(Error.ToString());
          }
        }
      } else {
        ServerExecuteVeilStep(VeilStepFighter,
                              PendingVeilStepSlot.GetValue(), TargetAnchor);
      }
    } else {
      const FText ErrorText = NSLOCTEXT(
          "SkaldAbilities", "VeilStepInvalidDestination",
          "Select a visible empty tile within 3 squares.");
      NotifyActionError(ErrorText.ToString());
    }

    CancelCommandMode();
    UpdateBattleHUDButtons();
    break;
  }
  case EBattleCommandMode::Disengage: {
    if (!LockedActiveFighter) {
      CancelCommandMode();
      break;
    }
    if (!IsFriendlyFighter(LockedActiveFighter)) {
      CancelCommandMode();
      break;
    }
    if (!LockedActiveFighter->IsEngaged()) {
      CancelCommandMode();
      BeginMoveMode();
      break;
    }
    const int32 DisengageRange = LockedActiveFighter->GetDisengageRange();
    if (DisengageRange <= 0) {
      CancelCommandMode();
      break;
    }
    FIntPoint TargetAnchor = Cell;
    if (Grid) {
      const int32 FootprintSize = LockedActiveFighter->GetFootprintSideLength();
      const FIntPoint StartCell = LockedActiveFighter->GetCurrentCell();
      const TArray<FIntPoint> PreviousCells = LockedActiveFighter->GetOccupiedCells();

      int32 BestDistanceToStart = MAX_int32;
      int32 BestDistanceToClicked = MAX_int32;
      bool bFoundValidAnchor = false;
      bool bBestAnchorMoves = false;

      for (int32 Dy = 0; Dy < FootprintSize; ++Dy) {
        for (int32 Dx = 0; Dx < FootprintSize; ++Dx) {
          const FIntPoint CandidateAnchor = Cell - FIntPoint(Dx, Dy);

          if (!Grid->IsCellInBounds(CandidateAnchor)) {
            continue;
          }

          const int32 DistanceToStart = FMath::Max(
              FMath::Abs(CandidateAnchor.X - StartCell.X),
              FMath::Abs(CandidateAnchor.Y - StartCell.Y));
          if (DistanceToStart > DisengageRange) {
            continue;
          }

          const TArray<FIntPoint> CandidateCells =
              LockedActiveFighter->GetOccupiedCells(CandidateAnchor);

          bool bCanOccupyCandidate = true;
          for (const FIntPoint &CandidateCell : CandidateCells) {
            if (!Grid->IsCellInBounds(CandidateCell) ||
                Grid->IsObscured(CandidateCell)) {
              bCanOccupyCandidate = false;
              break;
            }

            const bool bCellPreviouslyOccupied =
                PreviousCells.Contains(CandidateCell);
            if (!bCellPreviouslyOccupied && Grid->IsOccupied(CandidateCell)) {
              bCanOccupyCandidate = false;
              break;
            }
          }

          if (!bCanOccupyCandidate) {
            continue;
          }

          const bool bCandidateMoves = DistanceToStart > 0;
          const int32 CandidateAnchorDistance = FMath::Max(
              FMath::Abs(CandidateAnchor.X - Cell.X),
              FMath::Abs(CandidateAnchor.Y - Cell.Y));

          bool bUseCandidate = false;
          if (!bFoundValidAnchor) {
            bUseCandidate = true;
          } else if (bCandidateMoves != bBestAnchorMoves) {
            bUseCandidate = bCandidateMoves && !bBestAnchorMoves;
          } else if (DistanceToStart < BestDistanceToStart) {
            bUseCandidate = true;
          } else if (DistanceToStart == BestDistanceToStart &&
                     CandidateAnchorDistance < BestDistanceToClicked) {
            bUseCandidate = true;
          }

          if (bUseCandidate) {
            BestDistanceToStart = DistanceToStart;
            BestDistanceToClicked = CandidateAnchorDistance;
            TargetAnchor = CandidateAnchor;
            bBestAnchorMoves = bCandidateMoves;
            bFoundValidAnchor = true;
          }
        }
      }
    }

    ServerExecuteTacticalCommand(LockedActiveFighter, EBattleCommandMode::Disengage, TargetAnchor, nullptr);
    CancelCommandMode();
    UpdateBattleHUDButtons();
    break;
  }
  case EBattleCommandMode::Attack: {
    if (!LockedActiveFighter) {
      CancelCommandMode();
      break;
    }
    if (!IsFriendlyFighter(LockedActiveFighter)) {
      CancelCommandMode();
      break;
    }
    if (AFighterPawn *TargetPawn = PickEnemy(Grid, Hit, CellFighter)) {
      CellFighter = TargetPawn;
      ServerExecuteTacticalCommand(LockedActiveFighter, EBattleCommandMode::Attack, TargetPawn->GetCurrentCell(), TargetPawn);
    }
    CancelCommandMode();
    UpdateBattleHUDButtons();
    break;
  }
  case EBattleCommandMode::AbilityTargetEnemy:
  case EBattleCommandMode::AbilityTargetAlly:
  case EBattleCommandMode::AbilityTargetCell: {
    if (!PendingAbilityCommand.IsSet()) {
      CancelCommandMode();
      break;
    }

    const FPendingAbilityCommand &Command = PendingAbilityCommand.GetValue();
    AFighterPawn *Source = Command.SourceFighter.Get();
    if (!Source) {
      CancelCommandMode();
      break;
    }

    if (CurrentCommandMode == EBattleCommandMode::AbilityTargetCell) {
      FText Error;
      if (!ValidateAbilityTargetCell(Command, Cell, Error)) {
        if (!Error.IsEmpty()) {
          NotifyActionError(Error.ToString());
        }
        break;
      }

      if (HasAuthority()) {
        FText ServerError;
        if (!ExecuteAbilityCommandInternal(Command, nullptr, &Cell,
                                           &ServerError)) {
          if (!ServerError.IsEmpty()) {
            NotifyActionError(ServerError.ToString());
          }
        }
      } else {
        ServerExecuteAbilityAtCell(Source, Command.Slot, Cell);
      }

      CancelAbilityCommand();
      UpdateBattleHUDButtons();
      break;
    }

    AFighterPawn *TargetFighter = CellFighter;
    FText Error;
    if (!ValidateAbilityTargetFighter(Command, TargetFighter, Error)) {
      if (!Error.IsEmpty()) {
        NotifyActionError(Error.ToString());
      }
      break;
    }

    if (HasAuthority()) {
      FText ServerError;
      if (!ExecuteAbilityCommandInternal(Command, TargetFighter, nullptr,
                                         &ServerError)) {
        if (!ServerError.IsEmpty()) {
          NotifyActionError(ServerError.ToString());
        }
      }
    } else {
      ServerExecuteAbilityOnFighter(Source, Command.Slot, TargetFighter);
    }

    CancelAbilityCommand();
    UpdateBattleHUDButtons();
    break;
  }
  default:
    break;
  }

  HighlightClickedCell(Grid, Cell);

  if (CurrentCommandMode != EBattleCommandMode::None) {
    return;
  }

  if (CellFighter && CellFighter->IsAlive()) {
    if (LockedActiveFighter && LockedActiveFighter != CellFighter) {
      return;
    }

    SetSelectedFighter(CellFighter);

    if (!IsFriendlyFighter(CellFighter) && IsLocalController() && bBattleMapActive) {
      if (ASkald_PlayerCharacter *CameraPawn = Cast<ASkald_PlayerCharacter>(GetPawn())) {
        CameraPawn->FocusCameraOnActor(CellFighter);
      }
    }
    return;
  }

}

void ASkaldPlayerController::HandleActivatePressed() {
  if (!IsLocalController())
    return;

  ReconcileBattleInputStateAfterHudCommand(TEXT("HandleActivatePressed"));

  if (!SelectedFighter)
    return;

  UE_LOG(LogSkaldBattle, Log,
         TEXT("[BattleHUD] Activate pressed for %s. Locked=%s"),
         *SelectedFighter->GetHumanReadableName(),
         LockedActiveFighter ? *LockedActiveFighter->GetHumanReadableName()
                             : TEXT("<None>"));

  if (SelectedFighter->HasActivatedThisRound()) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("[BattleHUD] Activate ignored: %s already acted this round."),
           *SelectedFighter->GetHumanReadableName());
    NotifyActionError(FString(TEXT("Fighter Already Activated.")));
    return;
  }

  if (!IsFriendlyFighter(SelectedFighter)) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("[BattleHUD] Activate ignored: %s is not friendly."),
           *SelectedFighter->GetHumanReadableName());
    NotifyActionError(FString(TEXT("Cannot activate enemy fighter.")));
    return;
  }

  if (LockedActiveFighter && LockedActiveFighter != SelectedFighter) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("[BattleHUD] Activate ignored: Locked fighter %s differs from %s."),
           *LockedActiveFighter->GetHumanReadableName(),
           *SelectedFighter->GetHumanReadableName());
    NotifyActionError(FString(TEXT("Another fighter is already active.")));
    return;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  if (!HasAuthority()) {
    ServerSetTacticalActivation(SelectedFighter, true);
    return;
  }

  if (!CachedGameInstance || !CachedGameInstance->GridBattleManager) {
    UE_LOG(LogSkaldBattle, Warning,
           TEXT("[BattleHUD] Activate failed: Missing GridBattleManager."));
    return;
  }

  if (CachedGameInstance->GridBattleManager->IsAwaitingInitiativeRoll()) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("[BattleHUD] Activate ignored: Awaiting initiative roll."));
    NotifyActionError(FString(TEXT("Roll for initiative before activating.")));
    return;
  }

  if (!CachedGameInstance->GridBattleManager->CanActivateFighter(SelectedFighter)) {
    UE_LOG(LogSkaldBattle, Log,
           TEXT("[BattleHUD] Activation rejected for %s (Round=%d, AttackerTurn=%s)"),
           *SelectedFighter->GetHumanReadableName(),
           CachedGameInstance->GridBattleManager->GetCurrentRound(),
           CachedGameInstance->GridBattleManager->IsAttackerTurn()
               ? TEXT("true")
               : TEXT("false"));
    NotifyActionError(FString(TEXT("Cannot activate this fighter right now.")));
    return;
  }

  if (CachedGameInstance->GridBattleManager->ActivateFighter(SelectedFighter)) {
    UE_LOG(LogSkaldBattle, Log,
           TEXT("[BattleHUD] Activation succeeded for %s"),
           *SelectedFighter->GetHumanReadableName());
    LockedActiveFighter = SelectedFighter;
    if (bBattleHUDReadyToShow && !bBattleHUDVisible) {
      EnsureBattleHUDVisible();
    }
    UpdateBattleHUDButtons();
  }
}

void ASkaldPlayerController::HandleEndTurnPressed() {
  ReconcileBattleInputStateAfterHudCommand(TEXT("HandleEndTurnPressed"));

  UE_LOG(LogSkaldBattle, Log,
         TEXT("[BattleHUD] End Turn pressed. Locked=%s"),
         LockedActiveFighter ? *LockedActiveFighter->GetHumanReadableName()
                             : TEXT("<None>"));
  if (!LockedActiveFighter) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("[BattleHUD] End Turn ignored: No fighter locked."));
    return;
  }

  if (!IsFriendlyFighter(LockedActiveFighter)) {
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("[BattleHUD] End Turn ignored: Fighter %s is not friendly."),
           *LockedActiveFighter->GetHumanReadableName());
    return;
  }

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  if (!HasAuthority()) {
    ServerSetTacticalActivation(LockedActiveFighter, false);
    return;
  }

  if (!CachedGameInstance || !CachedGameInstance->GridBattleManager) {
    UE_LOG(LogSkaldBattle, Warning,
           TEXT("[BattleHUD] End Turn failed: Missing GridBattleManager."));
    return;
  }

  const int32 RoundNumber = CachedGameInstance->GridBattleManager->GetCurrentRound();
  const bool bAttackerTurn = CachedGameInstance->GridBattleManager->IsAttackerTurn();
  UE_LOG(LogSkaldBattle, Log,
         TEXT("[BattleHUD] Finishing activation for %s (Round=%d, AttackerTurn=%s)"),
         *LockedActiveFighter->GetHumanReadableName(), RoundNumber,
         bAttackerTurn ? TEXT("true") : TEXT("false"));
  if (BattleHudWidget) {
    BattleHudWidget->SetEndTurnVisibility(false);
  }
  CachedGameInstance->GridBattleManager->FinishActivation(
      LockedActiveFighter, EGridActivationFinishReason::Manual);
  LockedActiveFighter = nullptr;

  const bool bHadSelection = SelectedFighter != nullptr;
  ClearSelectedFighter();
  if (!bHadSelection) {
    UpdateBattleHUDButtons();
  }
  CancelCommandMode();
}

void ASkaldPlayerController::HandleCursorClickSound() {
  if (!IsLocalController()) {
    return;
  }

  if (IsCursorOverInteractableSlateWidget()) {
    PlayCursorClickSound();
  }
}

void ASkaldPlayerController::HandleClearSelectionPressed() {
  if (!IsLocalController()) {
    return;
  }

  DetectBattleMap();
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);
  if (!bBattleMapActive) {
    if (!HasResolvedLocalPlayerId()) {
      UE_LOG(LogSkald, Verbose,
             TEXT("HandleClearSelectionPressed ignoring deselect until the controller finishes registration."));
      return;
    }

    RequestSelectTerritory(nullptr);
    return;
  }

  ClearSelectedFighter();
}

void ASkaldPlayerController::HandleRightClick() {
  if (!IsLocalController()) {
    return;
  }

  DetectBattleMap();
  const bool bBattleMapActive =
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap);
  InspectCandidate.Reset();
  float X=0,Y=0;
  if (!bBattleMapActive && GetMousePosition(X,Y)) {
    InspectOrigin=FVector2D(X,Y);
    InspectCandidate=InspectTarget();
  }
}

ATerritory* ASkaldPlayerController::InspectTarget() {
  if (!MainHUD || MainHUD->HasTroopDialog() || MainHUD->IsPickingRetreatDestination() ||
      bIsBattleMap || (CachedGameInstance && CachedGameInstance->bIsInBattleMap)) return nullptr;
  if (auto* Token=MainHUD->HoveredHolding()) return Token;
  if (IsCursorOverInteractableSlateWidget(MainHUD.Get())) return nullptr;
  FHitResult Hit;
  GetHitResultUnderCursor(ECC_Visibility,true,Hit);
  return Cast<ATerritory>(Hit.GetActor());
}

void ASkaldPlayerController::ReleaseInspect() {
  auto* Site=InspectCandidate.Get();
  InspectCandidate.Reset();
  float X=0,Y=0;
  if (Site && GetMousePosition(X,Y) && !SkaldPresentation::Dragged((FVector2D(X,Y)-InspectOrigin).SizeSquared()) &&
      InspectTarget()==Site) MainHUD->InspectHolding(Site);
}

void ASkaldPlayerController::HandleRoundStarted(int32 RoundNumber,
                                                ESkaldFaction InitiativeWinner) {
  if (BattleHudWidget) {
    BattleHudWidget->HideInitiativePrompt();
  }
  DetermineControlledBattleSide();

  LastLocalInitiativeRoll = 0;

  LastBattleTurnSoundRound = INDEX_NONE;
  bLastBattleTurnSoundWasAttacker = false;
  LastBattleTurnSoundAvailableCount = INDEX_NONE;

  LockedActiveFighter = nullptr;
  if (SelectedFighter && !SelectedFighter->IsAlive()) {
    ClearSelectedFighter();
  }
  CancelCommandMode();
  UpdateBattleRoundDisplay(RoundNumber, InitiativeWinner);
  UpdateBattlePlayersTurnDisplay();
  UpdateBattleHUDSelection();
  UpdateBattleHUDButtons();
  RefreshLockedInFighterList();
}

void ASkaldPlayerController::HandleReplicatedBattleRound(
    int32 RoundNumber, ESkaldFaction InitiativeWinner, int32 AttackerActivations,
    int32 DefenderActivations, bool bIsAttackerTurn) {
  (void)AttackerActivations;
  (void)DefenderActivations;
  (void)bIsAttackerTurn;

  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  if (HasAuthority() && GI && GI->GridBattleManager) {
    return;
  }

  if (RoundNumber > 0) {
    UpdateBattleRoundDisplay(RoundNumber, InitiativeWinner);
    if (BattleHudWidget) {
      if (InitiativeWinner == ESkaldFaction::None) {
        BattleHudWidget->ShowInitiativePrompt(NSLOCTEXT(
            "Skald", "BattleInitiativePrompt", "Roll for initiative"));
      } else {
        BattleHudWidget->HideInitiativePrompt();
      }
    }
  }
  if (LockedActiveFighter && !LockedActiveFighter->IsCurrentlyActive()) {
    HandleActiveFighterChanged(nullptr);
  }
  UpdateBattleHUDButtons();
  UpdateBattlePlayersTurnDisplay();
}

void ASkaldPlayerController::ClientInitiativeDraw_Implementation(int32 Face) {
  if (!IsLocalController()) return;
  if (BattleHudWidget) BattleHudWidget->HideInitiativePrompt();
  if (!bAutoPresentInitiativeRolls || !FApp::CanEverRender() || !GetLocalPlayer()) return;
  if (!DiceView) DiceView = CreateWidget<UPhysicalDiceView>(this);
  if (DiceView) {
    if (!DiceView->IsInViewport()) DiceView->AddToViewport(42);
    DiceView->ShowDraw(Face);
  }
}

void ASkaldPlayerController::HandleInitiativePhaseStarted(int32 RoundNumber) {
  if (!BattleHudWidget) {
    return;
  }

  bInitiativeRollPresentationShown = false;

  if (IsLocalController() && BattleRoundStartSound) {
    const int32 EffectiveRound = RoundNumber > 0 ? RoundNumber : 1;
    if (LastBattleInitiativeSoundRound != EffectiveRound) {
      UGameplayStatics::PlaySound2D(this, BattleRoundStartSound);
      LastBattleInitiativeSoundRound = EffectiveRound;
    }
  }

  LastLocalInitiativeRoll = 0;
  UpdateBattleRoundDisplay(RoundNumber, ESkaldFaction::None);
  UpdateBattlePlayersTurnDisplay();

  const FText PromptText = NSLOCTEXT("Skald", "BattleInitiativePrompt",
                                     "Roll for initiative");
  BattleHudWidget->ShowInitiativePrompt(PromptText);

  EnsureDiceManagerBindings();
}

void ASkaldPlayerController::HandleInitiativeRollCompleted(
    int32 RoundNumber, int32 AttackerRoll, int32 DefenderRoll,
    ESkaldFaction InitiativeWinner) {
  if (!BattleHudWidget) {
    return;
  }

  BattleHudWidget->HideInitiativePrompt();
  UpdateBattleRoundDisplay(RoundNumber, InitiativeWinner);
  UpdateBattlePlayersTurnDisplay();

  bool bShouldTriggerPresentation = true;
  if (bInitiativeRollTriggeredLocally &&
      LastLocalInitiativeAttacker == AttackerRoll &&
      LastLocalInitiativeDefender == DefenderRoll) {
    bShouldTriggerPresentation = false;
  }

  if (bShouldTriggerPresentation) {
    TriggerInitiativeDicePresentation(AttackerRoll, DefenderRoll);
  }

  bInitiativeRollTriggeredLocally = false;
  LastLocalInitiativeAttacker = INDEX_NONE;
  LastLocalInitiativeDefender = INDEX_NONE;
  ActiveLocalInitiativeRollId.Invalidate();

  DetermineControlledBattleSide();

  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  bool bPlayerWonInitiative = false;
  if (GI && InitiativeWinner != ESkaldFaction::None) {
    const FS_BattlePayload &Battle = GI->PendingBattle;
    if ((bControlsAttackerSide && Battle.AttackerFaction == InitiativeWinner) ||
        (bControlsDefenderSide && Battle.DefenderFaction == InitiativeWinner)) {
      bPlayerWonInitiative = true;
    }
  }

  if (bPlayerWonInitiative && InitiativeWinSound && IsLocalController()) {
    UGameplayStatics::PlaySound2D(this, InitiativeWinSound);
  }

  int32 RollToShow = LastLocalInitiativeRoll;
  if (RollToShow <= 0) {
    RollToShow = AttackerRoll;
    if (!bControlsAttackerSide && bControlsDefenderSide) {
      RollToShow = DefenderRoll;
    } else if (bControlsAttackerSide && bControlsDefenderSide) {
      RollToShow = FMath::Max(AttackerRoll, DefenderRoll);
    }
  }

  if (RollToShow > 0) {
    BattleHudWidget->ShowDiceRoll(RollToShow, 2.f);
  }

  LastLocalInitiativeRoll = 0;
}

void ASkaldPlayerController::ServerSetTacticalActivation_Implementation(
    AFighterPawn* Fighter, bool bActivate) {
  UGridBattleManager* Battle = GetBattleManager();
  DetermineControlledBattleSide();
  if (!Battle || !IsValid(Fighter) || !IsFriendlyFighter(Fighter) ||
      Battle->HasBroadcastBattleConclusion()) {
    return;
  }
  if (bActivate && Battle->ActivateFighter(Fighter)) {
    ClientSetTacticalActiveFighter(Fighter);
  } else if (!bActivate && Battle->GetActiveFighter() == Fighter &&
             !Fighter->IsResolvingQueuedAttack() &&
             !Battle->IsAwaitingAttackPresentation()) {
    Battle->FinishActivation(Fighter, EGridActivationFinishReason::Manual);
    ClientSetTacticalActiveFighter(nullptr);
  }
}

void ASkaldPlayerController::ClientSetTacticalActiveFighter_Implementation(
    AFighterPawn* Fighter) {
  HandleActiveFighterChanged(Fighter);
}

void ASkaldPlayerController::ServerExecuteTacticalCommand(
    AFighterPawn* Fighter, EBattleCommandMode Command, FIntPoint Cell,
    AFighterPawn* Target) {
  const bool Attack = Command == EBattleCommandMode::Attack;
  const uint32 Request = Attack ? ++SentAttack : 0;
  const int32 Actions = IsValid(Fighter) ? Fighter->GetActionsRemaining() : 0;
  const FGuid Stamp = IsValid(Fighter) ? Fighter->OrderStamp : FGuid();
  if (Attack) {
    UE_LOG(LogTemp, Log, TEXT("[AttackRequest] Send Id=%u Stamp=%s Slot=%d Target=%d AP=%d"),
        Request, *Stamp.ToString(), IsValid(Fighter) ? Fighter->BattleSlot : -1,
        IsValid(Target) ? Target->BattleSlot : -1, Actions);
  }
  ServerIssueTacticalCommand(Fighter, Command, Cell, Target, Request, Stamp, Actions);
}

void ASkaldPlayerController::ClientAttackReceipt_Implementation(
    uint32 Request, FName Status, int32 Actions) {
  UE_LOG(LogTemp, Log, TEXT("[AttackRequest] Ack Id=%u Status=%s AP=%d"),
      Request, *Status.ToString(), Actions);
  if (Request != SentAttack || !Request) return;
  ReceivedAttack = Request;
  AttackReceipt = Status;
  if (Status != TEXT("Accepted") && Status != TEXT("Ready") && BattleHudWidget) {
    NotifyActionError(Status == TEXT("Presenting") ?
        TEXT("Attack results are still playing. Wait for them to finish.") :
        TEXT("Attack unavailable. Check the active fighter, target and remaining actions."));
  }
  if (BattleHudWidget) UpdateBattleHUDButtons();
}

void ASkaldPlayerController::ServerIssueTacticalCommand_Implementation(
    AFighterPawn* Fighter, EBattleCommandMode Command, FIntPoint Cell,
    AFighterPawn* Target, uint32 Request, FGuid Activation, int32 ExpectedActions) {
  UGridBattleManager* Battle = GetBattleManager();
  DetermineControlledBattleSide();
  if (Command == EBattleCommandMode::Attack) {
    // Reliable RPCs on this controller are ordered. A repeat must never
    // consume the second action, even after all presentation has finished.
    if (!Request || Request <= ProcessedAttack) {
      UE_LOG(LogTemp, Warning, TEXT("[AttackRequest] Duplicate Id=%u Last=%u"), Request, ProcessedAttack);
      return;
    }
    ProcessedAttack = Request;
    auto Decide = [&]() -> FName {
      if (!Battle || Battle->HasBroadcastBattleConclusion()) return TEXT("Inactive");
      if (!IsValid(Fighter) || !IsFriendlyFighter(Fighter) ||
          Battle->GetActiveFighter() != Fighter || !Fighter->IsAlive() ||
          !Fighter->IsCurrentlyActive()) return TEXT("NotActive");
      if (SkaldChampions::Enabled() && (!Activation.IsValid() || Activation != Fighter->OrderStamp))
        return TEXT("StaleActivation");
      if (ExpectedActions <= 0 || ExpectedActions != Fighter->GetActionsRemaining()) return TEXT("StaleBudget");
      if (Fighter->IsResolvingQueuedAttack()) return TEXT("Resolving");
      if (!IsValid(Target) || !Target->IsAlive() || Target->bIsAttacker == Fighter->bIsAttacker ||
          !Battle->GetInitiativeOrderSnapshot().Contains(Target)) return TEXT("InvalidTarget");
      if (Battle->IsAwaitingAttackPresentation()) {
        // Signal eligibility to re-evaluate. Never queue or replay player intent.
        Battle->OnPresentationDrained.RemoveAll(this);
        Battle->OnPresentationDrained.AddWeakLambda(this, [this, Request, ExpectedActions]() {
          if (Request == ProcessedAttack) ClientAttackReceipt(Request, TEXT("Ready"), ExpectedActions);
        });
        return TEXT("Presenting");
      }
      Fighter->PerformAttack(Target);
      return Fighter->GetActionsRemaining() < ExpectedActions ? TEXT("Accepted") : TEXT("NotLegal");
    };
    const FName Result = Decide();
    const int32 Remaining = IsValid(Fighter) && IsFriendlyFighter(Fighter) ? Fighter->GetActionsRemaining() : INDEX_NONE;
    UE_LOG(LogTemp, Log, TEXT("[AttackRequest] Authority Id=%u Stamp=%s Slot=%d Target=%d Status=%s AP=%d"),
        Request, *Activation.ToString(), IsValid(Fighter) ? Fighter->BattleSlot : -1,
        IsValid(Target) ? Target->BattleSlot : -1, *Result.ToString(), Remaining);
    ClientAttackReceipt(Request, Result, Remaining);
    return;
  }
  if (!Battle || !IsValid(Fighter) || !IsFriendlyFighter(Fighter) ||
      Battle->HasBroadcastBattleConclusion() ||
      Battle->GetActiveFighter() != Fighter || !Fighter->IsAlive() ||
      Fighter->IsResolvingQueuedAttack() || Battle->IsAwaitingAttackPresentation()) {
    return;
  }

  switch (Command) {
  case EBattleCommandMode::Withdraw:
    if (Battle->TryWithdraw(Fighter)) ClientSetTacticalActiveFighter(nullptr);
    else ClientEngineeringMessage(TEXT("Cannot withdraw. Check the route, remaining capacity and engagement."));
    break;
  case EBattleCommandMode::Move:
    Fighter->MoveToCell(Cell);
    break;
  case EBattleCommandMode::Disengage:
    Fighter->TryDisengageToCell(Cell);
    break;
  default:
    break;
  }
}

void ASkaldPlayerController::ServerRequestBattleInitiative_Implementation() {
  if (UGridBattleManager* Battle = GetBattleManager()) {
    DetermineControlledBattleSide();
    if (Battle->IsAwaitingInitiativeRoll() &&
        (bControlsAttackerSide || bControlsDefenderSide)) {
      Battle->ConfirmInitiativeRoll(bControlsAttackerSide ? 0 : INDEX_NONE,
                                    bControlsDefenderSide ? 0 : INDEX_NONE);
    }
  }
}

void ASkaldPlayerController::HandleInitiativeRollRequested() {
  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  DetermineControlledBattleSide();

  int32 AttackerRequest = INDEX_NONE;
  int32 DefenderRequest = INDEX_NONE;

  if (bControlsAttackerSide) {
    AttackerRequest = 0;
  }

  if (bControlsDefenderSide) {
    DefenderRequest = 0;
  }

  LastLocalInitiativeRoll = 0;
  bInitiativeRollTriggeredLocally = true;
  LastLocalInitiativeAttacker = INDEX_NONE;
  LastLocalInitiativeDefender = INDEX_NONE;
  ActiveLocalInitiativeRollId.Invalidate();

  EnsureDiceManagerBindings();

  if (!HasAuthority()) {
    ServerRequestBattleInitiative();
  } else if (GI && GI->GridBattleManager) {
    GI->GridBattleManager->ConfirmInitiativeRoll(AttackerRequest, DefenderRequest);
  }
}

void ASkaldPlayerController::HandleAttackRollRequested() {
  if (!BattleHudWidget) {
    return;
  }

  if (!BattleHudWidget->IsManualAttackRollPromptActive() ||
      BattleHudWidget->IsManualDiceResolutionActive()) {
    return;
  }

  AFighterPawn *Attacker = BattleHudWidget->GetManualAttackRollAttacker();
  if (!Attacker) {
    return;
  }

  if (BeginManualDiceSequence(Attacker)) {
    return;
  }

  if (HasAuthority()) {
    Attacker->TriggerManualAttackRoll();
  } else {
    ServerTriggerManualAttackRoll(Attacker);
  }
}

void ASkaldPlayerController::HandleStrategicInitiativeRollRequested() {
  // Keep the local prompt active until the authoritative server response
  // arrives; clearing too early can strand the player in a stale UI state if
  // the request races with replicated startup updates.
  if (MainHUD) {
    const FText RollingText =
        NSLOCTEXT("Skald", "StrategicInitiativeRolling",
                  "Rolling for initiative...");
    MainHUD->UpdateInitiativeText(RollingText.ToString());
  }

  ServerConfirmStrategicInitiativeRollReady();
}

void ASkaldPlayerController::ShowPendingStrategicInitiativeResult() {
  if (!MainHUD || PendingStrategicInitiativeRoll <= 0) {
    return;
  }

  MainHUD->HideStrategicInitiativePrompt();
  MainHUD->ShowStrategicInitiativeRoll(PendingStrategicInitiativeRoll, 2.f);
  MainHUD->SetAwaitingStrategicInitiative(false);

  const int32 EnemyResult =
      PendingStrategicInitiativeEnemyRoll > 0 ? PendingStrategicInitiativeEnemyRoll
                                              : INDEX_NONE;

  EnsureDiceManagerBindings();
  FGuid RollId = PendingStrategicInitiativeRollId;
  if (!RollId.IsValid()) {
    RollId = TriggerInitiativeDicePresentation(PendingStrategicInitiativeRoll,
                                               EnemyResult);
    if (RollId.IsValid()) {
      PendingStrategicInitiativeRollId = RollId;
    }
  }

  PendingStrategicInitiativeRollId.Invalidate();

  if (bPendingStrategicInitiativeWin && InitiativeWinSound && IsLocalController()) {
    UGameplayStatics::PlaySound2D(this, InitiativeWinSound);
  }

  const int32 EffectiveRound = PendingStrategicInitiativeRound > 0
                                   ? PendingStrategicInitiativeRound
                                   : FMath::Max(MainHUD->TurnNumber, 1);
  const FText RoundMessage =
      FText::Format(NSLOCTEXT("Skald", "StrategicRoundStart", "Round {0} begins"),
                    FText::AsNumber(EffectiveRound));
  MainHUD->UpdateInitiativeText(RoundMessage.ToString());

  PendingStrategicInitiativeRoll = 0;
  PendingStrategicInitiativeEnemyRoll = 0;
  PendingStrategicInitiativeRound = 0;
  bPendingStrategicInitiativeWin = false;
}

void ASkaldPlayerController::ClientPromptStrategicInitiative_Implementation(
    int32 RoundNumber, int32 RollValue, bool bWonInitiative, int32 Purpose) {
  if (DiceView && (PendingStrategicInitiativeRound != RoundNumber || OpeningRollPurpose != Purpose))
    DiceView->ResetContest();
  OpeningRollPurpose = Purpose;
  EnsureDiceManagerBindings();
  // Reset at the start of every new strategic initiative round
  bInitiativeRollPresentationShown = false;

  PendingStrategicInitiativeRound = RoundNumber;
  PendingStrategicInitiativeRoll = RollValue;
  PendingStrategicInitiativeEnemyRoll = 0;
  bPendingStrategicInitiativeWin = bWonInitiative;
  bAwaitingStrategicInitiativeRoll = true;

  if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
    DiceManager->SetHoldInitiativeDice(true);
  }

  ShowMainHUD();

  if (MainHUD && MainHUD->RoundStartSound) {
    const int32 EffectiveRound = RoundNumber > 0 ? RoundNumber : 1;
    if (LastStrategicInitiativeSoundRound != EffectiveRound) {
      UGameplayStatics::PlaySound2D(this, MainHUD->RoundStartSound);
      LastStrategicInitiativeSoundRound = EffectiveRound;
    }
  }

  if (MainHUD) {
    const FText PromptText = OpeningPrompt();
    MainHUD->ShowStrategicInitiativePrompt(PromptText);
    MainHUD->SetAwaitingStrategicInitiative(true);
  }

  // Strategic-initiative prompt is a pure UI interaction in overview. Release
  // viewport capture so clicks do not get trapped in PIE and editor controls
  // (including Stop) remain reachable.
  UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(
      this, MainHUD, EMouseLockMode::DoNotLock, false);
  DefaultMouseCaptureMode = EMouseCaptureMode::NoCapture;
  if (UGameViewportClient *GameViewport =
          GetWorld() ? GetWorld()->GetGameViewport() : nullptr) {
    GameViewport->SetMouseCaptureMode(DefaultMouseCaptureMode);
  }
  bShowMouseCursor = true;
  bEnableClickEvents = true;
  bEnableMouseOverEvents = true;
  SetIgnoreMoveInput(false);
  SetIgnoreLookInput(false);
}

void ASkaldPlayerController::ServerConfirmStrategicInitiativeRollReady_Implementation() {
  if (ASkaldGameMode *GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ASkaldGameMode>()
                                            : nullptr) {
    GameMode->ConfirmStrategicInitiativeRoll(this);
  }
}

void ASkaldPlayerController::ClientDisplayStrategicInitiativeResult_Implementation(
    int32 RoundNumber, int32 RollValue, int32 EnemyRoll,
    bool bWonInitiative) {
  PendingStrategicInitiativeRound = RoundNumber;
  PendingStrategicInitiativeRoll = RollValue;
  PendingStrategicInitiativeEnemyRoll = EnemyRoll;
  bPendingStrategicInitiativeWin = bWonInitiative;
  bAwaitingStrategicInitiativeRoll = false;

  ShowMainHUD();
  ShowPendingStrategicInitiativeResult();
}

void ASkaldPlayerController::ClientClearStrategicInitiativeOverlay_Implementation() {
  bAwaitingStrategicInitiativeRoll = false;
  ShowMainHUD();
  if (MainHUD) MainHUD->HideStrategicInitiativePrompt();

  if (MainHUD) {
    MainHUD->SetAwaitingStrategicInitiative(false);
  }

  if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
    DiceManager->SetHoldInitiativeDice(false);
  }
}

void ASkaldPlayerController::RegisterPendingReadyPromptRetry() {
  UWorld *World = GetWorld();
  if (!World) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("Unable to register ready prompt retry for %s because the world is missing."),
           *GetName());
    return;
  }

  FTimerManager &TimerManager = World->GetTimerManager();
  if (TimerManager.IsTimerActive(PendingReadyPromptRetryHandle)) {
    return;
  }

  UE_LOG(LogSkaldReady, Verbose,
         TEXT("Scheduling prepare-for-battle prompt retry while waiting for HUD on %s."),
         *GetName());

  TimerManager.SetTimer(PendingReadyPromptRetryHandle, this,
                        &ASkaldPlayerController::HandlePendingReadyPromptRetry,
                        0.25f, true);
}

void ASkaldPlayerController::HandlePendingReadyPromptRetry() {
  if (!bPendingReadyPrompt) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Pending ready prompt retry fired for %s with no cached prompt; clearing state."),
           *GetName());
    ResetPendingReadyPromptState();
    return;
  }

  if (!MainHUD) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Pending ready prompt retry awaiting HUD initialization for %s."),
           *GetName());
    InitializeHUDWidget();
    return;
  }

  TryShowPendingReadyPrompt();
}

bool ASkaldPlayerController::TryShowPendingReadyPrompt() {
  if (!bPendingReadyPrompt || !MainHUD) {
    return false;
  }

  if (IsPrepareForBattlePromptSuppressed()) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Discarding cached prepare-for-battle prompt for %s because prompts are temporarily suppressed after retreat."),
           *GetName());
    ResetPendingReadyPromptState();
    return true;
  }

  if (!ShouldDisplayPrepareForBattlePrompt(PendingReadyPrompt)) {
    UE_LOG(LogSkaldReady, Log,
           TEXT("Discarding cached prepare-for-battle prompt for %s because ready state changed."),
           *GetName());
    ResetPendingReadyPromptState();
    return true;
  }

  const FPrepareForBattlePromptData PromptCopy = PendingReadyPrompt;
  ResetPendingReadyPromptState();
  MainHUD->ShowPrepareForBattleDialog(PromptCopy);
  UE_LOG(LogSkaldReady, Verbose,
         TEXT("Displayed cached prepare-for-battle prompt for %s after HUD became available."),
         *GetName());
  return true;
}

void ASkaldPlayerController::BeginRetreatSelectionLocal(
    int32 DefendingTerritoryID, const TArray<int32> &CandidateTerritoryIDs) {
  if (IsA<ASkaldAIController>()) {
    OnBeginRetreatSelection(DefendingTerritoryID, CandidateTerritoryIDs);
    return;
  }

  if (!HasResolvedLocalPlayerId()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("BeginRetreatSelectionLocal cannot clear selection because the controller has not finished registration."));
    return;
  }

  RequestSelectTerritory(nullptr);

  if (!MainHUD) {
    InitializeHUDWidget();
  }

  if (MainHUD) {
    MainHUD->BeginRetreatSelection(DefendingTerritoryID, CandidateTerritoryIDs);
    ShowMainHUD();
  }

  OnBeginRetreatSelection(DefendingTerritoryID, CandidateTerritoryIDs);
}

void ASkaldPlayerController::CompleteRetreatSelectionLocal() {
  if (MainHUD) {
    MainHUD->CompleteRetreatSelection();
  }
}

void ASkaldPlayerController::NotifyRetreatFailed(const FText &Message) {
  if (!MainHUD) {
    InitializeHUDWidget();
  }

  if (MainHUD) {
    MainHUD->ShowRetreatUnavailableMessage(Message);
  }
}

void ASkaldPlayerController::NotifyEnemyRetreated() {
  if (!MainHUD) {
    InitializeHUDWidget();
  }

  HidePrepareForBattlePromptLocal();
  if (UWorld *World = GetWorld()) {
    SuppressPreparePromptUntilTime = World->GetTimeSeconds() + 2.f;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(EnemyRetreatHidePromptHandle);
  }

  if (MainHUD) {
    MainHUD->ShowEnemyRetreatedMessage();
  }
}

void ASkaldPlayerController::NotifyRetreatSuccessful() {
  HidePrepareForBattlePromptLocal();
  if (UWorld *World = GetWorld()) {
    SuppressPreparePromptUntilTime = World->GetTimeSeconds() + 2.f;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(EnemyRetreatHidePromptHandle);
  }

  if (!MainHUD) {
    InitializeHUDWidget();
  }

  if (MainHUD) {
    MainHUD->ShowRetreatSuccessfulMessage();
  }
}

void ASkaldPlayerController::OnBeginRetreatSelection(
    int32 /*DefendingTerritoryID*/, const TArray<int32> & /*CandidateTerritoryIDs*/) {}

bool ASkaldPlayerController::ShouldDisplayPrepareForBattlePrompt(
    const FPrepareForBattlePromptData &PromptData) {
  ASkaldPlayerState *LocalPS = GetPlayerState<ASkaldPlayerState>();
  if (!LocalPS) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Prepare-for-battle prompt defaulting to display for %s because PlayerState is unavailable."),
           *GetName());
    return true;
  }

  const int32 LocalPlayerID = ResolveStablePlayerId(LocalPS);
  if (LocalPlayerID <= 0) {
    UE_LOG(
        LogSkaldReady, Verbose,
        TEXT("Prepare-for-battle prompt proceeding for %s because PlayerID %d is not yet assigned."),
        *GetName(), LocalPlayerID);
    return true;
  }

  const bool bMatchesAttacker = PromptData.AttackerPlayerID == LocalPlayerID;
  const bool bMatchesDefender = PromptData.DefenderPlayerID == LocalPlayerID;

  if (!bMatchesAttacker && !bMatchesDefender) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("Skipping prepare-for-battle prompt for %s (PlayerID %d) because they are not a participant in the pending battle (Attacker=%d Defender=%d)."),
           *GetName(), LocalPlayerID, PromptData.AttackerPlayerID,
           PromptData.DefenderPlayerID);
    return false;
  }

  ASkaldGameState *GameState = CachedGameState;
  if (!GameState) {
    if (UWorld *World = GetWorld()) {
      GameState = World->GetGameState<ASkaldGameState>();
      if (GameState) {
        CachedGameState = GameState;
      }
    }
  }

  if (!GameState) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Prepare-for-battle prompt proceeding for %s because GameState is unavailable."),
           *GetName());
    return true;
  }

  const FSkaldBattleReadyState &ReadyState = GameState->GetPendingBattleReady();

  if (bMatchesAttacker) {
    const bool bReadyStateHasAttackerId =
        ReadyState.AttackerPlayerID > INDEX_NONE;
    const bool bReadyStateConflictsWithPrompt =
        bReadyStateHasAttackerId &&
        ReadyState.AttackerPlayerID != PromptData.AttackerPlayerID;

    if (bReadyStateConflictsWithPrompt) {
      UE_LOG(LogSkaldReady, Warning,
             TEXT("Proceeding with prepare prompt for %s despite attacker ready state mismatch (ReadyState=%d Prompt=%d)."),
             *GetName(), ReadyState.AttackerPlayerID, PromptData.AttackerPlayerID);
    } else if (!bReadyStateHasAttackerId) {
      UE_LOG(LogSkaldReady, Verbose,
             TEXT("Proceeding with prepare prompt for %s because attacker readiness data is not yet available."),
             *GetName());
    } else {
      if (ReadyState.bAttackerIsAI) {
        UE_LOG(LogSkaldReady, Verbose,
               TEXT("Skipping prepare prompt for %s because attacker is AI-controlled."),
               *GetName());
        return false;
      }
      if (ReadyState.bAttackerReady) {
        UE_LOG(LogSkaldReady, Verbose,
               TEXT("Skipping prepare prompt for %s because attacker already readied."),
               *GetName());
        return false;
      }
    }
  }

  if (bMatchesDefender) {
    const bool bReadyStateHasDefenderId =
        ReadyState.DefenderPlayerID > INDEX_NONE;
    const bool bReadyStateConflictsWithPrompt =
        bReadyStateHasDefenderId &&
        ReadyState.DefenderPlayerID != PromptData.DefenderPlayerID;

    if (bReadyStateConflictsWithPrompt) {
      UE_LOG(LogSkaldReady, Warning,
             TEXT("Proceeding with prepare prompt for %s despite defender ready state mismatch (ReadyState=%d Prompt=%d)."),
             *GetName(), ReadyState.DefenderPlayerID, PromptData.DefenderPlayerID);
    } else if (!bReadyStateHasDefenderId) {
      UE_LOG(LogSkaldReady, Verbose,
             TEXT("Proceeding with prepare prompt for %s because defender readiness data is not yet available."),
             *GetName());
    } else {
      if (ReadyState.bDefenderIsAI) {
        UE_LOG(LogSkaldReady, Verbose,
               TEXT("Skipping prepare prompt for %s because defender is AI-controlled."),
               *GetName());
        return false;
      }
      if (ReadyState.bDefenderReady) {
        UE_LOG(LogSkaldReady, Verbose,
               TEXT("Skipping prepare prompt for %s because defender already readied."),
               *GetName());
        return false;
      }
    }
  }

  return true;
}

void ASkaldPlayerController::ResetPendingReadyPromptState() {
  bPendingReadyPrompt = false;
  PendingReadyPrompt = FPrepareForBattlePromptData();

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(PendingReadyPromptRetryHandle);
  }
}

void ASkaldPlayerController::ShowPrepareForBattlePromptLocal(
    const FPrepareForBattlePromptData &PromptData) {
  if (IsAIControllerIdentity_PlayerController(this) || !Player || !CanCreateLocalUIWidget() ||
      !HasUsableLocalViewport(this)) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Skipping prepare-for-battle prompt for %s: controller has no local player."),
           *GetName());
    return;
  }

  const bool bShouldDeferLocalAuthorityPrompt = IsLocalController() && HasAuthority();

  if (bShouldDeferLocalAuthorityPrompt) {
    if (UWorld *World = GetWorld()) {
      const FPrepareForBattlePromptData PromptCopy = PromptData;
      World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(
          this, [this, PromptCopy]() {
            ShowPrepareForBattlePromptLocal_Internal(PromptCopy);
          }));
      return;
    }
  }

  ShowPrepareForBattlePromptLocal_Internal(PromptData);
}

void ASkaldPlayerController::ShowPrepareForBattlePromptLocal_Internal(
    const FPrepareForBattlePromptData &PromptData) {
  if (IsAIControllerIdentity_PlayerController(this) || !Player || !CanCreateLocalUIWidget() ||
      !HasUsableLocalViewport(this)) {
    ResetPendingReadyPromptState();
    return;
  }

  if (!MainHUD) {
    InitializeHUDWidget();
  }

  ShowMainHUD();

  if (IsPrepareForBattlePromptSuppressed()) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Discarding prepare-for-battle prompt for %s because prompts are temporarily suppressed after retreat."),
           *GetName());
    ResetPendingReadyPromptState();
    return;
  }

  if (MainHUD) {
    if (!ShouldDisplayPrepareForBattlePrompt(PromptData)) {
      UE_LOG(LogSkaldReady, Log,
             TEXT("Discarding prepare-for-battle prompt for %s; ready state no longer requires confirmation."),
             *GetName());
      ResetPendingReadyPromptState();
      return;
    }

    MainHUD->ShowPrepareForBattleDialog(PromptData);
    bPendingReadyPrompt = true;
    PendingReadyPrompt = PromptData;
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Displayed prepare-for-battle prompt for %s immediately."),
           *GetName());
    return;
  }

  ResetPendingReadyPromptState();
  PendingReadyPrompt = PromptData;
  bPendingReadyPrompt = true;
  UE_LOG(LogSkaldReady, Verbose,
         TEXT("MainHUD not yet available for %s; caching prepare-for-battle prompt."),
         *GetName());
  RegisterPendingReadyPromptRetry();
}

void ASkaldPlayerController::ClientBeginRetreatSelection_Implementation(
    int32 DefendingTerritoryID, const TArray<int32> &CandidateTerritoryIDs) {
  BeginRetreatSelectionLocal(DefendingTerritoryID, CandidateTerritoryIDs);
}

void ASkaldPlayerController::ClientCompleteRetreat_Implementation() {
  CompleteRetreatSelectionLocal();
}

void ASkaldPlayerController::ClientRetreatFailed_Implementation(
    const FText &Message) {
  NotifyRetreatFailed(Message);
}

void ASkaldPlayerController::ClientEnemyRetreated_Implementation() {
  NotifyEnemyRetreated();
}

void ASkaldPlayerController::ClientRetreatSuccessful_Implementation() {
  NotifyRetreatSuccessful();
}

void ASkaldPlayerController::ClientShowPrepareForBattle_Implementation(
    const FPrepareForBattlePromptData &PromptData) {
  ShowPrepareForBattlePromptLocal(PromptData);
}

void ASkaldPlayerController::HidePrepareForBattlePromptLocal() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(EnemyRetreatHidePromptHandle);
  }

  if (MainHUD) {
    MainHUD->HidePrepareForBattleDialog();
  }

  if (bPendingReadyPrompt) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("Clearing cached prepare-for-battle prompt for %s due to hide notification."),
           *GetName());
  }

  ResetPendingReadyPromptState();
}

bool ASkaldPlayerController::IsPrepareForBattlePromptSuppressed() const {
  const UWorld *World = GetWorld();
  if (!World) {
    return false;
  }

  return SuppressPreparePromptUntilTime > 0.f &&
         World->GetTimeSeconds() < SuppressPreparePromptUntilTime;
}

void ASkaldPlayerController::ClientHidePrepareForBattle_Implementation() {
  HidePrepareForBattlePromptLocal();
}

void ASkaldPlayerController::CancelCommandMode() {
  PursuitStamp.Invalidate();
  CurrentCommandMode = EBattleCommandMode::None;
  PendingVeilStepSlot.Reset();
  PendingVeilStepFighter.Reset();
  PendingAbilityCommand.Reset();
  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    Grid->ClearHighlights();
  }
  if (BattleHudWidget) {
    BattleHudWidget->ClearCommandPreviews();
  }
}

void ASkaldPlayerController::CancelAbilityCommand() {
  const bool bWasAbilityCommand =
      CurrentCommandMode == EBattleCommandMode::AbilityTargetEnemy ||
      CurrentCommandMode == EBattleCommandMode::AbilityTargetAlly ||
      CurrentCommandMode == EBattleCommandMode::AbilityTargetCell;

  PendingAbilityCommand.Reset();

  if (!bWasAbilityCommand) {
    return;
  }

  CurrentCommandMode = EBattleCommandMode::None;

  if (UGridOverlayComponent *Grid = FindGridOverlay()) {
    Grid->ClearHighlights();
  }
}

void ASkaldPlayerController::HighlightClickedCell(UGridOverlayComponent *Grid,
                                                  const FIntPoint &Cell) {
  if (!Grid || !Grid->IsCellInBounds(Cell)) {
    return;
  }

  bool bRestoredCommandHighlights = false;
  if (CurrentCommandMode == EBattleCommandMode::Move) {
    if (LockedActiveFighter && IsFriendlyFighter(LockedActiveFighter)) {
      Grid->HighlightMovement(LockedActiveFighter);
      bRestoredCommandHighlights = true;
    }
  } else if (CurrentCommandMode == EBattleCommandMode::Disengage) {
    if (LockedActiveFighter && IsFriendlyFighter(LockedActiveFighter) &&
        LockedActiveFighter->IsEngaged()) {
      Grid->HighlightDisengage(LockedActiveFighter,
                               LockedActiveFighter->GetDisengageRange());
      bRestoredCommandHighlights = true;
    }
  } else if (CurrentCommandMode == EBattleCommandMode::Attack) {
    if (LockedActiveFighter && IsFriendlyFighter(LockedActiveFighter)) {
      Grid->HighlightAttack(LockedActiveFighter);
      bRestoredCommandHighlights = true;
    }
  } else if (CurrentCommandMode == EBattleCommandMode::AbilityTargetEnemy ||
             CurrentCommandMode == EBattleCommandMode::AbilityTargetAlly ||
             CurrentCommandMode == EBattleCommandMode::AbilityTargetCell) {
    if (PendingAbilityCommand.IsSet()) {
      const FPendingAbilityCommand &Command = PendingAbilityCommand.GetValue();
      if (Command.SourceFighter.IsValid()) {
        HighlightAbilityCommandOptions(Command, Grid);
        bRestoredCommandHighlights = true;
      }
    }
  }

  if (!bRestoredCommandHighlights) {
    Grid->ClearHighlights();
  }

  Grid->HighlightCell(Cell, Grid->SelectionHighlightColor.ToFColor(true), 0.f,
                      false);
}

void ASkaldPlayerController::SetSelectedFighter(AFighterPawn *Fighter,
                                                bool bForce) {
  AFighterPawn *PreviousSelection = SelectedFighter;
  if (!bForce && PreviousSelection == Fighter)
    return;

  if (PreviousSelection && PreviousSelection != Fighter) {
    PreviousSelection->SetSelectionIndicatorVisible(false);
  }

  SelectedFighter = Fighter;

  if (SelectedFighter) {
    SelectedFighter->SetSelectionIndicatorVisible(true);
  }

  OnSelectedFighterChanged.Broadcast(SelectedFighter);

  UpdateBattleHUDSelection();
  UpdateBattleHUDButtons();
  UpdateLockedInSelectionHighlight();
}

void ASkaldPlayerController::ClearSelectedFighter() {
  if (!SelectedFighter)
    return;

  if (SelectedFighter) {
    SelectedFighter->SetSelectionIndicatorVisible(false);
  }
  SelectedFighter = nullptr;
  OnSelectedFighterChanged.Broadcast(nullptr);
  UpdateBattleHUDSelection();
  UpdateBattleHUDButtons();
  UpdateLockedInSelectionHighlight();
}

void ASkaldPlayerController::UpdateBattleHUDSelection() {
  if (!BattleHudWidget)
    return;

  BattleHudWidget->BindToFighter(SelectedFighter);
  if (SelectedFighter) {
    BattleHudWidget->SetSelectedFighterName(
        SkaldArmies::Name(SelectedFighter->GetFighterId()));
  } else {
    BattleHudWidget->SetSelectedFighterName(FText::GetEmpty());
  }
}

void ASkaldPlayerController::UpdateBattleHUDButtons() {
  if (!BattleHudWidget)
    return;

  bool bCanActivate = false;
  bool bAwaitingInitiative = false;
  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  UGridBattleManager *BattleManager =
      CachedGameInstance ? CachedGameInstance->GridBattleManager : nullptr;
  if (BattleManager) {
    bAwaitingInitiative = BattleManager->IsAwaitingInitiativeRoll();
  }

  if (!bAwaitingInitiative && SelectedFighter && !LockedActiveFighter &&
      IsFriendlyFighter(SelectedFighter)) {
    if (BattleManager) {
      bCanActivate = BattleManager->CanActivateFighter(SelectedFighter);
    } else if (!HasAuthority() && CachedGameState) {
      const bool bAttacker = SelectedFighter->bIsAttacker;
      bCanActivate = CachedGameState->GetReplicatedBattleRound() > 0 &&
          CachedGameState->GetBattleInitiativeWinner() != ESkaldFaction::None &&
          CachedGameState->IsBattleAttackerTurn() == bAttacker &&
          CachedGameState->GetRemainingActivations(bAttacker) > 0 &&
          SelectedFighter->IsAlive() && !SelectedFighter->HasActivatedThisRound();
    }
  }

  BattleHudWidget->SetActivateEnabled(bCanActivate);
  BattleHudWidget->SetActivateVisibility(bCanActivate);
  const bool bHasActiveFighter = LockedActiveFighter != nullptr;
  const bool bHasFriendlyActive =
      LockedActiveFighter && IsFriendlyFighter(LockedActiveFighter);
  const bool bActiveFighterSelected =
      bHasFriendlyActive && LockedActiveFighter == SelectedFighter;
  const bool bShouldShowActionButtons =
      bActiveFighterSelected && LockedActiveFighter &&
      LockedActiveFighter->ActionsRemaining > 0;
  BattleHudWidget->SetActionButtonsVisibility(bShouldShowActionButtons);
  BattleHudWidget->SetEndTurnVisibility(bHasFriendlyActive);
  BattleHudWidget->SetEndTurnEnabled(bHasFriendlyActive);
}

void ASkaldPlayerController::UpdateBattleRoundDisplay(
    int32 RoundNumber, ESkaldFaction InitiativeWinner) {
  if (!BattleHudWidget)
    return;

  const FText RoundText = RoundNumber > 0 ? FText::Format(
      NSLOCTEXT("Skald", "BattleRound", "Round {0}"), FText::AsNumber(RoundNumber)) :
      NSLOCTEXT("Skald", "BattlePreparationRound", "Preparation");

  FText InitiativeText;
  if (InitiativeWinner != ESkaldFaction::None) {
    if (const UEnum *FactionEnum = StaticEnum<ESkaldFaction>()) {
      const FText WinnerText =
          FactionEnum->GetDisplayNameTextByValue(static_cast<int64>(InitiativeWinner));
      InitiativeText = FText::Format(
          NSLOCTEXT("Skald", "BattleInitiative", "Initiative: {0}"),
          WinnerText);
    }
  }

  BattleHudWidget->SetRoundInfo(RoundNumber, RoundText, InitiativeText);
}

void ASkaldPlayerController::UpdateBattleTerritoryLabel() {
  if (!BattleHudWidget) {
    return;
  }

  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  FString TerritoryName;
  int32 TargetTerritoryId = 0;

  if (GI) {
    const FS_BattlePayload &Battle = GI->PendingBattle;
    TargetTerritoryId = Battle.TargetTerritoryID;
    if (!Battle.DefenderTerritoryName.IsEmpty()) {
      TerritoryName = Battle.DefenderTerritoryName;
    }
  }

  auto ResolveFromSnapshots = [&](const TArray<FS_Territory> &Snapshots) {
    if (TerritoryName.IsEmpty() && TargetTerritoryId > 0) {
      for (const FS_Territory &Snapshot : Snapshots) {
        if (Snapshot.TerritoryID == TargetTerritoryId &&
            !Snapshot.TerritoryName.IsEmpty()) {
          TerritoryName = Snapshot.TerritoryName;
          return true;
        }
      }
    }
    return false;
  };

  if (TerritoryName.IsEmpty() && TargetTerritoryId > 0 && GI) {
    const TArray<FS_Territory> &PendingSnapshot = GI->GetPendingTravelSnapshot();
    if (!ResolveFromSnapshots(PendingSnapshot)) {
      if (!ResolveFromSnapshots(GI->CachedWorldMapTerritories)) {
        ResolveFromSnapshots(GI->GetTravelState().CachedTerritories);
      }
    }
  }

  BattleHudWidget->SetTerritoryName(TerritoryName.IsEmpty()
                                        ? FText::GetEmpty()
                                        : FText::FromString(TerritoryName));
}

void ASkaldPlayerController::UpdateBattlePlayersTurnDisplay() {
  if (!BattleHudWidget)
    return;

  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  UpdateBattleTerritoryLabel();

  if (!GI) {
    BattleHudWidget->SetPlayersTurnLabel(FText::GetEmpty());
    return;
  }

  bool bAttackerTurn = true;
  bool bWaitingForInitiative = true;
  ASkaldGameState* GameState = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
  if (HasAuthority() && GI->GridBattleManager) {
    bWaitingForInitiative = GI->GridBattleManager->IsAwaitingInitiativeRoll() ||
                            GI->GridBattleManager->GetInitiativeWinner() == ESkaldFaction::None;
    bAttackerTurn = GI->GridBattleManager->IsAttackerTurn();
  } else if (GameState && GameState->GetReplicatedBattleRound() > 0) {
    bWaitingForInitiative =
        GameState->GetBattleInitiativeWinner() == ESkaldFaction::None;
    bAttackerTurn = GameState->IsBattleAttackerTurn();
  } else if (const AFighterPawn* Active = LockedActiveFighter.Get();
             IsValid(Active) && Active->IsAlive() && Active->IsCurrentlyActive()) {
    bWaitingForInitiative = false;
    bAttackerTurn = Active->bIsAttacker;
  }

  if (bWaitingForInitiative) {
    BattleHudWidget->SetPlayersTurnLabel(
        NSLOCTEXT("Skald", "BattleWaitingForInitiative",
                  "Waiting for initiative"));
    return;
  }

  const FS_BattlePayload &Battle = GameState && GameState->GetActiveBattlePayload().AttackerPlayerID > 0 &&
      GameState->GetActiveBattlePayload().DefenderPlayerID > 0
      ? GameState->GetActiveBattlePayload() : GI->PendingBattle;
  FString PlayerName =
      bAttackerTurn ? Battle.AttackerDisplayName : Battle.DefenderDisplayName;
  const int32 PlayerId =
      bAttackerTurn ? Battle.AttackerPlayerID : Battle.DefenderPlayerID;

  if (PlayerName.IsEmpty()) {
    if (GameState) {
      if (ASkaldPlayerState *PS = GameState->GetPlayerById(PlayerId)) {
        PlayerName =
            ResolvePlayerName(PS, TEXT("BattleHUD_PlayerTurnDisplay"));
      }
    }
  }

  if (PlayerName.IsEmpty()) {
    PlayerName = bAttackerTurn ? TEXT("Attackers") : TEXT("Defenders");
  }

  const FText Label = PlayerName.IsEmpty()
                           ? FText::GetEmpty()
                           : FText::Format(
                                 NSLOCTEXT("Skald", "BattlePlayersTurnLabel",
                                           "{0}'s Turn"),
                                 FText::FromString(PlayerName));
  const bool bLocalSide = bAttackerTurn ? bControlsAttackerSide : bControlsDefenderSide;
  BattleHudWidget->SetPlayersTurnLabel(bLocalSide
      ? NSLOCTEXT("Skald","TacticalLocalTurn","YOUR TURN") : Label);
}

void ASkaldPlayerController::PlayAttackFeedback(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollResult &Result) {
  if (!Defender) {
    return;
  }

  if (Result.DiceOutcomes.Num() > 0) {
    // Dice resolution will trigger individual outcome feedback; no aggregate
    // cue is necessary here to avoid double-playing effects.
    return;
  }

  FDiceRollOutcome SyntheticOutcome;
  SyntheticOutcome.bHit = Result.TotalDamage > 0;
  SyntheticOutcome.bCritical = Result.CriticalHitCount > 0;
  if (Attacker) {
    Attacker->TriggerAttackPresentationFX(Defender);
  }
  PlayDiceOutcomeFeedback(Attacker, Defender, SyntheticOutcome);
}

void ASkaldPlayerController::PlayDiceOutcomeFeedback(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollOutcome &Outcome) {
  if (!Defender) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  const FVector ImpactLocation =
      Defender->GetActorLocation() + FVector(0.f, 0.f, 120.f);
  const FRotator ImpactRotation = Attacker
                                      ? (Defender->GetActorLocation() -
                                         Attacker->GetActorLocation())
                                            .Rotation()
                                      : FRotator::ZeroRotator;

  if (Outcome.RollValue == 6) {
    USoundBase *NaturalSixSound = nullptr;
    UNiagaraSystem *NaturalSixEffect = nullptr;
    if (Attacker && Attacker->Faction != ESkaldFaction::None) {
      if (USoundBase **FactionSound =
              NaturalSixFactionSounds.Find(Attacker->Faction)) {
        NaturalSixSound = *FactionSound;
      }
      if (UNiagaraSystem **FactionEffect =
              NaturalSixFactionEffects.Find(Attacker->Faction)) {
        NaturalSixEffect = *FactionEffect;
      }
    }

    if (!NaturalSixSound) {
      NaturalSixSound = DefaultNaturalSixSound;
    }

    if (!NaturalSixEffect) {
      NaturalSixEffect = DefaultNaturalSixEffect;
    }

    if (NaturalSixEffect) {
      UNiagaraFunctionLibrary::SpawnSystemAtLocation(
          World, NaturalSixEffect, ImpactLocation, ImpactRotation);
    }

    if (UNiagaraSystem *NaturalSixDecalEffect =
            ResolveNaturalSixDecalEffect(Attacker ? Attacker->Faction
                                                  : ESkaldFaction::None)) {
      FVector DecalLocation = Defender->GetActorLocation();
      if (UGridOverlayComponent *Grid = Defender->GetGrid()) {
        const FIntPoint AnchorCell = Defender->GetCurrentCell();
        DecalLocation = Grid->GridToWorld(AnchorCell);
      }
      DecalLocation.Z += NaturalSixDecalHeightOffset;
      SpawnTimedNiagaraSystem(NaturalSixDecalEffect, DecalLocation,
                              NaturalSixDecalLifetimeSeconds,
                              NaturalSixDecalScale);
    }

    if (NaturalSixSound) {
      UGameplayStatics::PlaySoundAtLocation(this, NaturalSixSound,
                                            ImpactLocation);
    }
  }

  if (Outcome.bHit) {
    if (HitImpactEffect) {
      UNiagaraFunctionLibrary::SpawnSystemAtLocation(
          World, HitImpactEffect, ImpactLocation, ImpactRotation);
    }
    if (UNiagaraSystem *HitDecalEffect =
            ResolveHitDecalEffect(Defender ? Defender->Faction
                                           : ESkaldFaction::None)) {
      FVector DecalLocation = Defender->GetActorLocation();
      if (UGridOverlayComponent *Grid = Defender->GetGrid()) {
        const FIntPoint AnchorCell = Defender->GetCurrentCell();
        DecalLocation = Grid->GridToWorld(AnchorCell);
      }
      DecalLocation.Z += HitDecalHeightOffset;
      SpawnTimedNiagaraSystem(HitDecalEffect, DecalLocation,
                              HitDecalLifetimeSeconds, HitDecalScale);
    }
    if (HitImpactSound) {
      UGameplayStatics::PlaySoundAtLocation(this, HitImpactSound,
                                            ImpactLocation);
    }
  } else {
    if (MissImpactEffect) {
      UNiagaraFunctionLibrary::SpawnSystemAtLocation(
          World, MissImpactEffect, ImpactLocation, ImpactRotation);
    }
    if (MissImpactSound) {
      UGameplayStatics::PlaySoundAtLocation(this, MissImpactSound,
                                            ImpactLocation);
    }
  }
}

void ASkaldPlayerController::TriggerFighterDeathFeedback(AFighterPawn *Fighter) {
  if (!Fighter) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  if (UNiagaraSystem *DeathEffect =
          ResolveFighterDeathEffect(Fighter->Faction)) {
    const FVector EffectLocation =
        Fighter->GetActorLocation() +
        FVector(0.f, 0.f, FighterDeathEffectHeightOffset);
    const FRotator EffectRotation = Fighter->GetActorRotation();
    UNiagaraFunctionLibrary::SpawnSystemAtLocation(
        World, DeathEffect, EffectLocation, EffectRotation);
  }

  if (UNiagaraSystem *SplatterEffect =
          ResolveFighterDeathSplatterEffect(Fighter->Faction)) {
    FVector SplatterLocation = Fighter->GetActorLocation();
    if (UGridOverlayComponent *Grid = Fighter->GetGrid()) {
      const FIntPoint AnchorCell = Fighter->GetCurrentCell();
      SplatterLocation = Grid->GridToWorld(AnchorCell);
    }
    SplatterLocation.Z += FighterDeathSplatterHeightOffset;
    SpawnTimedNiagaraSystem(SplatterEffect, SplatterLocation,
                            FighterDeathSplatterLifetimeSeconds,
                            FighterDeathSplatterScale);
  }
}

UNiagaraSystem *
ASkaldPlayerController::ResolveFighterDeathEffect(ESkaldFaction Faction) const {
  if (Faction != ESkaldFaction::None) {
    if (UNiagaraSystem *const *FactionEffect =
            FighterDeathFactionEffects.Find(Faction)) {
      if (*FactionEffect) {
        return *FactionEffect;
      }
    }
  }

  return DefaultFighterDeathEffect;
}

UNiagaraSystem *ASkaldPlayerController::ResolveFighterDeathSplatterEffect(
    ESkaldFaction Faction) const {
  if (Faction != ESkaldFaction::None) {
    if (UNiagaraSystem *const *FactionEffect =
            FighterDeathSplatterFactionEffects.Find(Faction)) {
      if (*FactionEffect) {
        return *FactionEffect;
      }
    }
  }

  return DefaultFighterDeathSplatterEffect;
}

UNiagaraSystem *
ASkaldPlayerController::ResolveHitDecalEffect(ESkaldFaction Faction) const {
  if (Faction != ESkaldFaction::None) {
    if (UNiagaraSystem *const *FactionEffect =
            HitDecalFactionEffects.Find(Faction)) {
      if (*FactionEffect) {
        return *FactionEffect;
      }
    }
  }

  return DefaultHitDecalEffect;
}

UNiagaraSystem *ASkaldPlayerController::ResolveNaturalSixDecalEffect(
    ESkaldFaction Faction) const {
  if (Faction != ESkaldFaction::None) {
    if (UNiagaraSystem *const *FactionEffect =
            NaturalSixDecalFactionEffects.Find(Faction)) {
      if (*FactionEffect) {
        return *FactionEffect;
      }
    }
  }

  return DefaultNaturalSixDecalEffect;
}

void ASkaldPlayerController::SpawnTimedNiagaraSystem(UNiagaraSystem *Effect,
                                                     const FVector &Location,
                                                     float LifetimeSeconds,
                                                     const FVector &Scale) {
  if (!Effect || LifetimeSeconds <= 0.f) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  UNiagaraComponent *NiagaraComponent =
      UNiagaraFunctionLibrary::SpawnSystemAtLocation(
          World, Effect, Location, FRotator::ZeroRotator, Scale,
          /*bAutoDestroy=*/false, /*bAutoActivate=*/true,
          ENCPoolMethod::ManualRelease);
  if (!NiagaraComponent) {
    return;
  }

  NiagaraComponent->SetAutoDestroy(false);

  const TWeakObjectPtr<UNiagaraComponent> ComponentPtr(NiagaraComponent);

  FTimerDelegate CleanupDelegate;
  CleanupDelegate.BindLambda([ComponentPtr]() {
    if (UNiagaraComponent *Component = ComponentPtr.Get()) {
      Component->Deactivate();
      Component->DestroyComponent();
    }
  });

  FTimerHandle CleanupHandle;
  World->GetTimerManager().SetTimer(CleanupHandle, CleanupDelegate,
                                    LifetimeSeconds, false);
}

ASkaldPlayerController::FPendingDiceFeedbackState *
ASkaldPlayerController::FindPendingDiceFeedbackState(AFighterPawn *Attacker,
                                                     AFighterPawn *Defender) {
  for (int32 Index = 0; Index < PendingDiceFeedbackStates.Num();) {
    FPendingDiceFeedbackState &State = PendingDiceFeedbackStates[Index];
    AFighterPawn *StateAttacker = State.Attacker.Get();
    AFighterPawn *StateDefender = State.Defender.Get();

    if (!StateDefender) {
      PendingDiceFeedbackStates.RemoveAt(Index);
      continue;
    }

    const bool bAttackerMatches =
        (!Attacker && !StateAttacker) || StateAttacker == Attacker ||
        !StateAttacker;
    const bool bDefenderMatches =
        (!Defender && !StateDefender) || StateDefender == Defender;
    if (bAttackerMatches && bDefenderMatches) {
      return &State;
    }

    ++Index;
  }

  return nullptr;
}

void ASkaldPlayerController::RemovePendingDiceFeedbackState(
    AFighterPawn *Attacker, AFighterPawn *Defender) {
  for (int32 Index = 0; Index < PendingDiceFeedbackStates.Num(); ++Index) {
    FPendingDiceFeedbackState &State = PendingDiceFeedbackStates[Index];
    AFighterPawn *StateAttacker = State.Attacker.Get();
    AFighterPawn *StateDefender = State.Defender.Get();
    if (!StateDefender) {
      PendingDiceFeedbackStates.RemoveAt(Index);
      --Index;
      continue;
    }

    const bool bAttackerMatches =
        (!Attacker && !StateAttacker) || StateAttacker == Attacker ||
        !StateAttacker;
    const bool bDefenderMatches =
        (!Defender && !StateDefender) || StateDefender == Defender;

    if (bAttackerMatches && bDefenderMatches) {
      PendingDiceFeedbackStates.RemoveAt(Index);
      return;
    }

    if (!StateAttacker && !StateDefender) {
      PendingDiceFeedbackStates.RemoveAt(Index);
      --Index;
    }
  }
}

void ASkaldPlayerController::TriggerHighStakesCritFeedback(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollResult &Result) {
  if (!Result.bHighStakesCritical || !Defender) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World) {
    return;
  }

  UNiagaraSystem *ResolvedEffect = nullptr;
  USoundBase *ResolvedSound = nullptr;
  if (Result.HighStakesFaction != ESkaldFaction::None) {
    if (UNiagaraSystem **FactionEffect =
            HighStakesCriticalFactionEffects.Find(Result.HighStakesFaction)) {
      ResolvedEffect = *FactionEffect;
    }
    if (USoundBase **FactionSound =
            HighStakesCriticalFactionSounds.Find(Result.HighStakesFaction)) {
      ResolvedSound = *FactionSound;
    }
  }

  if (!ResolvedEffect) {
    ResolvedEffect = DefaultHighStakesCriticalEffect;
  }

  if (!ResolvedSound) {
    ResolvedSound = DefaultHighStakesCriticalSound;
  }

  if (!ResolvedEffect && !ResolvedSound) {
    return;
  }

  const FVector EffectLocation =
      Defender->GetActorLocation() + FVector(0.f, 0.f, 160.f);
  const FRotator EffectRotation = Attacker
                                      ? (Defender->GetActorLocation() -
                                         Attacker->GetActorLocation())
                                            .Rotation()
                                      : FRotator::ZeroRotator;

  if (ResolvedEffect) {
    UNiagaraFunctionLibrary::SpawnSystemAtLocation(
        World, ResolvedEffect, EffectLocation, EffectRotation);
  }

  if (ResolvedSound) {
    UGameplayStatics::PlaySoundAtLocation(this, ResolvedSound,
                                          EffectLocation);
  }
}

FText ASkaldPlayerController::GetStrategicWaitText() const {
  const ASkaldGameState* State = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
  const USkaldGameInstance* Game = GetGameInstance<USkaldGameInstance>();
  if ((State && State->HasTerminalMatchResult()) || (Game && Game->HasTerminalMatchResult())) {
    return NSLOCTEXT("SkaldStatus", "MatchCompleted", "Match completed");
  }
  if (!State) {
    return NSLOCTEXT("SkaldStatus", "WaitingForMatch", "Waiting for match state");
  }
  const FSkaldBattleReadyState& Ready = State->GetPendingBattleReady();
  if (Ready.AttackerPlayerID > 0 && Ready.DefenderPlayerID > 0) {
    if (!Ready.bAttackerReady && !Ready.bDefenderReady) {
      return NSLOCTEXT("SkaldStatus", "WaitingForBoth", "Waiting for attacker and defender");
    }
    if (!Ready.bAttackerReady) {
      return NSLOCTEXT("SkaldStatus", "WaitingForAttacker", "Waiting for attacker");
    }
    if (!Ready.bDefenderReady) {
      return NSLOCTEXT("SkaldStatus", "WaitingForDefender", "Waiting for defender");
    }
    return NSLOCTEXT("SkaldStatus", "PreparingBattle", "Preparing battle");
  }
  if (bAwaitingBattleResultCloseAck || (TurnManager && TurnManager->IsAwaitingBattleResultAcknowledgement())) {
    return NSLOCTEXT("SkaldStatus", "ReviewingResults", "Waiting for battle result acknowledgement");
  }
  if (Game && (Game->bIsInBattleMap || Game->IsTravelPending())) {
    return NSLOCTEXT("SkaldStatus", "BattleTransition", "Battle or overworld transition in progress");
  }
  const ASkaldPlayerState* Local = GetPlayerState<ASkaldPlayerState>();
  if (Local && State->ActivePlayerId == Local->GetStablePlayerId()) {
    return NSLOCTEXT("SkaldStatus", "YourTurn", "Your turn");
  }
  if (const ASkaldPlayerState* Active = State->GetPlayerById(State->ActivePlayerId)) {
    return FText::Format(NSLOCTEXT("SkaldStatus", "OtherTurn", "{0}'s turn"),
                         FText::FromString(Active->GetResolvedPlayerName()));
  }
  return NSLOCTEXT("SkaldStatus", "WaitingForTurn", "Waiting for the active player");
}

TArray<FSkaldCombatHistoryEntry> ASkaldPlayerController::GetObservedCombatHistory() const {
  const USkaldGameInstance* Game = GetGameInstance<USkaldGameInstance>();
  if (!Game || !Game->bIsInBattleMap || CombatHistory.IsEmpty() ||
      CombatHistory.Last().BattleId != Game->GetTravelSessionToken()) {
    return {};
  }
  return CombatHistory;
}

void ASkaldPlayerController::HandleAttackResolved(AFighterPawn *Attacker,
                                                  AFighterPawn *Defender,
                                                  const FDiceRollResult &Result) {
  if (HasAuthority() && IsLocalController() && Attacker && Defender) {
    if (const USkaldGameInstance* Game = GetGameInstance<USkaldGameInstance>()) {
      const FString BattleId = Game->GetTravelSessionToken();
      if (!CombatHistory.IsEmpty() && CombatHistory.Last().BattleId != BattleId) {
        CombatHistory.Reset();
      }
      constexpr int32 HistoryLimit = 16;
      if (CombatHistory.Num() >= HistoryLimit) {
        CombatHistory.RemoveAt(0);
      }
      FSkaldCombatHistoryEntry& Entry = CombatHistory.AddDefaulted_GetRef();
      Entry.BattleId = BattleId;
      Entry.AttackerId = Attacker->GetFighterId();
      Entry.DefenderId = Defender->GetFighterId();
      Entry.Resolution = Result;
    }
  }
  PlayAttackFeedback(Attacker, Defender, Result);

  if (IsLocalController() && bAutoPresentDiceRolls &&
      Result.DiceOutcomes.Num() > 0) {
    if (PendingManualSequence.bActive) {
      PendingManualSequence.Defender = Defender;
      PendingManualSequence.Result = Result;
      PendingManualSequence.bHasResult = true;
      TryCompleteManualDiceSequence();
      return;
    }

    if (Result.bResolvedFromPhysicalRoll) {
      ProcessAttackResolutionPresentation(Attacker, Defender, Result);
      return;
    }

    StartAttackDiceSequence(Attacker, Defender, Result);
    return;
  }

  if (!Result.bResolvedFromPhysicalRoll) {
    TriggerAttackDicePresentation(Attacker, Defender, Result);
  }
  ProcessAttackResolutionPresentation(Attacker, Defender, Result);
}

void ASkaldPlayerController::ProcessAttackResolutionPresentation(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollResult &Result) {
  if (Defender) {
    FPendingDiceFeedbackState &FeedbackState =
        PendingDiceFeedbackStates.AddDefaulted_GetRef();
    FeedbackState.Attacker = Attacker;
    FeedbackState.Defender = Defender;
    FeedbackState.Result = Result;
    FeedbackState.SimulatedDefenderHealth = Result.StartingHealth;
    FeedbackState.NextRevealIndex = 0;
    FeedbackState.bTriggeredDeathFeedback = false;
    FeedbackState.bTriggeredHighStakesFeedback = false;
  }

  if (!BattleHudWidget) {
    if (MainHUD) {
      MainHUD->QueueDiceResolution(Attacker, Defender, Result);
    }
    return;
  }

  if (Defender) {
    Defender->HoldHealthDisplay(Result.StartingHealth);
  }

  // Only one HUD owns presentation. The overview is the fallback above.
  BattleHudWidget->QueueDiceResolution(Attacker, Defender, Result,
                                       /*bManualReveal*/ false);

  RefreshLockedInFighterList();
}

bool ASkaldPlayerController::BeginManualDiceSequence(AFighterPawn *Attacker) {
  if (!IsLocalController() || !bAutoPresentDiceRolls || !Attacker) {
    return false;
  }

  if (PendingManualSequence.bActive) return true;
  EnsureDiceManagerBindings();
  ResetManualDiceSequence();

  PendingManualSequence.bActive = true;
  PendingManualSequence.Attacker = Attacker;
  PendingManualSequence.Defender.Reset();
  PendingManualSequence.Result = FDiceRollResult();
  PendingManualSequence.bTriggerServerRoll = !HasAuthority();
  PendingManualSequence.bAwaitingRollId = false;
  PendingManualSequence.bAwaitingRollCompletion = false;
  PendingManualSequence.bHasResult = false;
  PendingManualSequence.bPendingResolutionDispatch = false;
  PendingManualSequence.ActiveRollId.Invalidate();

  StartManualRoll();
  return true;
}

void ASkaldPlayerController::StartManualRoll() {
  AFighterPawn *Attacker = PendingManualSequence.Attacker.Get();
  if (!Attacker) {
    ResetManualDiceSequence();
    return;
  }

  // Arm the listener before notifying AI. The acknowledgement can itself
  // synchronously start the roll on a listen server.
  PendingManualSequence.bAwaitingRollCompletion = true;
  PendingManualSequence.bAwaitingRollId = true;
  if (HasAuthority()) {
    Attacker->NotifyAIAttackPresentationReady();
  } else {
    ServerNotifyAIAttackOverviewComplete(Attacker);
  }
  if (PendingManualSequence.ActiveRollId.IsValid()) return;

  if (PendingManualSequence.bTriggerServerRoll) {
    ServerTriggerManualAttackRoll(Attacker);
  } else {
    Attacker->TriggerManualAttackRoll();
  }
}

void ASkaldPlayerController::HandleManualDiceCleanupFinished() {
  if (!PendingManualSequence.bActive) {
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(
        PendingManualSequence.CleanupDelayHandle);
  }

  PendingManualSequence.bPendingResolutionDispatch = true;
  TryCompleteManualDiceSequence();
}

void ASkaldPlayerController::HandleDiceRollStarted(const FGuid &RollId) {
  if (!IsLocalController() || !GetLocalPlayer()) return;
  TArray<AActor*> Actors;
  FVector Extent;
  bool bInitiative = false;
  auto *Manager = ResolveDiceManager();
  if (Manager && Manager->GetRollScene(RollId, Actors, Extent, bInitiative)) {
    if (bInitiative) bInitiativeRollPresentationShown = true;
    if (FApp::CanEverRender() && (bInitiative ? bAutoPresentInitiativeRolls : bAutoPresentDiceRolls)) {
      if (!DiceView) DiceView = CreateWidget<UPhysicalDiceView>(this);
      if (DiceView) {
        // Use the same viewport layer as the strategic and tactical HUDs.
        // Its higher Z order prevents the old roll prompt from covering the tray.
        if (!DiceView->IsInViewport()) DiceView->AddToViewport(42);
        DiceView->BeginRoll(RollId, Actors, Extent, bInitiative);
      }
    }
  }
  if (bInitiative) return;
  if (!PendingManualSequence.bActive || !PendingManualSequence.bAwaitingRollId) {
    return;
  }

  PendingManualSequence.ActiveRollId = RollId;
  PendingManualSequence.bAwaitingRollId = false;
}

void ASkaldPlayerController::TryCompleteManualDiceSequence() {
  if (!PendingManualSequence.bActive ||
      !PendingManualSequence.bPendingResolutionDispatch ||
      !PendingManualSequence.bHasResult) {
    return;
  }

  ProcessAttackResolutionPresentation(PendingManualSequence.Attacker.Get(),
                                      PendingManualSequence.Defender.Get(),
                                      PendingManualSequence.Result);
  ResetManualDiceSequence();
}

void ASkaldPlayerController::ResetManualDiceSequence() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(
        PendingManualSequence.CleanupDelayHandle);
  }

  PendingManualSequence = FPendingManualDiceSequence();
}

void ASkaldPlayerController::StartAttackDiceSequence(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollResult &Result) {
  ResetAttackDiceSequence();

  if (!IsLocalController() || !bAutoPresentDiceRolls ||
      Result.DiceOutcomes.Num() == 0) {
    TriggerAttackDicePresentation(Attacker, Defender, Result);
    ProcessAttackResolutionPresentation(Attacker, Defender, Result);
    return;
  }

  EnsureDiceManagerBindings();

  PendingAttackSequence.bActive = true;
  PendingAttackSequence.Attacker = Attacker;
  PendingAttackSequence.Defender = Defender;
  PendingAttackSequence.Result = Result;
  PendingAttackSequence.PhysicalRollResults.Reset();
  PendingAttackSequence.bHasPhysicalResults = false;
  PendingAttackSequence.AttackerSnapshot =
      Attacker ? Attacker->Stats : FFighterStats();
  PendingAttackSequence.DefenderSnapshot =
      Defender ? Defender->Stats : FFighterStats();
  PendingAttackSequence.DefenderSnapshot.Health = Result.StartingHealth;
  PendingAttackSequence.ActiveRollId = TriggerAttackDicePresentation(
      PendingAttackSequence.Attacker.Get(),
      PendingAttackSequence.Defender.Get(), PendingAttackSequence.Result);

  if (!PendingAttackSequence.ActiveRollId.IsValid()) {
    HandleAttackDiceCleanupFinished();
  }
}

void ASkaldPlayerController::HandlePhysicalDiceRollCompleted(
    const FGuid &RollId, const TArray<int32> &Results) {
  if (!IsLocalController()) return;
  // Remote bodies interpolate to the final server poses. Keep the confirmed
  // numerical outcome visible without freezing an in-flight client pose.
  if (DiceView) DiceView->Reveal(RollId, Results, !HasAuthority());
  if (PendingManualSequence.bActive &&
      PendingManualSequence.bAwaitingRollCompletion) {
    if (PendingManualSequence.ActiveRollId.IsValid() &&
        PendingManualSequence.ActiveRollId != RollId) {
      return;
    }

    PendingManualSequence.bAwaitingRollCompletion = false;
    PendingManualSequence.ActiveRollId.Invalidate();

    float CleanupDelay = 0.f;
    if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
      CleanupDelay = FMath::Min(.22f, DiceManager->GetCleanupDelay());
    }

    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().ClearTimer(
          PendingManualSequence.CleanupDelayHandle);

      if (CleanupDelay > KINDA_SMALL_NUMBER) {
        FTimerDelegate CleanupDelegate = FTimerDelegate::CreateUObject(
            this, &ASkaldPlayerController::HandleManualDiceCleanupFinished);
        World->GetTimerManager().SetTimer(
            PendingManualSequence.CleanupDelayHandle, CleanupDelegate,
            CleanupDelay, /*bLoop*/ false);
        return;
      }
    }

    HandleManualDiceCleanupFinished();
    return;
  }

  if (!PendingAttackSequence.bActive) {
    return;
  }

  if (!PendingAttackSequence.ActiveRollId.IsValid() ||
      PendingAttackSequence.ActiveRollId != RollId) {
    return;
  }

  PendingAttackSequence.ActiveRollId.Invalidate();
  PendingAttackSequence.PhysicalRollResults = Results;
  PendingAttackSequence.bHasPhysicalResults = Results.Num() > 0;

  float CleanupDelay = 0.f;
  if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
    CleanupDelay = FMath::Min(.22f, DiceManager->GetCleanupDelay());
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(
        PendingAttackSequence.CleanupDelayHandle);

    if (CleanupDelay > KINDA_SMALL_NUMBER) {
      FTimerDelegate CleanupDelegate = FTimerDelegate::CreateUObject(
          this, &ASkaldPlayerController::HandleAttackDiceCleanupFinished);
      World->GetTimerManager().SetTimer(
          PendingAttackSequence.CleanupDelayHandle, CleanupDelegate,
          CleanupDelay, /*bLoop*/ false);
      return;
    }
  }

  HandleAttackDiceCleanupFinished();
}

void ASkaldPlayerController::HandleAttackDiceCleanupFinished() {
  if (!PendingAttackSequence.bActive) {
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(
        PendingAttackSequence.CleanupDelayHandle);
  }

  CompletePendingAttackSequence();
}

void ASkaldPlayerController::CompletePendingAttackSequence() {
  if (!PendingAttackSequence.bActive) {
    return;
  }

  ApplyPendingPhysicalAttackResults();

  ProcessAttackResolutionPresentation(PendingAttackSequence.Attacker.Get(),
                                      PendingAttackSequence.Defender.Get(),
                                      PendingAttackSequence.Result);
  ResetAttackDiceSequence();
}

void ASkaldPlayerController::ResetAttackDiceSequence() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(
        PendingAttackSequence.CleanupDelayHandle);
  }

  PendingAttackSequence = FPendingAttackDiceSequence();
}

void ASkaldPlayerController::ApplyPendingPhysicalAttackResults() {
  if (!PendingAttackSequence.bActive ||
      !PendingAttackSequence.bHasPhysicalResults ||
      PendingAttackSequence.PhysicalRollResults.Num() == 0) {
    return;
  }

  AFighterPawn *AttackerPawn = PendingAttackSequence.Attacker.Get();
  if (!AttackerPawn) {
    PendingAttackSequence.bHasPhysicalResults = false;
    PendingAttackSequence.PhysicalRollResults.Reset();
    return;
  }

  FDiceRollResult UpdatedResult = PendingAttackSequence.Result;
  const int32 CriticalHitThreshold = AttackerPawn->GetCriticalHitThreshold();
  AFighterPawn::ApplyPhysicalRollResults(
      UpdatedResult, PendingAttackSequence.PhysicalRollResults,
      PendingAttackSequence.AttackerSnapshot,
      PendingAttackSequence.DefenderSnapshot, CriticalHitThreshold);

  UpdatedResult.HighStakesFaction =
      PendingAttackSequence.Result.HighStakesFaction;

  PendingAttackSequence.Result = UpdatedResult;
  PendingAttackSequence.bHasPhysicalResults = false;
  PendingAttackSequence.PhysicalRollResults.Reset();
}

void ASkaldPlayerController::EnsureDiceManagerBindings() {
  if (bDiceDelegatesBound) {
    return;
  }

  if (USkaldDiceManager *DiceManager = ResolveDiceManager()) {
    if (!DiceManager->OnDiceRollCompleted.IsAlreadyBound(
            this, &ASkaldPlayerController::HandlePhysicalDiceRollCompleted)) {
      DiceManager->OnDiceRollCompleted.AddDynamic(
          this, &ASkaldPlayerController::HandlePhysicalDiceRollCompleted);
    }
    if (!DiceManager->OnDiceRollStarted.IsAlreadyBound(
            this, &ASkaldPlayerController::HandleDiceRollStarted)) {
      DiceManager->OnDiceRollStarted.AddDynamic(
          this, &ASkaldPlayerController::HandleDiceRollStarted);
    }
    bDiceDelegatesBound = true;
  }
}

void ASkaldPlayerController::CacheStrategicInitiativeRollId(const FGuid &RollId) {
  if (!RollId.IsValid() || bIsBattleMap) {
    return;
  }

  PendingStrategicInitiativeRollId = RollId;
  EnsureDiceManagerBindings();
}

void ASkaldPlayerController::HandleDiceResolutionComplete(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollResult &Result) {
  if (Defender) {
    Defender->ReleaseHealthDisplayHold();
  }

  FPendingDiceFeedbackState *FeedbackState =
      Defender ? FindPendingDiceFeedbackState(Attacker, Defender) : nullptr;
  const bool bHasDiceOutcomes = Result.DiceOutcomes.Num() > 0;

  if (Defender && Result.StartingHealth > 0 && Result.EndingHealth <= 0) {
    const bool bDeathTriggered =
        FeedbackState && FeedbackState->bTriggeredDeathFeedback;
    if (!bHasDiceOutcomes || !bDeathTriggered) {
      TriggerFighterDeathFeedback(Defender);
      if (FeedbackState) {
        FeedbackState->bTriggeredDeathFeedback = true;
      }
    }
  }

  if (Result.bHighStakesCritical) {
    const bool bHighStakesTriggered =
        FeedbackState && FeedbackState->bTriggeredHighStakesFeedback;
    if (!bHasDiceOutcomes || !bHighStakesTriggered) {
      TriggerHighStakesCritFeedback(Attacker, Defender, Result);

      if (UWorld *World = GetWorld()) {
        if (ASkaldGameState *GameState =
                World->GetGameState<ASkaldGameState>()) {
          GameState->RequestTransientSlowdown(0.2f, 0.25f);
        }
      }

      if (FeedbackState) {
        FeedbackState->bTriggeredHighStakesFeedback = true;
      }
    }
  }

  if (Defender) {
    RemovePendingDiceFeedbackState(Attacker, Defender);
  }

  if (!BattleHudWidget) {
    return;
  }

  if (Attacker &&
      BattleHudWidget->GetManualAttackRollAttacker() == Attacker) {
    BattleHudWidget->ExitManualAttackRollPrompt();
  }

  {
    USkaldGameInstance *GI = CachedGameInstance;
    if (!GI) {
      GI = GetGameInstance<USkaldGameInstance>();
      CachedGameInstance = GI;
    }

    if (GI) {
      PendingPresentationBattleManager = GI->GridBattleManager;
    }
  }

  if (PendingPresentationBattleManager.IsValid()) {
    ++PendingAttackPresentationNotifications;
    TryDispatchPendingAttackPresentationNotifications();
  }
}

void ASkaldPlayerController::HandleDiceOutcomeRevealed(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollOutcome &Outcome, int32 RevealIndex) {
  if (Attacker) {
    Attacker->TriggerAttackPresentationFX(Defender);
  }
  PlayDiceOutcomeFeedback(Attacker, Defender, Outcome);

  if (Defender && Outcome.bHit) {
    Defender->PlayImpactFlashForDamage(Outcome.Damage);
  }

  if (Defender) {
    if (FPendingDiceFeedbackState *FeedbackState =
            FindPendingDiceFeedbackState(Attacker, Defender)) {
      const int32 HealthBefore = FeedbackState->SimulatedDefenderHealth;
      const int32 DamageApplied = Outcome.bHit
                                      ? FMath::Clamp(Outcome.Damage, 0,
                                                     FMath::Max(0, HealthBefore))
                                      : 0;
      const int32 HealthAfter =
          FMath::Max(0, HealthBefore - DamageApplied);
      const bool bOutcomeKillsDefender =
          HealthBefore > 0 && HealthAfter <= 0;

      if (bOutcomeKillsDefender &&
          !FeedbackState->bTriggeredDeathFeedback) {
        TriggerFighterDeathFeedback(Defender);
        FeedbackState->bTriggeredDeathFeedback = true;
      }

      if (bOutcomeKillsDefender && Outcome.bCritical &&
          FeedbackState->Result.bHighStakesCritical &&
          !FeedbackState->bTriggeredHighStakesFeedback) {
        TriggerHighStakesCritFeedback(Attacker, Defender,
                                      FeedbackState->Result);

        if (UWorld *World = GetWorld()) {
          if (ASkaldGameState *GameState =
                  World->GetGameState<ASkaldGameState>()) {
            GameState->RequestTransientSlowdown(0.2f, 0.25f);
          }
        }

        FeedbackState->bTriggeredHighStakesFeedback = true;
      }

      FeedbackState->SimulatedDefenderHealth = HealthAfter;
      FeedbackState->NextRevealIndex = RevealIndex + 1;
    }
  }

  if (!PlayerCameraManager) {
    return;
  }

  TSubclassOf<UCameraShakeBase> CameraShake = nullptr;
  float ShakeScale = 1.f;

  if (Outcome.bHit) {
    CameraShake = HitCameraShakeClass;
    ShakeScale = Outcome.bCritical ? 1.15f : 0.75f;
  } else {
    CameraShake = MissCameraShakeClass;
    ShakeScale = 0.45f;
  }

  if (const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings())
    ShakeScale *= FMath::Clamp(Prefs->CameraShakeScale,0.f,1.f);
  if (CameraShake && ShakeScale > 0.f) {
    PlayerCameraManager->StartCameraShake(CameraShake, ShakeScale);
  }
}

void ASkaldPlayerController::HandleAttackRejected(AFighterPawn *Attacker,
                                                  AFighterPawn *Defender,
                                                  const FText &Reason) {
  if (!IsFriendlyFighter(Attacker)) {
    return;
  }

  if (BattleHudWidget && Attacker &&
      BattleHudWidget->GetManualAttackRollAttacker() == Attacker) {
    BattleHudWidget->ExitManualAttackRollPrompt();
  }

  const FString ReasonString = Reason.ToString();
  if (ReasonString.IsEmpty()) {
    return;
  }

  NotifyActionError(ReasonString);
}

void ASkaldPlayerController::TryDispatchPendingAttackPresentationNotifications() {
  if (PendingAttackPresentationNotifications <= 0) {
    PendingAttackPresentationNotifications = 0;
    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().ClearTimer(BattlePresentationMonitorHandle);
    }
    return;
  }

  UGridBattleManager *BattleManager = PendingPresentationBattleManager.Get();
  if (!BattleManager) {
    PendingAttackPresentationNotifications = 0;
    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().ClearTimer(BattlePresentationMonitorHandle);
    }
    PendingPresentationBattleManager.Reset();
    return;
  }

  const bool bPresentationActive =
      BattleHudWidget && BattleHudWidget->IsCombatPresentationActive();

  if (bPresentationActive) {
    if (UWorld *World = GetWorld()) {
      FTimerManager &TimerManager = World->GetTimerManager();
      if (!TimerManager.IsTimerActive(BattlePresentationMonitorHandle)) {
        TimerManager.SetTimer(BattlePresentationMonitorHandle, this,
                              &ASkaldPlayerController::HandlePendingPresentationTimerTick,
                              0.05f, true);
      }
    }
    return;
  }

  BattleManager->NotifyAttackPresentationComplete();
  PendingAttackPresentationNotifications =
      FMath::Max(0, PendingAttackPresentationNotifications - 1);

  if (PendingAttackPresentationNotifications > 0) {
    TryDispatchPendingAttackPresentationNotifications();
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(BattlePresentationMonitorHandle);
  }

  PendingPresentationBattleManager.Reset();
}

void ASkaldPlayerController::HandlePendingPresentationTimerTick() {
  TryDispatchPendingAttackPresentationNotifications();
}

void ASkaldPlayerController::EnsureDiceWidgets() {
  if (!CanCreateLocalUIWidget()) {
    return;
  }

  ULocalPlayer *LocalPlayer = GetLocalPlayer();
  if (!LocalPlayer || Player != LocalPlayer) {
    UE_LOG(LogSkald, Verbose,
           TEXT("EnsureDiceWidgets: skipping widget creation for controller without attached local player (%s)."),
           *GetNameSafe(this));
    return;
  }

  const bool bShouldSpawnOverlay = bAutoPresentDiceRolls || bAutoPresentInitiativeRolls;
  if (bShouldSpawnOverlay && !DiceOverlayWidget && DiceOverlayWidgetClass) {
    LogWidgetCreationContext(this, TEXT("EnsureDiceWidgets.Overlay"));
    DiceOverlayWidget = CreateWidget<USkaldDiceOverlayWidget>(this, DiceOverlayWidgetClass);
    if (DiceOverlayWidget) {
      DiceOverlayWidget->AddToViewport(32);
      DiceOverlayWidget->SetVisibility(ESlateVisibility::Collapsed);
    }
  }

  if (bAutoPresentInitiativeRolls && !DiceResultWidget && DiceResultWidgetClass) {
    LogWidgetCreationContext(this, TEXT("EnsureDiceWidgets.Result"));
    DiceResultWidget = CreateWidget<USkaldDiceResultWidget>(this, DiceResultWidgetClass);
    if (DiceResultWidget) {
      DiceResultWidget->AddToViewport(33);
      DiceResultWidget->SetVisibility(ESlateVisibility::Collapsed);
    }
  }
}

USkaldDiceManager *ASkaldPlayerController::ResolveDiceManager() {
  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  return GI ? GI->GetSubsystem<USkaldDiceManager>() : nullptr;
}

FLinearColor ASkaldPlayerController::ResolveFactionColor(ESkaldFaction Faction) {
  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  return GI ? GI->GetFactionColor(Faction)
            : USkaldGameInstance::GetDefaultFactionColor(Faction);
}

FLinearColor ASkaldPlayerController::ResolveBattleFactionColor(bool bAttackerSide) {
  USkaldGameInstance *GI = CachedGameInstance;
  if (!GI) {
    GI = GetGameInstance<USkaldGameInstance>();
    CachedGameInstance = GI;
  }

  if (!GI) {
    return USkaldGameInstance::GetDefaultFactionColor(ESkaldFaction::None);
  }

  const FS_BattlePayload &Battle = GI->PendingBattle;
  const ESkaldFaction Faction =
      bAttackerSide ? Battle.AttackerFaction : Battle.DefenderFaction;
  return GI->GetFactionColor(Faction);
}

FGuid ASkaldPlayerController::TriggerAttackDicePresentation(
    AFighterPawn *Attacker, AFighterPawn *Defender,
    const FDiceRollResult &Result) {
  if (!IsLocalController() || !bAutoPresentDiceRolls) {
    return FGuid();
  }

  if (Result.DiceOutcomes.Num() == 0) {
    return FGuid();
  }

  EnsureDiceWidgets();

  USkaldDiceManager *DiceManager = ResolveDiceManager();
  if (!DiceManager) {
    return FGuid();
  }

  const bool bFriendlyAttack = Attacker ? IsFriendlyFighter(Attacker) : true;

  TArray<int32> PlayerResults;
  TArray<int32> EnemyResults;
  PlayerResults.Reserve(Result.DiceOutcomes.Num());
  EnemyResults.Reserve(Result.DiceOutcomes.Num());

  const FLinearColor AttackerColor = Attacker
                                         ? ResolveFactionColor(Attacker->Faction)
                                         : ResolveBattleFactionColor(true);
  const FLinearColor DefenderColor = Defender
                                         ? ResolveFactionColor(Defender->Faction)
                                         : ResolveBattleFactionColor(false);

  for (const FDiceRollOutcome &Outcome : Result.DiceOutcomes) {
    const int32 RollValue = FMath::Clamp(Outcome.RollValue, 1, 6);
    if (bFriendlyAttack) {
      PlayerResults.Add(RollValue);
    } else {
      EnemyResults.Add(RollValue);
    }
  }

  if (PlayerResults.Num() == 0 && EnemyResults.Num() == 0) {
    return FGuid();
  }

  const FLinearColor PlayerTint = bFriendlyAttack ? AttackerColor : DefenderColor;
  const FLinearColor EnemyTint = bFriendlyAttack ? DefenderColor : AttackerColor;

  if (DiceOverlayWidget) {
    DiceOverlayWidget->SetPlayerTint(PlayerTint);
    DiceOverlayWidget->SetEnemyTint(EnemyTint);
  }

  FGuid RollId = DiceManager->PlayScriptedRoll(PlayerResults, EnemyResults, false,
                                               -1.f, PlayerTint, EnemyTint);

  if (DiceView && Attacker && Defender && RollId.IsValid()) {
    DiceView->Describe(RollId, AFighterPawn::HitTarget(Attacker->Stats, Defender->Stats,
        Attacker->GetCriticalHitThreshold()), 0, FString());
  }
  if (DiceOverlayWidget) {
    DiceOverlayWidget->SetOverlayMode(ESkaldDiceOverlayMode::Attack);
  }

  return RollId;
}

FGuid ASkaldPlayerController::TriggerInitiativeDicePresentation(int32 AttackerRoll, int32 DefenderRoll)
{
    if (!IsLocalController() || !bAutoPresentInitiativeRolls)
        return FGuid();

    // Prevent duplicate initiative visuals
    if (bInitiativeRollPresentationShown)
        return FGuid();

    bInitiativeRollPresentationShown = true;

    EnsureDiceWidgets();

    USkaldDiceManager* DiceManager = ResolveDiceManager();

    DetermineControlledBattleSide();

    const bool bPlayerIsAttacker = bControlsAttackerSide && !bControlsDefenderSide;
    const bool bPlayerIsDefender = bControlsDefenderSide && !bControlsAttackerSide;

    TArray<int32> PlayerResults;
    TArray<int32> EnemyResults;
    PlayerResults.Reserve(1);
    EnemyResults.Reserve(1);

    int32 PlayerResultValue = INDEX_NONE;
    int32 EnemyResultValue = INDEX_NONE;

    auto AppendValue = [&](int32 Value, bool bTreatAsPlayer)
        {
            if (Value <= 0)
                return;

            const int32 Clamped = FMath::Clamp(Value, 1, 6);
            if (bTreatAsPlayer)
            {
                PlayerResults.Add(Clamped);
                if (PlayerResultValue == INDEX_NONE)
                    PlayerResultValue = Clamped;
            }
            else
            {
                EnemyResults.Add(Clamped);
                if (EnemyResultValue == INDEX_NONE)
                    EnemyResultValue = Clamped;
            }
        };

    if (bPlayerIsAttacker)
    {
        AppendValue(AttackerRoll, true);
        AppendValue(DefenderRoll, false);
    }
    else if (bPlayerIsDefender)
    {
        AppendValue(DefenderRoll, true);
        AppendValue(AttackerRoll, false);
    }
    else
    {
        AppendValue(AttackerRoll, true);
        AppendValue(DefenderRoll, false);
    }

    FLinearColor PlayerTint = ResolveBattleFactionColor(true);
    FLinearColor EnemyTint = ResolveBattleFactionColor(false);
    if (bPlayerIsDefender)
    {
        PlayerTint = ResolveBattleFactionColor(false);
        EnemyTint = ResolveBattleFactionColor(true);
    }
    else if (bPlayerIsAttacker)
    {
        PlayerTint = ResolveBattleFactionColor(true);
        EnemyTint = ResolveBattleFactionColor(false);
    }

    if (DiceOverlayWidget)
    {
        DiceOverlayWidget->SetPlayerTint(PlayerTint);
        DiceOverlayWidget->SetEnemyTint(EnemyTint);
    }

    FGuid RollId;

    // Only clients show the dice physically.
    // The server just updates HUDs with results Â— no duplicate rolls.
    if (HasAuthority())
    {
        // Server: broadcast results (no visual roll)
        ShowInitiativeResults(PlayerResultValue, EnemyResultValue);
    }
    else if (DiceManager && (PlayerResults.Num() > 0 || EnemyResults.Num() > 0))
    {
        // Client: show physical dice roll and result
        RollId = DiceManager->PlayScriptedRoll(PlayerResults, EnemyResults, true, -1.f,
            PlayerTint, EnemyTint);
    }

    // The overlay can be safely set client-side
    if (DiceOverlayWidget)
    {
        DiceOverlayWidget->SetOverlayMode(ESkaldDiceOverlayMode::Initiative);
    }

    return RollId;
}

void ASkaldPlayerController::ShowInitiativeResults(int32 PlayerResult,
                                                   int32 EnemyResult) {
  if (!bAutoPresentInitiativeRolls) {
    return;
  }

  EnsureDiceWidgets();

  if (!DiceResultWidget) {
    return;
  }

  DetermineControlledBattleSide();
  const bool bPlayerIsAttacker = bControlsAttackerSide && !bControlsDefenderSide;
  const bool bPlayerIsDefender = bControlsDefenderSide && !bControlsAttackerSide;

  FLinearColor PlayerTint = ResolveBattleFactionColor(true);
  FLinearColor EnemyTint = ResolveBattleFactionColor(false);
  if (bPlayerIsDefender) {
    PlayerTint = ResolveBattleFactionColor(false);
    EnemyTint = ResolveBattleFactionColor(true);
  } else if (!bPlayerIsAttacker && !bPlayerIsDefender) {
    PlayerTint = ResolveBattleFactionColor(true);
    EnemyTint = ResolveBattleFactionColor(false);
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(InitiativeResultHideTimer);
  }

  DiceResultWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
  DiceResultWidget->SetResultColors(PlayerTint, EnemyTint);
  DiceResultWidget->ShowResults(PlayerResult, EnemyResult);

  if (InitiativeResultLingerSeconds > 0.f) {
    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().SetTimer(
          InitiativeResultHideTimer, this,
          &ASkaldPlayerController::HideInitiativeResults,
          InitiativeResultLingerSeconds, false);
    }
  }
}

void ASkaldPlayerController::HideInitiativeResults() {
  if (DiceResultWidget) {
    DiceResultWidget->SetVisibility(ESlateVisibility::Collapsed);
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(InitiativeResultHideTimer);
  }
}

int32 ASkaldPlayerController::ResolveStablePlayerId(
    const ASkaldPlayerState *InPlayerState) const {
  if (!InPlayerState) {
    return static_cast<int32>(INDEX_NONE);
  }

  const int32 AuthoritativeId = InPlayerState->GetAuthoritativePlayerId();
  if (AuthoritativeId > 0) {
    return AuthoritativeId;
  }

  return InPlayerState->GetStablePlayerId();
}

int32 ASkaldPlayerController::GetResolvedLocalPlayerId() const {
  if (const ASkaldPlayerState *LocalPlayerState =
          GetPlayerState<ASkaldPlayerState>()) {
    return ResolveStablePlayerId(LocalPlayerState);
  }

  return static_cast<int32>(INDEX_NONE);
}

bool ASkaldPlayerController::HasResolvedLocalPlayerId() const {
  return GetResolvedLocalPlayerId() != static_cast<int32>(INDEX_NONE);
}

bool ASkaldPlayerController::IsFriendlyFighter(const AFighterPawn *Fighter) const {
  if (!Fighter)
    return false;

  return Fighter->bIsAttacker ? bControlsAttackerSide : bControlsDefenderSide;
}

void ASkaldPlayerController::DetermineControlledBattleSide() {
  bControlsAttackerSide = false;
  bControlsDefenderSide = false;

  const ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (!PS)
    return;

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }
  if (!CachedGameInstance)
    return;

  FS_BattlePayload Battle = CachedGameInstance->PendingBattle;
  if (CachedGameState) {
    const FS_BattlePayload &ReplicatedBattle = CachedGameState->GetActiveBattlePayload();
    const bool bReplicatedBattleValid =
        ReplicatedBattle.AttackerPlayerID > 0 ||
        ReplicatedBattle.DefenderPlayerID > 0 ||
        ReplicatedBattle.AttackerFaction != ESkaldFaction::None ||
        ReplicatedBattle.DefenderFaction != ESkaldFaction::None ||
        !ReplicatedBattle.AttackerDisplayName.IsEmpty() ||
        !ReplicatedBattle.DefenderDisplayName.IsEmpty();
    if (bReplicatedBattleValid) {
      Battle = ReplicatedBattle;
    }
  }

  const int32 StablePlayerID = ResolveStablePlayerId(PS);
  const int32 RuntimePlayerID = PS->GetPlayerId();
  const int32 AuthoritativePlayerID = PS->GetAuthoritativePlayerId();

  auto MatchesPlayerId = [&](int32 CandidateId) {
    return CandidateId > 0 &&
           (CandidateId == StablePlayerID || CandidateId == RuntimePlayerID ||
            CandidateId == AuthoritativePlayerID);
  };

  if (MatchesPlayerId(Battle.AttackerPlayerID)) {
    bControlsAttackerSide = true;
  }
  if (MatchesPlayerId(Battle.DefenderPlayerID)) {
    bControlsDefenderSide = true;
  }

  FString PlayerName = PS->PlayerDisplayName;
  if (PlayerName.IsEmpty()) {
    PlayerName = PS->GetResolvedPlayerName(TEXT("DetermineControlledBattleSide"));
  }

  if (!PlayerName.IsEmpty() && !bControlsAttackerSide &&
      !bControlsDefenderSide) {
    const bool bDisplayNameMatchesAttacker =
        !Battle.AttackerDisplayName.IsEmpty() &&
        PlayerName.Equals(Battle.AttackerDisplayName, ESearchCase::IgnoreCase);
    const bool bDisplayNameMatchesDefender =
        !Battle.DefenderDisplayName.IsEmpty() &&
        PlayerName.Equals(Battle.DefenderDisplayName, ESearchCase::IgnoreCase);

    if (bDisplayNameMatchesAttacker != bDisplayNameMatchesDefender) {
      bControlsAttackerSide = bDisplayNameMatchesAttacker;
      bControlsDefenderSide = bDisplayNameMatchesDefender;
    }
  }

  if (!bControlsAttackerSide && !bControlsDefenderSide &&
      PS->Faction != ESkaldFaction::None) {
    const bool bFactionMatchesAttacker = Battle.AttackerFaction == PS->Faction;
    const bool bFactionMatchesDefender = Battle.DefenderFaction == PS->Faction;
    if (bFactionMatchesAttacker != bFactionMatchesDefender) {
      bControlsAttackerSide = bFactionMatchesAttacker;
      bControlsDefenderSide = bFactionMatchesDefender;
    }
  }
}

void ASkaldPlayerController::HandlePlayerIdUpdated() {
  DetermineControlledBattleSide();
  UpdateBattleHUDButtons();
  RefreshLockedInFighterList();

  // Stable player IDs drive replicated turn ownership. When the local ID
  // changes, immediately resync the HUD and input state instead of waiting
  // for the next phase or active-player replication tick.
  if (IsLocalController()) {
    RefreshTurnDataFromState();
    HandleReplicatedTurnOwnership();
  }

  if (IsLocalController()) {
    const bool bRefreshedSelection = RefreshLocalTerritorySelection();
    if (!bRefreshedSelection) {
      if (!CachedWorldMap.IsValid()) {
        bPendingLocalSelectionRefresh = true;
        TryBindWorldMap();
      }
    } else {
      bPendingLocalSelectionRefresh = false;
    }
  }
}

void ASkaldPlayerController::PresentCachedReport() {
  if (!CachedBattleResultDisplayData.bValid || !IsLocalController() || !GetLocalPlayer()) return;
  ReportRetryDelay = .25f;
  if (DiceView) DiceView->Stop();
  const bool bShown = ShowBattleResultWidget(CachedBattleResultDisplayData);
  bPendingOverworldBattleResults = !bShown;
  bAwaitingBattleResultCloseAck = bShown;
}

void ASkaldPlayerController::ClientPresentBattleReport_Implementation(
    const FS_BattlePayload &Report, int32 WinnerId, int32 AttackLosses,
    int32 DefenceLosses, int32 Garrison, bool bCaptured) {
  if (!IsLocalController() || !GetLocalPlayer()) return;
  auto *GS = GetWorld()->GetGameState<ASkaldGameState>();
  const int32 LocalId = ResolveStablePlayerId(GetPlayerState<ASkaldPlayerState>());
  const bool Attacking = LocalId != INDEX_NONE && LocalId == Report.AttackerPlayerID;
  const bool Defending = LocalId != INDEX_NONE && LocalId == Report.DefenderPlayerID;
  const auto Name = [GS](int32 Id, const FString &Fallback, const TCHAR *FallbackRole) {
    if (GS) {
      if (auto *PS = GS->GetPlayerByStableId(Id)) {
        const FString Display = PS->GetResolvedPlayerName(TEXT("BattleReport"));
        if (!Display.IsEmpty()) return FText::FromString(Display);
      }
    }
    return FText::FromString(Fallback.IsEmpty() ? FString(FallbackRole) : Fallback);
  };
  const auto Faction = [GS](int32 Id, ESkaldFaction Value) {
    if (GS && Value == ESkaldFaction::None) {
      if (auto *PS = GS->GetPlayerByStableId(Id)) Value = PS->Faction;
    }
    return Value == ESkaldFaction::None ? FText::GetEmpty() :
        StaticEnum<ESkaldFaction>()->GetDisplayNameTextByValue(int64(Value));
  };
  const FText A = Name(Report.AttackerPlayerID, Report.AttackerDisplayName, TEXT("Attacker"));
  const FText D = Name(Report.DefenderPlayerID, Report.DefenderDisplayName, TEXT("Defender"));
  const FText AF = Faction(Report.AttackerPlayerID, Report.AttackerFaction);
  const FText DF = Faction(Report.DefenderPlayerID, Report.DefenderFaction);
  FBattleResultDisplayData Data;
  Data.bValid = true;
  Data.bObserver = !Attacking && !Defending;
  Data.bPlayerWasAttacker = !Defending;
  Data.bPlayerWon = !Data.bObserver && WinnerId != INDEX_NONE && LocalId == WinnerId;
  Data.bPlayerLost = !Data.bObserver && WinnerId != INDEX_NONE && LocalId != WinnerId;
  Data.PlayerNameText = Defending ? D : A;
  Data.EnemyNameText = Defending ? A : D;
  Data.PlayerFactionText = Defending ? DF : AF;
  Data.EnemyFactionText = Defending ? AF : DF;
  Data.AttackerCasualties = AttackLosses;
  Data.DefenderCasualties = DefenceLosses;
  Data.AttackerCommitted = Report.ArmyCountSent;
  Data.DefenderCommitted = Report.DefenderArmyCount;
  Data.Territory = FText::FromString(Report.DefenderTerritoryName);
  if (Report.bRevolt && (bCaptured || WinnerId == INDEX_NONE)) {
    Data.Disposition = FText::Format(NSLOCTEXT("Report", "RevolutionaryNeutral",
        "The territory became neutral. Troop points   {0}"), FText::AsNumber(Garrison));
  } else if (Report.bNeutralDefence && !bCaptured) {
    Data.Disposition = FText::Format(NSLOCTEXT("Report", "NeutralHeld",
        "The territory remains neutral. Troop points   {0}"), FText::AsNumber(Garrison));
  } else {
    Data.Disposition = FText::Format(bCaptured ?
        NSLOCTEXT("Report", "Captured", "{0} captured the territory. Garrison   {1}") :
        NSLOCTEXT("Report", "Held", "{0} retained the territory. Garrison   {1}"),
        bCaptured ? A : D, FText::AsNumber(Garrison));
  }
  if (WinnerId==INDEX_NONE && !Garrison) Data.Disposition=FText::FromString(TEXT("Unoccupied neutral territory"));
  if (!Report.Settlement.IsEmpty())
    Data.Disposition=FText::FromString(Data.Disposition.ToString()+Report.Settlement);
  CachedBattleResultDisplayData = Data;
  PresentCachedReport();
}

void ASkaldPlayerController::HandleBattleEnded(ESkaldFaction WinningFaction,
                                               int32 AttackerCasualties,
                                               int32 DefenderCasualties) {
  CancelCommandMode();
  SelectedFighter = nullptr;
  LockedActiveFighter = nullptr;
  LastLocalInitiativeRoll = 0;
  CachedBattleManager.Reset();
  bControlsAttackerSide = false;
  bControlsDefenderSide = false;
  LastStrategicInitiativeSoundRound = INDEX_NONE;
  LastBattleInitiativeSoundRound = INDEX_NONE;
  LastBattleTurnSoundRound = INDEX_NONE;
  bLastBattleTurnSoundWasAttacker = false;
  LastBattleTurnSoundAvailableCount = INDEX_NONE;
  PendingDiceFeedbackStates.Reset();

  for (const TWeakObjectPtr<AFighterPawn> &TrackedFighter : ObservedFriendlyFighters) {
    if (AFighterPawn *Fighter = TrackedFighter.Get()) {
      Fighter->OnDestroyed.RemoveDynamic(
          this, &ASkaldPlayerController::HandleTrackedFighterDestroyed);
    }
  }
  ObservedFriendlyFighters.Reset();

  if (BattleHudWidget) {
    BattleHudWidget->RemoveFromParent();
    BattleHudWidget = nullptr;
  }

  UpdateLockedInActiveHighlight();
  UpdateLockedInSelectionHighlight();

  if (DiceView) DiceView->Stop();
  ResetManualDiceSequence();
  ResetAttackDiceSequence();
  // Campaign results come from the turn manager after budgets, losses and
  // ownership have been reconciled. Standalone arenas still need a local report.
  if (!IsLocalController() || !GetLocalPlayer() || CachedWorldMap.IsValid() ||
      (CachedGameInstance && CachedGameInstance->GetTravelState().bValid)) return;

  bool bPlayerWon = false;
  bool bPlayerLost = false;
  FLinearColor PlayerFactionColor = ResolveFactionColor(ESkaldFaction::None);

  const FText UnknownCommanderText =
      NSLOCTEXT("BattleResultWidget", "UnknownCommander", "Unknown Commander");
  const FText UnknownFactionText =
      NSLOCTEXT("BattleResultWidget", "UnknownFaction", "Unknown Faction");

  FText PlayerNameText = UnknownCommanderText;
  FText EnemyNameText = UnknownCommanderText;
  FText PlayerFactionText = UnknownFactionText;
  FText EnemyFactionText = UnknownFactionText;
  bool bPlayerWasAttacker = true;

  if (!CachedGameInstance) {
    CachedGameInstance = GetGameInstance<USkaldGameInstance>();
  }

  FS_BattlePayload BattleSnapshot;
  if (CachedGameInstance) {
    BattleSnapshot = CachedGameInstance->PendingBattle;
  }

  ASkaldPlayerState *PS = GetPlayerState<ASkaldPlayerState>();
  if (PS) {
    if (WinningFaction != ESkaldFaction::None && PS->Faction == WinningFaction) {
      bPlayerWon = true;
    } else if (WinningFaction != ESkaldFaction::None) {
      bPlayerLost = true;
    }

    PlayerFactionColor = ResolveFactionColor(PS->Faction);
  }

  const int32 PlayerId = ResolveStablePlayerId(PS);
  bool bWasAttacker = PlayerId != INDEX_NONE &&
                      PlayerId == BattleSnapshot.AttackerPlayerID;
  const bool bWasDefender = PlayerId != INDEX_NONE &&
                            PlayerId == BattleSnapshot.DefenderPlayerID;
  if (!bWasAttacker && !bWasDefender) {
    bWasAttacker = true;
  }
  bPlayerWasAttacker = bWasAttacker;

  ASkaldGameState *SkaldGameState = nullptr;
  if (UWorld *World = GetWorld()) {
    SkaldGameState = World->GetGameState<ASkaldGameState>();
  }

  ASkaldPlayerState *EnemyPS = nullptr;
  if (SkaldGameState) {
    const int32 EnemyPlayerId = bPlayerWasAttacker ? BattleSnapshot.DefenderPlayerID
                                                   : BattleSnapshot.AttackerPlayerID;
    if (EnemyPlayerId > 0) {
      EnemyPS = SkaldGameState->GetPlayerById(EnemyPlayerId);
    }
  }

  const FString PlayerPayloadName =
      bPlayerWasAttacker ? BattleSnapshot.AttackerDisplayName
                         : BattleSnapshot.DefenderDisplayName;
  const FString EnemyPayloadName =
      bPlayerWasAttacker ? BattleSnapshot.DefenderDisplayName
                         : BattleSnapshot.AttackerDisplayName;

  auto ResolveNameText = [&](const ASkaldPlayerState *PlayerStateArg,
                             const FString &PayloadName) -> FText {
    if (PlayerStateArg) {
      const FString ResolvedName =
          !PlayerStateArg->PlayerDisplayName.IsEmpty()
              ? PlayerStateArg->PlayerDisplayName
              : PlayerStateArg->GetPlayerName();
      if (!ResolvedName.IsEmpty()) {
        return FText::FromString(ResolvedName);
      }
    }

    if (!PayloadName.IsEmpty()) {
      return FText::FromString(PayloadName);
    }

    return UnknownCommanderText;
  };

  auto ResolveFactionText = [&](ESkaldFaction FactionValue) -> FText {
    if (FactionValue != ESkaldFaction::None) {
      if (const UEnum *FactionEnum = StaticEnum<ESkaldFaction>()) {
        return FactionEnum->GetDisplayNameTextByValue(
            static_cast<int64>(FactionValue));
      }
    }

    return UnknownFactionText;
  };

  PlayerNameText = ResolveNameText(PS, PlayerPayloadName);
  EnemyNameText = ResolveNameText(EnemyPS, EnemyPayloadName);

  ESkaldFaction PlayerFactionValue = PS ? PS->Faction : ESkaldFaction::None;
  if (PlayerFactionValue == ESkaldFaction::None) {
    PlayerFactionValue = bPlayerWasAttacker ? BattleSnapshot.AttackerFaction
                                            : BattleSnapshot.DefenderFaction;
  }

  ESkaldFaction EnemyFactionValue = EnemyPS ? EnemyPS->Faction : ESkaldFaction::None;
  if (EnemyFactionValue == ESkaldFaction::None) {
    EnemyFactionValue = bPlayerWasAttacker ? BattleSnapshot.DefenderFaction
                                           : BattleSnapshot.AttackerFaction;
  }

  PlayerFactionText = ResolveFactionText(PlayerFactionValue);
  EnemyFactionText = ResolveFactionText(EnemyFactionValue);

  FBattleResultDisplayData DisplayData;
  DisplayData.bValid = true;
  DisplayData.bPlayerWon = bPlayerWon;
  DisplayData.bPlayerLost = bPlayerLost;
  DisplayData.bPlayerWasAttacker = bPlayerWasAttacker;
  DisplayData.AttackerCasualties = AttackerCasualties;
  DisplayData.DefenderCasualties = DefenderCasualties;
  DisplayData.PlayerFactionColor = PlayerFactionColor;
  DisplayData.PlayerNameText = PlayerNameText;
  DisplayData.PlayerFactionText = PlayerFactionText;
  DisplayData.EnemyNameText = EnemyNameText;
  DisplayData.EnemyFactionText = EnemyFactionText;

  CachedBattleResultDisplayData = DisplayData;
  PresentCachedReport();
}

// === Manual Attack Roll UI Flow ===

// CLIENT FUNCTIONS
void ASkaldPlayerController::ClientShowAttackRollButton_Implementation(
    AFighterPawn* Attacker, bool bAutoTriggerRoll)
{
    if (!Attacker)
    {
        UE_LOG(LogTemp, Warning, TEXT("[ManualDice] ClientShowAttackRollButton received null attacker"));
        return;
    }

    UBattleHUDWidget* HUD = BattleHudWidget.Get();
    if (!HUD)
    {
        HUD = GetBattleHUD();
    }

    if (HUD)
    {
        UE_LOG(LogTemp, Warning, TEXT("[ManualDice] ClientShowAttackRollButton received for %s"), *GetNameSafe(Attacker));
        HUD->EnterManualAttackRollPrompt(Attacker);
        if (bAutoTriggerRoll)
        {
            HUD->SetAttackRollButtonVisibility(false);
        }
    }

    if (!bAutoTriggerRoll)
    {
        return;
    }

    if (!BattleHudWidget)
    {
        BattleHudWidget = HUD;
    }

    if (!BattleHudWidget)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[ManualDice] Auto-trigger requested for %s without a battle HUD; acknowledging overview completion directly."),
            *GetNameSafe(Attacker));
        ServerNotifyAIAttackOverviewComplete(Attacker);
        return;
    }

    if (!BattleHudWidget->IsManualAttackRollPromptActive())
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[ManualDice] Auto-trigger requested for %s before manual prompt became active; acknowledging overview completion directly."),
            *GetNameSafe(Attacker));
        ServerNotifyAIAttackOverviewComplete(Attacker);
        return;
    }

    // Use the same acknowledgement and resolution path as a manual throw.
    if (BeginManualDiceSequence(Attacker))
    {
        return;
    }

    UE_LOG(LogTemp, Warning,
        TEXT("[ManualDice] Auto-trigger requested for %s but no local presentation could start; acknowledging directly."),
        *GetNameSafe(Attacker));
    ServerNotifyAIAttackOverviewComplete(Attacker);
}

void ASkaldPlayerController::ClientHideAttackRollButton_Implementation()
{
    UE_LOG(LogTemp, Warning, TEXT("PC: ClientHideAttackRollButton called"));

    UBattleHUDWidget* HUD = BattleHudWidget.Get();
    if (!HUD)
    {
        HUD = GetBattleHUD();
    }

    if (HUD)
    {
        HUD->SetAttackRollButtonVisibility(false);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("PC: BattleHUD is null!"));
    }
}

// SERVER FUNCTION
void ASkaldPlayerController::ServerTriggerManualAttackRoll_Implementation(AFighterPawn* Attacker)
{
    if (!Attacker)
    {
        UE_LOG(LogTemp, Warning, TEXT("ServerTriggerManualAttackRoll called with null Attacker"));
        return;
    }

    ASkaldPlayerController* AttackerController = Cast<ASkaldPlayerController>(Attacker->GetController());
    if (AttackerController && AttackerController != this)
    {
        UE_LOG(LogTemp, Warning, TEXT("ServerTriggerManualAttackRoll rejected: %s does not own %s (Owner=%s)"),
            *GetNameSafe(this),
            *GetNameSafe(Attacker),
            *GetNameSafe(AttackerController));
        return;
    }

    if (!Attacker->IsAwaitingPhysicalAttackRoll())
    {
        UE_LOG(LogTemp, Verbose, TEXT("ServerTriggerManualAttackRoll ignored for %s (not awaiting manual roll)"),
            *GetNameSafe(Attacker));
        return;
    }

    UE_LOG(LogTemp, Warning, TEXT("ServerTriggerManualAttackRoll called for %s"), *GetNameSafe(Attacker));
    Attacker->NotifyAIAttackPresentationReady();
    Attacker->TriggerManualAttackRoll();
}

void ASkaldPlayerController::ServerNotifyAIAttackOverviewComplete_Implementation(AFighterPawn* Attacker)
{
    if (!Attacker)
    {
        return;
    }

    ASkaldPlayerController* AttackerController = Cast<ASkaldPlayerController>(Attacker->GetController());
    if (AttackerController && AttackerController != this)
    {
        UE_LOG(LogTemp, Warning, TEXT("ServerNotifyAIAttackOverviewComplete rejected: %s does not own %s (Owner=%s)"),
            *GetNameSafe(this),
            *GetNameSafe(Attacker),
            *GetNameSafe(AttackerController));
        return;
    }

    if (!Attacker->IsAwaitingPhysicalAttackRoll())
    {
        UE_LOG(LogTemp, Verbose, TEXT("ServerNotifyAIAttackOverviewComplete ignored for %s (not awaiting manual roll)"),
            *GetNameSafe(Attacker));
        return;
    }

    Attacker->NotifyAIAttackPresentationReady();
}

bool ASkaldPlayerController::HasCompanyReportOverlay() const {
  return BattleResultWidget && BattleResultWidget->IsInViewport() && BattleResultWidget->IsVisible();
}

void ASkaldPlayerController::ServerWarbandOrder_Implementation(FGuid ReportId,FGuid FighterKey,bool bRecovery,bool bHold) {
  if (!EnsureTurnManager(TEXT("Warband")) || TurnManager->GetActiveController()!=this ||
      !TurnManager->CanAcceptStrategicCommand() || TurnManager->GetCurrentPhase()!=ETurnPhase::Attack) return;
  auto* Side=GetPlayerState<ASkaldPlayerState>();
  if (!Side || Side->IsEliminated || Side->Campaign.Version!=1) return;
  auto& Book=Side->Campaign;
  if (!ReportId.IsValid() || ReportId!=Book.RecoveryId) return;
  if (bRecovery) {
    if (!Book.bPhysicians) return;
    if (FighterKey.IsValid() && !Book.LastBattle.ContainsByPredicate([&](const FSkaldWarrior& R) {
          return R.Identity==FighterKey && R.FirstRoll>0 && R.Replacement==0;
        })) return;
    if (!Book.CompleteRecovery(FighterKey,FighterKey.IsValid() ? FMath::RandRange(1,10) : 0)) return;
  } else {
    if (Book.bPhysicians) return;
    auto* Row=Book.Warband.FindByPredicate([&](const FSkaldWarrior& R){return R.Identity==FighterKey;});
    if (!Row || Row->bStationed) return;
    Row->bHold=bHold;
  }
  Side->ForceNetUpdate();
}
