#include "Skald_GameInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Skald_GameUserSettings.h"
#include "Engine/LocalPlayer.h"

#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/CoreDelegates.h"
#if UE_VERSION_OLDER_THAN(5, 5, 0)
#include "UObject/CoreUObjectDelegates.h"
#else
#include "UObject/UObjectGlobals.h"
#endif
#include "Kismet/GameplayStatics.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Skald.h"
#include "SkaldLogging.h"
#include "Skald_BattleGameMode.h"
#include "Skald_BattleLevelManager.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_PropertyAccess.h"
#include "Skald_TurnManager.h"
#include "TimerManager.h"
#include "Styling/CoreStyle.h"
#include "UI/SkaldUIHelpers.h"
#include "UI/SkaldMainHUDWidget.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Territory.h"
#include "WorldMap.h"
#include "SkaldDiceManager.h"
#include "DiceRollConfig.h"

using Skald::PropertyAccess::ReadBoolProperty;
using Skald::PropertyAccess::ReadIntProperty;
using Skald::PropertyAccess::WriteBoolProperty;

DEFINE_LOG_CATEGORY_STATIC(LogNetPartialBunch, Log, All);
DEFINE_LOG_CATEGORY_STATIC(LogHandshake, Log, All);

namespace {

int32 ResolveSnapshotPlayerId(const ASkaldPlayerState *PlayerState) {
  if (!PlayerState) {
    return 0;
  }

  // Prefer the replicated stable identifier so world snapshots and restores
  // remain consistent across travel/reconnects instead of relying on
  // connection-scoped PlayerIds that differ per client.
  const int32 StableId = PlayerState->GetStablePlayerId();
  if (StableId > 0) {
    return StableId;
  }

  const int32 AuthoritativeId = PlayerState->GetAuthoritativePlayerId();
  if (AuthoritativeId > 0) {
    return AuthoritativeId;
  }

  return PlayerState->GetPlayerId();
}

FLinearColor ResolveDefaultFactionColor(ESkaldFaction InFaction) {
  switch (InFaction) {
  case ESkaldFaction::Human:
    return FLinearColor::Blue;
  case ESkaldFaction::Orc:
    return FLinearColor::Red;
  case ESkaldFaction::Dwarf:
    return FLinearColor(0.55f, 0.35f, 0.15f, 1.f);
  case ESkaldFaction::Elf:
    return FLinearColor(0.05f, 0.18f, 0.08f, 1.f);
  case ESkaldFaction::LizardFolk:
    return FLinearColor(0.0f, 0.5f, 0.5f, 1.f);
  case ESkaldFaction::Undead:
    return FLinearColor::Black;
  case ESkaldFaction::Gnoll:
    return FLinearColor(1.0f, 0.45f, 0.05f, 1.f);
  case ESkaldFaction::Goblin:
    return FLinearColor(0.196f, 0.804f, 0.196f, 1.f);
  case ESkaldFaction::Empire:
    return FLinearColor(0.5f, 0.0f, 0.5f, 1.f);
  case ESkaldFaction::Inflicted:
    return FLinearColor(1.0f, 0.85f, 0.1f, 1.f);
  case ESkaldFaction::FrogFolk:
    return FLinearColor(1.f, 0.31f, 0.55f, 1.f);
  case ESkaldFaction::Ravpack:
    return FLinearColor(0.54f, 0.f, 0.54f, 1.f);
  case ESkaldFaction::None:
  default:
    return FLinearColor::White;
  }
}
} // namespace

USkaldGameInstance::USkaldGameInstance() {
  FactionColors.Reserve(static_cast<int32>(ESkaldFaction::Ravpack) + 2);
  FactionColors.Add(ESkaldFaction::None,
                    GetDefaultFactionColor(ESkaldFaction::None));
  FactionColors.Add(ESkaldFaction::Human,
                    GetDefaultFactionColor(ESkaldFaction::Human));
  FactionColors.Add(ESkaldFaction::Orc,
                    GetDefaultFactionColor(ESkaldFaction::Orc));
  FactionColors.Add(ESkaldFaction::Dwarf,
                    GetDefaultFactionColor(ESkaldFaction::Dwarf));
  FactionColors.Add(ESkaldFaction::Elf,
                    GetDefaultFactionColor(ESkaldFaction::Elf));
  FactionColors.Add(ESkaldFaction::LizardFolk,
                    GetDefaultFactionColor(ESkaldFaction::LizardFolk));
  FactionColors.Add(ESkaldFaction::Undead,
                    GetDefaultFactionColor(ESkaldFaction::Undead));
  FactionColors.Add(ESkaldFaction::Gnoll,
                    GetDefaultFactionColor(ESkaldFaction::Gnoll));
  FactionColors.Add(ESkaldFaction::Goblin,
                    GetDefaultFactionColor(ESkaldFaction::Goblin));
  FactionColors.Add(ESkaldFaction::Empire,
                    GetDefaultFactionColor(ESkaldFaction::Empire));
  FactionColors.Add(ESkaldFaction::Inflicted,
                    GetDefaultFactionColor(ESkaldFaction::Inflicted));
  FactionColors.Add(ESkaldFaction::FrogFolk,
                    GetDefaultFactionColor(ESkaldFaction::FrogFolk));
  FactionColors.Add(ESkaldFaction::Ravpack,
                    GetDefaultFactionColor(ESkaldFaction::Ravpack));
}

FLinearColor USkaldGameInstance::GetFactionColor(ESkaldFaction InFaction) const {
  if (const FLinearColor *Color = FactionColors.Find(InFaction)) {
    return *Color;
  }

  return GetDefaultFactionColor(InFaction);
}

FLinearColor USkaldGameInstance::GetDefaultFactionColor(ESkaldFaction InFaction) {
  return ResolveDefaultFactionColor(InFaction);
}
using Skald::PropertyAccess::WriteIntProperty;

namespace {
constexpr float SnapshotRetryDelaySeconds = 0.01f;
}

void USkaldGameInstance::Init() {
  Super::Init();
  SeedCombatRandomStream(FMath::Rand());
  TakenFactions.Empty();

  auto EnforceSeamlessFlag = [](const TCHAR *CVarName, int32 DesiredValue) {
    if (IConsoleVariable *CVar = IConsoleManager::Get().FindConsoleVariable(CVarName)) {
      const int32 Existing = CVar->GetInt();
      if (Existing != DesiredValue) {
        CVar->Set(DesiredValue);
        UE_LOG(LogSkald, Log,
               TEXT("Enforcing %s=%d for seamless travel (previous=%d)"), CVarName,
               DesiredValue, Existing);
      } else {
        UE_LOG(LogSkald, Verbose,
               TEXT("Seamless travel flag already set: %s=%d"), CVarName, Existing);
      }
    }
  };

  EnforceSeamlessFlag(TEXT("net.UseSeamlessTravel"), 1);
  EnforceSeamlessFlag(TEXT("net.AllowPIESeamlessTravel"), 1);

  PendingLobbyPlayers.Reset();
  ExpectedLobbyPlayerCount = 0;

  if (!PostWorldBeginPlayHandle.IsValid()) {
#if UE_VERSION_OLDER_THAN(5, 5, 0)
    PostWorldBeginPlayHandle =
        FWorldDelegates::OnWorldBeginPlay.AddUObject(
            this, &USkaldGameInstance::HandleWorldBeginPlay);
#else
    PostWorldBeginPlayHandle =
        FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(
            this, &USkaldGameInstance::HandleWorldBeginPlay);
#endif
  }

  PendingBattle = FS_BattlePayload();
  PendingBattleResolution = FGridBattleResolution();
  bPendingBattleResolution = false;
  SetBattleMapActive(false);

  if (!BattleLevelStreamingManager) {
    BattleLevelStreamingManager = NewObject<USkaldBattleLevelManager>(this);
    BattleLevelStreamingManager->Initialise(this);
  }
  if (BattleLevelStreamingManager) {
    BattleLevelStreamingManager->ConfigurePersistentSublevels(
        TSoftObjectPtr<UWorld>(OverviewSublevel),
        TSoftObjectPtr<UWorld>(DiceBoardSublevel));
  }

  if (GEngine) {
    GEngine->OnNetworkFailure().AddUObject(
        this, &USkaldGameInstance::HandleNetworkFailure);
  }

  // Let the automation harness control packet logging even when an editor
  // Blueprint opts into full control-channel tracing.
  FString NetworkMatchRole;
  if (bVerboseControlChannelLogging &&
      !FParse::Value(FCommandLine::Get(), TEXT("SkaldNetworkMatch="), NetworkMatchRole)) {
    EnableControlChannelDiagnostics();
  }

  if (bAutoInitialiseDiceSubsystem) {
    InitialiseDiceManager();
  }
}

void USkaldGameInstance::Shutdown() {
  bIsShuttingDown = true;
  if (GEngine) GEngine->OnNetworkFailure().RemoveAll(this);

  if (PostWorldBeginPlayHandle.IsValid()) {
#if UE_VERSION_OLDER_THAN(5, 5, 0)
    FWorldDelegates::OnWorldBeginPlay.Remove(PostWorldBeginPlayHandle);
#else
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(
        PostWorldBeginPlayHandle);
#endif
    PostWorldBeginPlayHandle.Reset();
  }

  Super::Shutdown();
}

TSoftObjectPtr<UTexture2D>
USkaldGameInstance::GetFactionEmblem(ESkaldFaction InFaction) const {
  if (const TSoftObjectPtr<UTexture2D> *Found =
          FactionEmblemMap.Find(InFaction)) {
    return *Found;
  }

  return TSoftObjectPtr<UTexture2D>();
}

void USkaldGameInstance::SetTravelState(const FSkaldTravelState &InState) {
  const FSkaldTravelState PreviousState = TravelState;
  TravelState = InState;
  TravelState.bValid = true;
  const bool bSameTravel = PreviousState.bValid &&
      (TravelState.TravelSessionToken.IsEmpty() ||
       TravelState.TravelSessionToken == PreviousState.TravelSessionToken);

  // Replicated travel-state updates can arrive in multiple passes. Preserve
  // the previously issued travel token when the incoming state omits it so
  // all setup stages remain correlated to the same battle session.
  if (bSameTravel && TravelState.TravelSessionToken.IsEmpty() &&
      !PreviousState.TravelSessionToken.IsEmpty()) {
    TravelState.TravelSessionToken = PreviousState.TravelSessionToken;
  }

  // Keep established participant/controller fields when a partial update has
  // not filled them yet. This avoids temporarily regressing to an "invalid"
  // travel state between replication passes.
  if (bSameTravel && TravelState.ExpectedControllers <= 0 &&
      PreviousState.ExpectedControllers > 0) {
    TravelState.ExpectedControllers = PreviousState.ExpectedControllers;
  }
  if (bSameTravel && TravelState.AttackerPlayerId <= 0 && PreviousState.AttackerPlayerId > 0) {
    TravelState.AttackerPlayerId = PreviousState.AttackerPlayerId;
  }
  if (bSameTravel && TravelState.DefenderPlayerId <= 0 && PreviousState.DefenderPlayerId > 0) {
    TravelState.DefenderPlayerId = PreviousState.DefenderPlayerId;
  }
  if (TravelState.CachedTerritories.Num() == 0 &&
      CachedWorldMapTerritories.Num() > 0) {
    TravelState.CachedTerritories = CachedWorldMapTerritories;
  }

  if (TravelState.CachedTerritories.Num() > 0) {
    CachedWorldMapTerritories = TravelState.CachedTerritories;
    PendingTravelTerritories = TravelState.CachedTerritories;
  }
  const bool bComplete = TravelState.ExpectedControllers > 0 && TravelState.AttackerPlayerId > 0 && TravelState.DefenderPlayerId > 0 && TravelState.CachedTerritories.Num() > 0;
  const bool bPartial = TravelState.ExpectedControllers > 0 || TravelState.AttackerPlayerId > 0 || TravelState.DefenderPlayerId > 0;
  const TCHAR* Validity = bComplete ? TEXT("Complete") : (bPartial ? TEXT("Partial") : TEXT("Invalid"));
  UE_LOG(LogSkald, Log, TEXT("[TravelToken] Token=%s Stage=SetTravelState World=%s Ctx=SetTravelState PayloadValid=%d"), *TravelState.TravelSessionToken, *GetNameSafe(GetWorld()), bComplete ? 1 : 0);
  UE_LOG(LogSkald, Log, TEXT("[TravelState] Validity=%s Expected=%d Attacker=%d Defender=%d CachedTerritories=%d"), Validity, TravelState.ExpectedControllers, TravelState.AttackerPlayerId, TravelState.DefenderPlayerId, TravelState.CachedTerritories.Num());
  UE_LOG(LogSkald, Log,
         TEXT("GameInstance travel state set: Expected=%d Attacker=%d Defender=%d HumanTerritories=%d CachedTerritories=%d AttackerId=%d DefenderId=%d AttackerBudget=%d DefenderBudget=%d"),
         TravelState.ExpectedControllers, TravelState.AttackerTerritory,
         TravelState.DefenderTerritory, TravelState.HumanOwnedTerritories.Num(),
         TravelState.CachedTerritories.Num(), TravelState.AttackerPlayerId,
         TravelState.DefenderPlayerId, TravelState.AttackerArmyBudget,
         TravelState.DefenderArmyBudget);

  const bool bHasBattleTerritoryContext =
      TravelState.AttackerTerritory > 0 || TravelState.DefenderTerritory > 0;
  if (TravelState.CachedTerritories.Num() == 0 && bHasBattleTerritoryContext) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance travel state missing cached territories snapshot"));
  }
}

void USkaldGameInstance::SetPendingTravelSnapshot(
    const TArray<FS_Territory> &Snapshot) {
  PendingTravelTerritories = Snapshot;

  if (PendingTravelTerritories.Num() > 0 && CachedWorldMapTerritories.Num() == 0) {
    CachedWorldMapTerritories = PendingTravelTerritories;
  }

  UE_LOG(LogSkald, Verbose,
         TEXT("GameInstance pending travel snapshot set (%d territories)"),
         PendingTravelTerritories.Num());
}

void USkaldGameInstance::ClearPendingTravelSnapshot() {
  if (PendingTravelTerritories.Num() > 0) {
    PendingTravelTerritories.Reset();
    UE_LOG(LogSkald, Verbose,
           TEXT("GameInstance pending travel snapshot cleared"));
  }
}

void USkaldGameInstance::SetPendingReturnMap(const FString &InReturnMap) {
  if (PendingReturnMap.Equals(InReturnMap, ESearchCase::CaseSensitive)) {
    return;
  }

  PendingReturnMap = InReturnMap;

  const TCHAR *LoggedValue = PendingReturnMap.IsEmpty()
                                 ? TEXT("<Empty>")
                                 : *PendingReturnMap;
  UE_LOG(LogSkald, Log, TEXT("GameInstance pending return map set to %s"),
         LoggedValue);
}

void USkaldGameInstance::ClearPendingReturnMap() {
  if (PendingReturnMap.IsEmpty()) {
    return;
  }

  UE_LOG(LogSkald, Verbose,
         TEXT("GameInstance pending return map cleared (was '%s')"),
         *PendingReturnMap);
  PendingReturnMap.Reset();
}

void USkaldGameInstance::SetTravelPending(bool bInPending) {
  if (bTravelPending == bInPending) {
    return;
  }

  bTravelPending = bInPending;
  UE_LOG(LogSkald, Log, TEXT("GameInstance travel pending set: %s"),
         bTravelPending ? TEXT("true") : TEXT("false"));

  UGameViewportClient *Viewport = GetGameViewportClient();
  if (!Viewport) {
    if (!bTravelPending) {
      TravelLoadingOverlay.Reset();
    }
    return;
  }

  if (bTravelPending) {
    if (!TravelLoadingOverlay.IsValid()) {
      TSharedRef<SOverlay> Overlay = SNew(SOverlay)
          + SOverlay::Slot()
                .HAlign(HAlign_Fill)
                .VAlign(VAlign_Fill)[SNew(SImage).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f))]
          + SOverlay::Slot()
                .HAlign(HAlign_Center)
                .VAlign(VAlign_Center)[SNew(SBorder)
                                           .Padding(FMargin(40.f))
                                           .BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.85f))
                                           .HAlign(HAlign_Center)
                                           .VAlign(VAlign_Center)[SNew(STextBlock)
                                                                     .Justification(ETextJustify::Center)
                                                                     .Text(HasPendingBattleTravelContext()
                                                                               ? NSLOCTEXT("Skald", "TravelLoadingBattleText", "Loading battle map...")
                                                                               : NSLOCTEXT("Skald", "TravelLoadingText", "Loading overworld..."))
                                                                     .Font(FCoreStyle::GetDefaultFontStyle("Bold", 32))
                                                                     .ColorAndOpacity(FLinearColor::White)]];

      TravelLoadingOverlay = Overlay;
      Viewport->AddViewportWidgetContent(Overlay, 100);
    }
  } else {
    if (TravelLoadingOverlay.IsValid()) {
      Viewport->RemoveViewportWidgetContent(TravelLoadingOverlay.ToSharedRef());
      TravelLoadingOverlay.Reset();
    }
  }
}

bool USkaldGameInstance::IsTravelPending() const { return bTravelPending; }

bool USkaldGameInstance::HasPendingBattleTravelContext() const {
  const bool bHasTravelCache = TravelState.bValid ||
                               PendingTravelTerritories.Num() > 0;
  const bool bHasBattlePayload =
      PendingBattle.AttackerPlayerID > 0 || PendingBattle.DefenderPlayerID > 0;
  const bool bHasPendingResolution =
      bPendingBattleResolution || PendingBattleResolution.bValid;

  return bHasTravelCache || bHasBattlePayload || bHasPendingResolution ||
         bResumeTurns;
}

bool USkaldGameInstance::ShouldBypassLobbyTransition() const {
  return bTravelPending || HasPendingBattleTravelContext();
}

void USkaldGameInstance::ShowGlobalStatusMessage(const FText &Message,
                                                 float DisplayDuration,
                                                 bool bPersistUntilCleared) {
  ActiveStatusMessage = Message;
  bStatusMessagePersistent = bPersistUntilCleared;
  ActiveStatusMessageDuration = DisplayDuration;

  if (UWorld *World = GetWorld()) {
    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator();
         It; ++It) {
      ASkaldPlayerController *PC = Cast<ASkaldPlayerController>(*It);
      if (!PC) {
        continue;
      }

      if (USkaldMainHUDWidget *HUD = PC->GetHUDWidget()) {
        HUD->ShowStatusMessage(Message, DisplayDuration);
      }
    }
  }
}

void USkaldGameInstance::HideGlobalStatusMessage() {
  ActiveStatusMessage = FText::GetEmpty();
  bStatusMessagePersistent = false;
  ActiveStatusMessageDuration = 0.f;

  if (UWorld *World = GetWorld()) {
    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator();
         It; ++It) {
      ASkaldPlayerController *PC = Cast<ASkaldPlayerController>(*It);
      if (!PC) {
        continue;
      }

      if (USkaldMainHUDWidget *HUD = PC->GetHUDWidget()) {
        HUD->HideStatusMessage();
      }
    }
  }
}

void USkaldGameInstance::QueuePendingStatusMessage(const FText &Message,
                                                   bool bPersistUntilCleared) {
  PendingStatusMessage = Message;
  bHasPendingStatusMessage = !Message.IsEmpty();
  bPendingStatusPersistent = bPersistUntilCleared;
}

bool USkaldGameInstance::CacheWorldMapSnapshot(UWorld *InWorldContext) {
  UWorld *World = InWorldContext ? InWorldContext : GetWorld();
  if (!World || World->GetNetMode() == NM_Client) {
    return false;
  }

  if (bIsInBattleMap) {
    UE_LOG(LogSkald, Verbose,
           TEXT("GameInstance CacheWorldMapSnapshot skipped: currently on battle map"));
    World->GetTimerManager().ClearTimer(TerritorySnapshotRetryHandle);
    return false;
  }

  ASkaldGameMode *GameMode = World->GetAuthGameMode<ASkaldGameMode>();
  ATurnManager *TurnManager = nullptr;
  if (GameMode) {
    if (GameMode->TurnManager && !IsValid(GameMode->TurnManager)) {
      GameMode->TurnManager = nullptr;
    }
    TurnManager = GameMode->TurnManager;
  }

  if (!TurnManager) {
    if (AActor *Actor =
            UGameplayStatics::GetActorOfClass(World, ATurnManager::StaticClass())) {
      TurnManager = Cast<ATurnManager>(Actor);
    }
  }

  AWorldMap *WorldMap = nullptr;
  if (GameMode) {
    if (GameMode->WorldMap && !IsValid(GameMode->WorldMap)) {
      GameMode->WorldMap = nullptr;
    }
    WorldMap = GameMode->WorldMap;
  }

  if (!WorldMap) {
    if (AWorldMap *FoundMap = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(
            World, AWorldMap::StaticClass()))) {
      if (IsValid(FoundMap)) {
        WorldMap = FoundMap;
      }
    }

    if (!WorldMap && TurnManager) {
      if (AWorldMap *CachedMap = TurnManager->GetCachedWorldMapActor()) {
        if (IsValid(CachedMap)) {
          WorldMap = CachedMap;
        }
      }
    }

    if (GameMode) {
      GameMode->WorldMap = WorldMap;
    }
  }

  if (WorldMap && !IsValid(WorldMap)) {
    WorldMap = nullptr;
    if (GameMode) {
      GameMode->WorldMap = nullptr;
    }
  }

  const int32 PreviousSnapshotCount = CachedWorldMapTerritories.Num();

  if (!WorldMap) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance CacheWorldMapSnapshot failed: WorldMap not found (keeping previous %d territories)"),
           PreviousSnapshotCount);
    ScheduleSnapshotRetry(World);
    return false;
  }

  TArray<FS_Territory> TerritorySnapshots;
  TerritorySnapshots.Reserve(WorldMap->Territories.Num());

  for (ATerritory *Territory : WorldMap->Territories) {
    if (!IsValid(Territory)) {
      continue;
    }

    FS_Territory TerrData;
    TerrData.TerritoryID = Territory->TerritoryID;
    TerrData.TerritoryName = Territory->TerritoryName;
    TerrData.OwnerPlayerID = Territory->OwningPlayer
                                ? ResolveSnapshotPlayerId(Territory->OwningPlayer)
                                : 0;
    TerrData.IsCapital = Territory->bIsCapital;
    TerrData.CapitalOwner = TerrData.OwnerPlayerID;
    TerrData.ArmyUnits = Territory->ArmyUnits;
    TerrData.Unrest = Territory->Unrest;
    TerrData.Equipment = Territory->Equipment;
    TerrData.Relics = Territory->Relics;
    TerrData.bAtlasRules = Territory->bAtlasRules;
    TerrData.ContinentID = Territory->ContinentID;
    TerrData.AdjacentIDs.Reset();
    for (ATerritory *Adj : Territory->AdjacentTerritories) {
      if (IsValid(Adj)) {
        TerrData.AdjacentIDs.Add(Adj->TerritoryID);
      }
    }
    TerrData.Location = Territory->GetActorLocation();
    TerrData.HasTreasure = Territory->bHasTreasure;
    TerrData.TreasureAttachedUnitID =
        ReadIntProperty(Territory, TEXT("TreasureAttachedUnitID"));
    TerrData.FortificationLevel =
        ReadIntProperty(Territory, TEXT("FortificationLevel"));
    TerrData.Moat = ReadBoolProperty(Territory, TEXT("Moat"));
    TerrData.WallHealth =
        ReadIntProperty(Territory, TEXT("WallHealth"));
    TerrData.BuiltSiegeID = Territory->BuiltSiegeID;
    TerrData.ConqueredTurn =
        ReadIntProperty(Territory, TEXT("ConqueredTurn"));
    TerrData.IsNeutralSpawn =
        ReadBoolProperty(Territory, TEXT("IsNeutralSpawn"));

    TerritorySnapshots.Add(MoveTemp(TerrData));
  }

  bool bUsedTurnManagerFallback = false;
  if (TerritorySnapshots.Num() == 0 && TurnManager) {
    bUsedTurnManagerFallback =
        TurnManager->CaptureWorldSnapshot(TerritorySnapshots);
  }

  if (TerritorySnapshots.Num() == 0) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance CacheWorldMapSnapshot produced an empty snapshot; keeping previous %d territories"),
           PreviousSnapshotCount);
    ScheduleSnapshotRetry(World);
    return false;
  }

  World->GetTimerManager().ClearTimer(TerritorySnapshotRetryHandle);
  CachedWorldMapTerritories = MoveTemp(TerritorySnapshots);

  UE_LOG(LogSkald, Verbose,
         TEXT("GameInstance CacheWorldMapSnapshot captured %d territories (previously %d%s)"),
         CachedWorldMapTerritories.Num(), PreviousSnapshotCount,
         bUsedTurnManagerFallback ? TEXT(", via turn manager fallback")
                                  : TEXT(""));
  return true;
}

bool USkaldGameInstance::RestoreWorldFromSnapshot(UWorld *InWorldContext) {
  UWorld *World = InWorldContext ? InWorldContext : GetWorld();
  if (!World || World->GetNetMode() == NM_Client) {
    return false;
  }

  const TArray<FS_Territory> *SnapshotSource = nullptr;
  const TArray<FS_Territory> &PendingSnapshot = GetPendingTravelSnapshot();
  if (PendingSnapshot.Num() > 0) {
    SnapshotSource = &PendingSnapshot;
  } else if (CachedWorldMapTerritories.Num() > 0) {
    SnapshotSource = &CachedWorldMapTerritories;
  }

  if (!SnapshotSource) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance RestoreWorldFromSnapshot: No cached territory snapshot available."));
    bResumeTurns = false;
    return false;
  }

  ASkaldGameMode *GameMode = World->GetAuthGameMode<ASkaldGameMode>();
  if (!GameMode) {
    UE_LOG(LogSkald, Verbose,
           TEXT("GameInstance RestoreWorldFromSnapshot: GameMode not yet available."));
    return false;
  }

  if (GameMode->WorldMap && !IsValid(GameMode->WorldMap)) {
    GameMode->WorldMap = nullptr;
  }

  AWorldMap *WorldMap = GameMode->WorldMap;
  if (!WorldMap) {
    if (AWorldMap *FoundMap = Cast<AWorldMap>(UGameplayStatics::GetActorOfClass(
            World, AWorldMap::StaticClass()))) {
      if (IsValid(FoundMap)) {
        WorldMap = FoundMap;
      }
    }
    if (WorldMap) {
      GameMode->WorldMap = WorldMap;
    }
  }

  if (WorldMap && !IsValid(WorldMap)) {
    GameMode->WorldMap = nullptr;
    WorldMap = nullptr;
  }

  if (!WorldMap) {
    UE_LOG(LogSkald, Verbose,
           TEXT("GameInstance RestoreWorldFromSnapshot: World map not yet available."));
    return false;
  }

  ASkaldGameState *GameState = World->GetGameState<ASkaldGameState>();
  if (!GameState) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance RestoreWorldFromSnapshot: GameState missing; retrying later."));
    return false;
  }

  TMap<int32, ASkaldPlayerState *> PlayerStateById;
  PlayerStateById.Reserve(GameState->PlayerArray.Num());
  for (APlayerState *PSBase : GameState->PlayerArray) {
    if (ASkaldPlayerState *SkaldPS = Cast<ASkaldPlayerState>(PSBase)) {
      const int32 PlayerId = ResolveSnapshotPlayerId(SkaldPS);
      if (PlayerId > 0) {
        PlayerStateById.Add(PlayerId, SkaldPS);
      }
    }
  }

  TArray<int32> MissingPlayerIds;
  if (!ValidateSnapshotPlayers(*SnapshotSource, PlayerStateById,
                               MissingPlayerIds)) {
    FString MissingList;
    for (int32 Index = 0; Index < MissingPlayerIds.Num(); ++Index) {
      if (Index > 0) {
        MissingList += TEXT(", ");
      }
      MissingList += FString::FromInt(MissingPlayerIds[Index]);
    }

    UE_LOG(LogSkald, Verbose,
           TEXT("GameInstance RestoreWorldFromSnapshot: Deferring until PlayerStates registered for IDs [%s]"),
           *MissingList);
    return false;
  }

  if (WorldMap->Territories.Num() == 0) {
    if (!WorldMap->GenerateTerritoriesFromTable(SnapshotSource->ContainsByPredicate(
        [](const FS_Territory& Site){ return Site.bAtlasRules; }))) {
      UE_LOG(LogSkald, Error,
             TEXT("GameInstance RestoreWorldFromSnapshot failed: Unable to generate territories."));
      return false;
    }
  }

  TMap<int32, ATerritory *> TerritoryById;
  TerritoryById.Reserve(WorldMap->Territories.Num());
  for (ATerritory *Territory : WorldMap->Territories) {
    if (!IsValid(Territory)) {
      continue;
    }
    TerritoryById.Add(Territory->TerritoryID, Territory);
    Territory->AdjacentTerritories.Reset();
  }

  TMap<int32, FS_PlayerData *> PlayerDataById;

  for (FS_PlayerData &PlayerData : GameMode->PlayerDataArray) {
    PlayerDataById.Add(PlayerData.PlayerID, &PlayerData);
    PlayerData.IsEliminated = true;
    PlayerData.IsAlive = false;
    PlayerData.CapitalsOwned = 0;
    PlayerData.TroopsCount = 0;
    PlayerData.TerritoriesOwned = 0;
    PlayerData.CapitalTerritoryIDs.Reset();
  }

  int32 RestoredCount = 0;
  FS_Territory SampleSnapshot;
  ATerritory *SampleActor = nullptr;
  bool bRecordedSample = false;
  for (const FS_Territory &Snapshot : *SnapshotSource) {
    ATerritory *const *FoundTerritory = TerritoryById.Find(Snapshot.TerritoryID);
    if (!FoundTerritory || !*FoundTerritory) {
      continue;
    }

    ATerritory *Territory = *FoundTerritory;
    if (!IsValid(Territory)) {
      continue;
    }

    Territory->TerritoryName = Snapshot.TerritoryName;
    Territory->ArmyUnits = Snapshot.ArmyUnits;
    Territory->Unrest = Snapshot.Unrest;
    Territory->Equipment = Snapshot.Equipment;
    Territory->Relics = Snapshot.Relics;
    Territory->bAtlasRules = Snapshot.bAtlasRules;
    Territory->ContinentID = Snapshot.ContinentID;
    Territory->bIsCapital = Snapshot.IsCapital;
    Territory->bHasTreasure = Snapshot.HasTreasure;
    WriteIntProperty(Territory, TEXT("TreasureAttachedUnitID"),
                     Snapshot.TreasureAttachedUnitID);
    WriteIntProperty(Territory, TEXT("FortificationLevel"),
                     Snapshot.FortificationLevel);
    WriteBoolProperty(Territory, TEXT("Moat"), Snapshot.Moat);
    WriteIntProperty(Territory, TEXT("WallHealth"), Snapshot.WallHealth);
    Territory->BuiltSiegeID = Snapshot.BuiltSiegeID;
    WriteIntProperty(Territory, TEXT("ConqueredTurn"),
                     Snapshot.ConqueredTurn);
    WriteBoolProperty(Territory, TEXT("IsNeutralSpawn"),
                      Snapshot.IsNeutralSpawn);
    Territory->SetActorLocation(Snapshot.Location);
    Territory->OwningPlayer =
        (Snapshot.OwnerPlayerID > 0)
            ? PlayerStateById.FindRef(Snapshot.OwnerPlayerID)
            : nullptr;

    Territory->AdjacentTerritories.Reset();
    for (int32 NeighborId : Snapshot.AdjacentIDs) {
      if (ATerritory *Neighbor = TerritoryById.FindRef(NeighborId)) {
        if (IsValid(Neighbor)) {
          Territory->AdjacentTerritories.AddUnique(Neighbor);
        }
      }
    }

    Territory->RefreshAppearance();

    if (FS_PlayerData **PlayerDataPtr =
            PlayerDataById.Find(Snapshot.OwnerPlayerID)) {
      FS_PlayerData *PlayerData = *PlayerDataPtr;
      PlayerData->IsEliminated = false;
      PlayerData->IsAlive = true;
      PlayerData->TerritoriesOwned += 1;
      PlayerData->TroopsCount += Snapshot.ArmyUnits;
      if (Snapshot.IsCapital) {
        PlayerData->CapitalsOwned += 1;
        PlayerData->CapitalTerritoryIDs.AddUnique(Snapshot.TerritoryID);
      }
    }

    ++RestoredCount;

    if (!bRecordedSample) {
      SampleSnapshot = Snapshot;
      SampleActor = Territory;
      bRecordedSample = true;
    }
  }

  if (RestoredCount == 0) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance RestoreWorldFromSnapshot: Cached snapshot contained no valid territories."));
    return false;
  }

  for (TPair<int32, ASkaldPlayerState *> &Entry : PlayerStateById) {
    ASkaldPlayerState *PlayerState = Entry.Value;
    if (!PlayerState) {
      continue;
    }

    const FS_PlayerData *const *PlayerDataPtr = PlayerDataById.Find(Entry.Key);
    const bool bShouldBeEliminated =
        !(PlayerDataPtr && *PlayerDataPtr) || (*PlayerDataPtr)->IsEliminated;

    bool bStateChanged = false;
    if (PlayerState->IsEliminated != bShouldBeEliminated) {
      PlayerState->IsEliminated = bShouldBeEliminated;
      bStateChanged = true;
    }

    if (bShouldBeEliminated && PlayerState->bHasLockedIn) {
      PlayerState->bHasLockedIn = false;
      bStateChanged = true;
    }

    if (bStateChanged) {
      PlayerState->ForceNetUpdate();
    }
  }

  WorldMap->SpawnedLocations.Reset();
  for (const FS_Territory &Snapshot : *SnapshotSource) {
    WorldMap->SpawnedLocations.Add(Snapshot.TerritoryID, Snapshot.Location);
  }
  WorldMap->ApplyPrintedAtlas();

  if (SnapshotSource == &PendingSnapshot &&
      CachedWorldMapTerritories.Num() == 0) {
    CachedWorldMapTerritories = PendingSnapshot;
  }

  if (WorldMap->SelectedTerritory &&
      (!IsValid(WorldMap->SelectedTerritory) ||
       !TerritoryById.Contains(WorldMap->SelectedTerritory->TerritoryID))) {
    WorldMap->SelectedTerritory = nullptr;
  }

  GameState->OnPlayersUpdated.Broadcast();
  GameMode->RefreshHUDs();

  if (bRecordedSample && SampleActor) {
    UE_LOG(LogSkald, Verbose,
           TEXT("GameInstance RestoreWorldFromSnapshot sample (before): Id=%d Owner=%d Army=%d "
                "TreasureCarrier=%d Fort=%d Moat=%d Wall=%d Conquered=%d Neutral=%d"),
           SampleSnapshot.TerritoryID, SampleSnapshot.OwnerPlayerID,
           SampleSnapshot.ArmyUnits, SampleSnapshot.TreasureAttachedUnitID,
           SampleSnapshot.FortificationLevel, SampleSnapshot.Moat ? 1 : 0,
           SampleSnapshot.WallHealth, SampleSnapshot.ConqueredTurn,
           SampleSnapshot.IsNeutralSpawn ? 1 : 0);

    const int32 PostOwnerId = SampleActor->OwningPlayer
                                  ? ResolveSnapshotPlayerId(SampleActor->OwningPlayer)
                                  : 0;
    UE_LOG(LogSkald, Verbose,
           TEXT("GameInstance RestoreWorldFromSnapshot sample (after): Id=%d Owner=%d Army=%d "
                "TreasureCarrier=%d Fort=%d Moat=%d Wall=%d Conquered=%d Neutral=%d"),
           SampleActor->TerritoryID, PostOwnerId, SampleActor->ArmyUnits,
           ReadIntProperty(SampleActor, TEXT("TreasureAttachedUnitID")),
           ReadIntProperty(SampleActor, TEXT("FortificationLevel")),
           ReadBoolProperty(SampleActor, TEXT("Moat")) ? 1 : 0,
           ReadIntProperty(SampleActor, TEXT("WallHealth")),
           ReadIntProperty(SampleActor, TEXT("ConqueredTurn")),
           ReadBoolProperty(SampleActor, TEXT("IsNeutralSpawn")) ? 1 : 0);
  }

  UE_LOG(LogSkald, Log,
         TEXT("GameInstance RestoreWorldFromSnapshot: Restored %d territories from cached data."),
         RestoredCount);
  return true;
}

bool USkaldGameInstance::ValidateSnapshotPlayers(
    const TArray<FS_Territory> &Snapshot,
    const TMap<int32, ASkaldPlayerState *> &PlayerStateById,
    TArray<int32> &OutMissingPlayerIds) const {
  OutMissingPlayerIds.Reset();

  TSet<int32> RequiredPlayerIds;
  for (const FS_Territory &Entry : Snapshot) {
    if (Entry.OwnerPlayerID > 0) {
      RequiredPlayerIds.Add(Entry.OwnerPlayerID);
    }
  }

  for (int32 PlayerId : RequiredPlayerIds) {
    if (!PlayerStateById.Contains(PlayerId)) {
      OutMissingPlayerIds.Add(PlayerId);
    }
  }

  return OutMissingPlayerIds.Num() == 0;
}

void USkaldGameInstance::ScheduleSnapshotRetry(UWorld *World) {
  if (!World) {
    TerritorySnapshotRetryHandle.Invalidate();
    return;
  }

  FTimerManager &WorldTimerManager = World->GetTimerManager();
  if (WorldTimerManager.IsTimerActive(TerritorySnapshotRetryHandle)) {
    return;
  }

  FTimerDelegate RetryDelegate = FTimerDelegate::CreateUObject(
      this, &USkaldGameInstance::HandleCacheWorldMapSnapshotRetry);
  WorldTimerManager.SetTimer(TerritorySnapshotRetryHandle, RetryDelegate,
                             SnapshotRetryDelaySeconds, false);
}

void USkaldGameInstance::HandleCacheWorldMapSnapshotRetry() {
  CacheWorldMapSnapshot();
}

static int64 GWorldSeqCounter = 0;

void USkaldGameInstance::HandleWorldBeginPlay(UWorld *LoadedWorld) {
  UE_LOG(LogSkald, Log, TEXT("[WorldSeq] Seq=%lld World=%s Event=HandleWorldBeginPlay Token=%s NetMode=%d"), ++GWorldSeqCounter, *GetNameSafe(LoadedWorld), *TravelState.TravelSessionToken, LoadedWorld ? static_cast<int32>(LoadedWorld->GetNetMode()) : -1);
  if (!LoadedWorld || LoadedWorld->GetGameInstance() != this) {
    return;
  }

  if (const auto *Prefs = USkaldGameUserSettings::GetSkaldGameUserSettings())
    Prefs->ApplyAudio(LoadedWorld);

  UE_LOG(LogSkald, Log,
         TEXT("HandleWorldBeginPlay: World=%s NetMode=%d"),
         *GetNameSafe(LoadedWorld),
         static_cast<int32>(LoadedWorld->GetNetMode()));

  const FString CurrentLevel =
      UGameplayStatics::GetCurrentLevelName(this, /*bRemovePrefixString=*/true);

  bool bDetectedBattleMap =
      CurrentLevel.Equals(TEXT("BattleMap"), ESearchCase::IgnoreCase) ||
      CurrentLevel.StartsWith(TEXT("Battle"), ESearchCase::IgnoreCase);

  if (!bDetectedBattleMap) {
    if (const AGameModeBase *GM = LoadedWorld->GetAuthGameMode()) {
      const FString GMClassName = GM->GetClass()->GetName();
      bDetectedBattleMap = GMClassName.Contains(TEXT("BattleGameMode"),
                                                ESearchCase::IgnoreCase);
    }
  }

  // Keep the battle-map state in sync if an actual standalone battle map loads,
  // but do not demote an already-active streamed battle just because the
  // persistent overview world began play. Streamed battles keep the same UWorld
  // and level name, so using CurrentLevel as a negative signal here can clear
  // bIsInBattleMap after the battle level manager already promoted it, leaving
  // player controllers in overview input mode with no battle camera/grid clicks.
  if (bDetectedBattleMap && !bIsInBattleMap) {
    SetBattleMapActive(true);
  }

  SetTravelPending(false);

  if (HasTerminalMatchResult() && CurrentLevel == TEXT("EndScreen")) {
    ShowTerminalMatchResult(LoadedWorld);
    return;
  }


  if (bHasPendingStatusMessage && !PendingStatusMessage.IsEmpty()) {
    ShowGlobalStatusMessage(PendingStatusMessage, 0.f, bPendingStatusPersistent);
    if (!bPendingStatusPersistent) {
      PendingStatusMessage = FText::GetEmpty();
      bHasPendingStatusMessage = false;
    }
  } else if (!ActiveStatusMessage.IsEmpty() && bStatusMessagePersistent) {
    ShowGlobalStatusMessage(ActiveStatusMessage, 0.f, true);
  }

  if (LoadedWorld->GetNetMode() == NM_Client) {
    return;
  }

  LoadedWorld->GetTimerManager().ClearTimer(PendingResumeDelayHandle);

  const bool bShouldResume = ShouldAttemptTravelResume();
  UE_LOG(LogSkald, Log,
         TEXT("HandleWorldBeginPlay: ShouldResume=%d PendingSnapshot=%d CachedTravel=%d CachedWorldMap=%d"),
         bShouldResume ? 1 : 0, PendingTravelTerritories.Num(),
         TravelState.CachedTerritories.Num(), CachedWorldMapTerritories.Num());
  if (bShouldResume) {
    constexpr float TravelResumeDelaySeconds = 2.0f;
    FTimerDelegate DeferredResume = FTimerDelegate::CreateUObject(
        this, &USkaldGameInstance::HandleDeferredTravelResume, LoadedWorld);
    LoadedWorld->GetTimerManager().SetTimer(
        PendingResumeDelayHandle, DeferredResume, TravelResumeDelaySeconds,
        false);
  } else {
    if (PendingResumeWorld.IsValid()) {
      if (UWorld *World = PendingResumeWorld.Get()) {
        World->GetTimerManager().ClearTimer(PendingResumeRetryHandle);
      }
    }
    PendingResumeWorld.Reset();
    LoadedWorld->GetTimerManager().ClearTimer(PendingResumeRetryHandle);
    LoadedWorld->GetTimerManager().ClearTimer(PendingResumeDelayHandle);
  }

  if (bPendingBattleResolution && PendingBattleResolution.bValid) {
    RequestPendingBattleResolution(LoadedWorld);
  }

  if (LoadedWorld->GetNetMode() == NM_Client) {
    return;
  }

  ASkaldGameMode *GameMode = LoadedWorld->GetAuthGameMode<ASkaldGameMode>();
  if (!GameMode) {
    return;
  }

  if (!GameMode->IsWorldInitialized() && bShouldResume) {
    FTimerDelegate InitDelegate = FTimerDelegate::CreateUObject(
        GameMode, &ASkaldGameMode::TryInitializeWorldAndStart);
    LoadedWorld->GetTimerManager().ClearTimer(PendingWorldInitHandle);
    PendingWorldInitHandle = LoadedWorld->GetTimerManager().SetTimerForNextTick(InitDelegate);
  }
}

void USkaldGameInstance::HandleDeferredTravelResume(UWorld *LoadedWorld) {
  UE_LOG(LogSkald, Log, TEXT("[WorldSeq] Seq=%lld World=%s Event=HandleDeferredTravelResume Token=%s NetMode=%d"), ++GWorldSeqCounter, *GetNameSafe(LoadedWorld), *TravelState.TravelSessionToken, LoadedWorld ? static_cast<int32>(LoadedWorld->GetNetMode()) : -1);
  UE_LOG(LogSkald, Log, TEXT("[TravelToken] Token=%s Stage=HandleDeferredTravelResume World=%s Ctx=HandleDeferredTravelResume PayloadValid=%d"), *TravelState.TravelSessionToken, *GetNameSafe(LoadedWorld), TravelState.bValid ? 1 : 0);
  if (!LoadedWorld || LoadedWorld->GetGameInstance() != this) {
    return;
  }

  UE_LOG(LogSkald, Log,
         TEXT("HandleDeferredTravelResume: World=%s NetMode=%d"),
         *GetNameSafe(LoadedWorld),
         static_cast<int32>(LoadedWorld->GetNetMode()));

  LoadedWorld->GetTimerManager().ClearTimer(PendingResumeDelayHandle);

  if (!ShouldAttemptTravelResume()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("HandleDeferredTravelResume: resume no longer required"));
    return;
  }

  UE_LOG(LogSkald, Verbose,
         TEXT("HandleDeferredTravelResume: scheduling resume for %s"),
         *GetNameSafe(LoadedWorld));
  ScheduleTravelResume(LoadedWorld);
}

bool USkaldGameInstance::ShouldAttemptTravelResume() const {
  const bool bHasPendingSnapshot = PendingTravelTerritories.Num() > 0;
  const bool bHasTravelCache =
      TravelState.bValid && TravelState.CachedTerritories.Num() > 0;
  const bool bHasCachedWorldMap = CachedWorldMapTerritories.Num() > 0;
  const bool bHasPendingResolution =
      bPendingBattleResolution || PendingBattleResolution.bValid;
  const bool bShouldResume = bHasPendingSnapshot || bHasTravelCache ||
                             bHasCachedWorldMap || bResumeTurns ||
                             bHasPendingResolution;

  UE_LOG(LogSkald, Verbose,
         TEXT(
             "ShouldAttemptTravelResume: PendingSnapshot=%d TravelCacheValid=%d CachedWorldMap=%d ResumeTurns=%d PendingResolution=%d -> %d"),
         bHasPendingSnapshot ? 1 : 0, bHasTravelCache ? 1 : 0,
         bHasCachedWorldMap ? 1 : 0, bResumeTurns ? 1 : 0,
         bHasPendingResolution ? 1 : 0, bShouldResume ? 1 : 0);

  return bShouldResume;
}

void USkaldGameInstance::ScheduleTravelResume(UWorld *World) {
  if (!World || World->GetNetMode() == NM_Client) {
    UE_LOG(LogSkald, Warning,
           TEXT(
               "ScheduleTravelResume aborted: World=%s NetMode=%d (expected server)"),
           *GetNameSafe(World), World ? static_cast<int32>(World->GetNetMode()) : -1);
    return;
  }

  PendingResumeWorld = World;
  World->GetTimerManager().ClearTimer(PendingResumeRetryHandle);

  FTimerDelegate ResumeDelegate = FTimerDelegate::CreateUObject(
      this, &USkaldGameInstance::AttemptResumeAfterTravel);
  PendingResumeRetryHandle = World->GetTimerManager().SetTimerForNextTick(ResumeDelegate);

  UE_LOG(LogSkald, Log,
         TEXT("ScheduleTravelResume: World=%s PendingSnapshot=%d CachedTravel=%d CachedWorldMap=%d"),
         *GetNameSafe(World), PendingTravelTerritories.Num(),
         TravelState.CachedTerritories.Num(), CachedWorldMapTerritories.Num());
}

void USkaldGameInstance::AttemptResumeAfterTravel() {
  UE_LOG(LogSkald, Log, TEXT("[WorldSeq] Seq=%lld World=%s Event=AttemptResumeAfterTravel Token=%s NetMode=%d"), ++GWorldSeqCounter, *GetNameSafe(GetWorld()), *TravelState.TravelSessionToken, GetWorld() ? static_cast<int32>(GetWorld()->GetNetMode()) : -1);
  UE_LOG(LogSkald, Log, TEXT("[TravelToken] Token=%s Stage=AttemptResumeAfterTravel World=%s Ctx=AttemptResumeAfterTravel PayloadValid=%d"), *TravelState.TravelSessionToken, *GetNameSafe(GetWorld()), TravelState.bValid ? 1 : 0);
  UWorld *World = PendingResumeWorld.IsValid() ? PendingResumeWorld.Get() : nullptr;
  if (!World || World->GetNetMode() == NM_Client) {
    UE_LOG(LogSkald, Warning,
           TEXT("AttemptResumeAfterTravel aborted: World=%s NetMode=%d"),
           *GetNameSafe(World),
           World ? static_cast<int32>(World->GetNetMode()) : -1);
    PendingResumeWorld.Reset();
    return;
  }

  UE_LOG(LogSkald, Log,
         TEXT(
             "AttemptResumeAfterTravel: World=%s PendingSnapshot=%d TravelCache=%d CachedWorldMap=%d ResumeTurns=%d PendingResolution=%d"),
         *GetNameSafe(World), PendingTravelTerritories.Num(),
         TravelState.CachedTerritories.Num(), CachedWorldMapTerritories.Num(),
         bResumeTurns ? 1 : 0,
         (bPendingBattleResolution || PendingBattleResolution.bValid) ? 1 : 0);

  World->GetTimerManager().ClearTimer(PendingResumeRetryHandle);

  if (!ShouldAttemptTravelResume()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("AttemptResumeAfterTravel: resume no longer required"));
    PendingResumeWorld.Reset();
    return;
  }

  ASkaldGameMode *GameMode = World->GetAuthGameMode<ASkaldGameMode>();
  if (!GameMode) {
    UE_LOG(LogSkald, Warning,
           TEXT(
               "AttemptResumeAfterTravel: GameMode missing in %s, retrying shortly"),
           *GetNameSafe(World));
    constexpr float RetryDelaySeconds = 0.05f;
    FTimerDelegate RetryDelegate = FTimerDelegate::CreateUObject(
        this, &USkaldGameInstance::AttemptResumeAfterTravel);
    World->GetTimerManager().SetTimer(PendingResumeRetryHandle, RetryDelegate,
                                      RetryDelaySeconds, false);
    return;
  }

  if (!GameMode->IsWorldInitialized()) {
    UE_LOG(LogSkald, Log,
           TEXT("AttemptResumeAfterTravel: initializing world via %s"),
           *GetNameSafe(GameMode));
    GameMode->TryInitializeWorldAndStart();
    if (!GameMode->IsWorldInitialized()) {
      UE_LOG(LogSkald, Verbose,
             TEXT("AttemptResumeAfterTravel: world still not initialized, scheduling retry"));
      constexpr float RetryDelaySeconds = 0.05f;
      FTimerDelegate RetryDelegate = FTimerDelegate::CreateUObject(
          this, &USkaldGameInstance::AttemptResumeAfterTravel);
      World->GetTimerManager().SetTimer(PendingResumeRetryHandle, RetryDelegate,
                                        RetryDelaySeconds, false);
      return;
    }
  }

  UE_LOG(LogSkald, Log,
         TEXT("AttemptResumeAfterTravel: resume complete for world %s"),
         *GetNameSafe(World));
  PendingResumeWorld.Reset();
}

void USkaldGameInstance::SetActiveBattleGameMode(
    ASkald_BattleGameMode *InGameMode) {
  ASkald_BattleGameMode *Previous = ActiveBattleGameMode.Get();
  if (Previous == InGameMode) {
    return;
  }

  if (!InGameMode) {
    if (Previous) {
      UE_LOG(LogSkald, Log,
             TEXT("GameInstance cleared active battle game mode %s"),
             *GetNameSafe(Previous));
    }
    ActiveBattleGameMode = nullptr;
    return;
  }

  ActiveBattleGameMode = InGameMode;
  UE_LOG(LogSkald, Log,
         TEXT("GameInstance set active battle game mode: %s"),
         *GetNameSafe(InGameMode));
}

void USkaldGameInstance::SetBattleMapActive(bool bInBattleMap) {
  if (bIsInBattleMap == bInBattleMap) {
    return;
  }

  bIsInBattleMap = bInBattleMap;
  UE_LOG(LogSkald, Log, TEXT("GameInstance battle-map active -> %d"),
         bIsInBattleMap ? 1 : 0);
  OnBattleMapStateChanged.Broadcast(bIsInBattleMap);

  if (bIsInBattleMap) {
    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().ClearTimer(TerritorySnapshotRetryHandle);
    } else {
      TerritorySnapshotRetryHandle.Invalidate();
    }
  }
}

void USkaldGameInstance::SeedCombatRandomStream(int32 Seed) {
  CombatRandomStream.Initialize(Seed);
}

void USkaldGameInstance::ApplyDiceRollConfig() {
  InitialiseDiceManager();
}

bool USkaldGameInstance::SetDiceBoardStreamedActive(bool bShouldBeActive) {
  if (!BattleLevelStreamingManager) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance SetDiceBoardStreamedActive failed: Battle level manager missing"));
    return false;
  }

  UWorld* World = GetWorld();
  if (!World) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance SetDiceBoardStreamedActive failed: no active world"));
    return false;
  }

  const bool bSuccess = BattleLevelStreamingManager->SetDiceBoardActive(World, bShouldBeActive);
  UE_LOG(LogSkald, Log, TEXT("GameInstance SetDiceBoardStreamedActive -> %s (success=%s)"),
         bShouldBeActive ? TEXT("active") : TEXT("inactive"),
         bSuccess ? TEXT("true") : TEXT("false"));
  return bSuccess;
}

void USkaldGameInstance::InitialiseDiceManager() {
  USkaldDiceManager *DiceManager = GetSubsystem<USkaldDiceManager>();
  if (!DiceManager) {
    UE_LOG(LogSkald, Warning,
           TEXT("Dice subsystem unavailable during game instance init."));
    return;
  }

  if (DefaultDiceRollConfig.IsNull()) {
    DiceManager->SetConfig(nullptr);
    LoadedDiceRollConfig = nullptr;
    return;
  }

  if (!DefaultDiceRollConfig.IsValid()) {
    LoadedDiceRollConfig = DefaultDiceRollConfig.LoadSynchronous();
  } else {
    LoadedDiceRollConfig = DefaultDiceRollConfig.Get();
  }

  if (!LoadedDiceRollConfig) {
    UE_LOG(LogSkald, Warning,
           TEXT("Failed to load dice roll config '%s'"),
           *DefaultDiceRollConfig.ToString());
    return;
  }

  DiceManager->SetConfig(LoadedDiceRollConfig);
}

void USkaldGameInstance::ShowDeployWidget() {
  UWorld *World = GetWorld();
  ASkaldPlayerController *LocalSkaldPC = nullptr;
  if (World) {
    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator();
         It; ++It) {
      if (ASkaldPlayerController *Candidate = Cast<ASkaldPlayerController>(It->Get())) {
        if (Candidate->IsLocalController() && Candidate->IsLocalPlayerController()) {
          if (const ASkaldPlayerState *PlayerState =
                  Candidate->GetPlayerState<ASkaldPlayerState>()) {
            if (PlayerState->bIsAI) {
              continue;
            }
          }
          LocalSkaldPC = Candidate;
          break;
        }
      }
    }
  }

  if (!LocalSkaldPC) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ShowDeployWidget skipped: no eligible local human player controller."));
    return;
  }

  if (!DeployWidget) {
    TSubclassOf<UUserWidget> WidgetClass = DeployWidgetClass;
    if (!WidgetClass) {
      UE_LOG(LogSkald, Warning,
             TEXT("ShowDeployWidget: DeployWidgetClass not set."));
      return;
    }

    if (ULocalPlayer* LocalPlayer = LocalSkaldPC->GetLocalPlayer()) {
      DeployWidget = CreateWidget<UUserWidget>(LocalSkaldPC, WidgetClass);
    } else {
      UE_LOG(LogSkald, Warning,
             TEXT("ShowDeployWidget skipped: local controller has no LocalPlayer."));
      return;
    }
  }

  if (!DeployWidget) {
    return;
  }

  if (!DeployWidget->IsInViewport()) {
    DeployWidget->AddToViewport();
    FocusWidgetUIOnly(LocalSkaldPC, DeployWidget);
  }
}

void USkaldGameInstance::HideDeployWidget() {
  if (!DeployWidget) {
    return;
  }

  if (DeployWidget->IsInViewport()) {
    DeployWidget->RemoveFromParent();
  }

  if (UWorld *World = GetWorld()) {
    if (ASkaldPlayerController *PC =
            Cast<ASkaldPlayerController>(World->GetFirstPlayerController())) {
      PC->ShowMainHUD();
    }
  }
}

void USkaldGameInstance::HandleNetworkFailure(
    UWorld *World, UNetDriver * /*Driver*/,
    ENetworkFailure::Type /*FailureType*/, const FString &ErrorString) {
  if (bIsShuttingDown || (World && World != GetWorld())) return;
  UE_LOG(LogSkald, Error, TEXT("Network failure detected: %s"), *ErrorString);
  if (GEngine) {
    GEngine->AddOnScreenDebugMessage(
        -1, 5.f, FColor::Red,
        FString::Printf(TEXT("Network failure: %s"), *ErrorString));
  }

  bIsMultiplayer = false;
  bIsHost = false;

  // Network failures are forced shutdowns that bypass host intent checks.
  EndMultiplayerSession(/*bHostInitiated=*/false, TEXT("NetworkFailure"),
                        /*bForceShutdown=*/true);
}

void USkaldGameInstance::EnableControlChannelDiagnostics() const {
#if !NO_LOGGING
  UE_LOG(LogSkald, Log,
         TEXT("Enabling verbose net driver logging for ControlChannel close tracing."));
  UE_SET_LOG_VERBOSITY(LogNet, VeryVerbose);
  UE_SET_LOG_VERBOSITY(LogNetTraffic, VeryVerbose);
  UE_SET_LOG_VERBOSITY(LogNetPartialBunch, VeryVerbose);
  UE_SET_LOG_VERBOSITY(LogHandshake, VeryVerbose);
  UE_SET_LOG_VERBOSITY(LogNetDormancy, Verbose);
#endif
}

void USkaldGameInstance::ResetSessionData() { ResetSessionState(); }

void USkaldGameInstance::EndMultiplayerSession(bool bHostInitiated,
                                               const FString &Reason,
                                               bool bForceShutdown) {
  UWorld *World = GetWorld();
  const ENetMode NetMode = World ? World->GetNetMode() : NM_Standalone;
  const FString ReasonString = Reason.IsEmpty() ? TEXT("Unspecified") : Reason;

  UE_LOG(LogSkald, Warning,
         TEXT("[SESSION END] Requested | Reason=%s | HostInitiated=%s | Force=%s | NetMode=%d"),
         *ReasonString, bHostInitiated ? TEXT("true") : TEXT("false"),
         bForceShutdown ? TEXT("true") : TEXT("false"), static_cast<int32>(NetMode));

  // Prevent implicit shutdowns during multiplayer play unless explicitly forced
  // (e.g. network failure) or requested by the host.
  if (!bForceShutdown && bIsMultiplayer && NetMode != NM_Standalone &&
      !bHostInitiated) {
    UE_LOG(LogSkald, Warning,
           TEXT("EndMultiplayerSession ignored: request not host-initiated while in multiplayer (Reason=%s)."),
           *ReasonString);
    return;
  }

  const ASkaldGameState *MatchState = World ? World->GetGameState<ASkaldGameState>() : nullptr;
  const auto *LocalController = World ? Cast<ASkaldPlayerController>(World->GetFirstPlayerController()) : nullptr;
  const ASkaldPlayerState *LocalState = LocalController
      ? LocalController->GetPlayerState<ASkaldPlayerState>() : nullptr;
  const ATurnManager *Turns = LocalController ? LocalController->GetTurnManager() : nullptr;
  const bool bVoluntaryDefeat = bHostInitiated && NetMode != NM_Standalone &&
      Turns && Turns->GetCurrentPhase() != ETurnPhase::ArmyPlacement &&
      MatchState && MatchState->ActivePlayerId > 0 && !MatchState->HasTerminalMatchResult() &&
      !HasTerminalMatchResult() && LocalState && !LocalState->IsEliminated && !LocalState->bIsAI;
  const int32 LeavingId = bVoluntaryDefeat ? LocalState->GetStablePlayerId() : INDEX_NONE;
  ResetSessionState();

  if (bVoluntaryDefeat) {
    UE_LOG(LogSkald, Log, TEXT("[MatchAbandonment] Local=%d Result=Defeat"), LeavingId);
    QueuePendingStatusMessage(NSLOCTEXT("SkaldMatch", "AbandonmentDefeat",
        "Defeat. You left the match."), false);
  }

  if (ShouldBypassLobbyTransition()) {
    UE_LOG(LogSkald, Log,
           TEXT("EndMultiplayerSession: bypassing lobby travel while battle payload is pending (Reason=%s)."),
           *ReasonString);
    return;
  }

  if (!World) {
    return;
  }

  const FString CurrentLevelName =
      UGameplayStatics::GetCurrentLevelName(World, /*bRemovePrefix=*/true);
  const bool bAlreadyInLobby = CurrentLevelName.Equals(TEXT("Skald_Lobby"));

  // Explicitly leaving a network lobby must actually disconnect and load the
  // local menu, even though the network map has the same asset name.
  if (!bAlreadyInLobby || (ReasonString == TEXT("LeaveLobby") && NetMode != NM_Standalone)) {
    const FName LobbyMap(TEXT("/Game/Blueprints/Maps/Skald_Lobby"));
    UGameplayStatics::OpenLevel(World, LobbyMap);
  }
}

void USkaldGameInstance::RecordTerminalMatchResult(int32 WinnerId, int32 LocalPlayerId) {
  if (WinnerId < 0 || HasTerminalMatchResult()) {
    return;
  }
  FinalMatchWinnerId = WinnerId;
  FinalMatchLocalPlayerId = LocalPlayerId;
  UE_LOG(LogSkald, Log, TEXT("[MatchTerminal] Winner=%d Local=%d Result=%s"),
         WinnerId, LocalPlayerId, IsFinalMatchDraw() ? TEXT("Draw")
             : (DidLocalPlayerWinMatch() ? TEXT("Victory") : TEXT("Defeat")));
}

void USkaldGameInstance::ShowTerminalMatchResult(UWorld *LoadedWorld) {
  UGameViewportClient *Viewport = GetGameViewportClient();
  if (!Viewport || TerminalMatchWidget.IsValid() || LoadedWorld->IsNetMode(NM_DedicatedServer)) {
    return;
  }
  HideGlobalStatusMessage();
  FText Outcome = NSLOCTEXT("SkaldMatch", "Defeat", "Defeat");
  if (IsFinalMatchDraw()) {
    Outcome = NSLOCTEXT("SkaldMatch", "Draw", "Draw");
  } else if (DidLocalPlayerWinMatch()) {
    Outcome = NSLOCTEXT("SkaldMatch", "Victory", "Victory");
  }
  TerminalMatchWidget = SNew(SOverlay)
      + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
      [
        SNew(SBorder).Padding(FMargin(28.f))
        [
          SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 16.f)
          [ SNew(STextBlock).Text(Outcome) ]
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
          [
            SNew(SButton)
                .Text(NSLOCTEXT("SkaldMatch", "ReturnToMenu", "Return to main menu"))
                .OnClicked_Lambda([WeakGame = TWeakObjectPtr<USkaldGameInstance>(this)]() {
                  if (USkaldGameInstance *Game = WeakGame.Get()) {
                    Game->ReturnToMainMenu();
                  }
                  return FReply::Handled();
                })
          ]
        ]
      ];
  Viewport->AddViewportWidgetContent(TerminalMatchWidget.ToSharedRef(), 110);
  if (APlayerController *PC = LoadedWorld->GetFirstPlayerController()) {
    PC->bShowMouseCursor = true;
    PC->SetInputMode(FInputModeGameAndUI());
  }
}

void USkaldGameInstance::ReturnToMainMenu() {
  EndMultiplayerSession(/*bHostInitiated=*/true, TEXT("ReturnToMainMenu"));
}

void USkaldGameInstance::RequestPendingBattleResolution(UWorld *LoadedWorld) {
  if (!bPendingBattleResolution || !PendingBattleResolution.bValid) {
    return;
  }

  UWorld *World = LoadedWorld ? LoadedWorld : GetWorld();
  if (!World) {
    return;
  }

  World->GetTimerManager().ClearTimer(PendingBattleResolutionKickoffHandle);

  FTimerDelegate ResolveDelegate = FTimerDelegate::CreateWeakLambda(
      this, [this]() { AttemptResolvePendingBattle(0); });
  PendingBattleResolutionKickoffHandle = World->GetTimerManager().SetTimerForNextTick(ResolveDelegate);
}

void USkaldGameInstance::AttemptResolvePendingBattle(int32 Attempt) {
  if (!bPendingBattleResolution || !PendingBattleResolution.bValid) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World || World->GetNetMode() == NM_Client) {
    return;
  }

  ATurnManager *TurnManager = nullptr;
  if (ASkaldGameMode *GameMode = World->GetAuthGameMode<ASkaldGameMode>()) {
    TurnManager = GameMode->GetTurnManager();
  }
  if (!TurnManager) {
    if (AActor *Actor =
            UGameplayStatics::GetActorOfClass(World, ATurnManager::StaticClass())) {
      TurnManager = Cast<ATurnManager>(Actor);
    }
  }

  if (TurnManager) {
    World->GetTimerManager().ClearTimer(PendingBattleResolutionKickoffHandle);
    TurnManager->ResolveGridBattleResult();
    return;
  }

  constexpr int32 MaxAttempts = 40;
  if (Attempt + 1 >= MaxAttempts) {
    UE_LOG(LogSkald, Warning,
           TEXT("GameInstance pending battle resolution could not locate a turn manager after %d attempts."),
           Attempt + 1);
    return;
  }

  constexpr float RetryDelaySeconds = 0.05f;
  FTimerDelegate RetryDelegate = FTimerDelegate::CreateWeakLambda(
      this, [this, Attempt]() { AttemptResolvePendingBattle(Attempt + 1); });
  World->GetTimerManager().SetTimer(PendingBattleResolutionKickoffHandle,
                                    RetryDelegate, RetryDelaySeconds, false);
}

void USkaldGameInstance::ResetSessionState() {
  // Retire old-world callbacks before resetting the persistent game instance.
  if (UWorld *ResumeWorld = PendingResumeWorld.Get(); ResumeWorld && ResumeWorld != GetWorld()) {
    FTimerHandle Retry = PendingResumeRetryHandle;
    FTimerHandle Delay = PendingResumeDelayHandle;
    ResumeWorld->GetTimerManager().ClearTimer(Retry);
    ResumeWorld->GetTimerManager().ClearTimer(Delay);
  }
  if (UWorld *World = GetWorld()) {
    auto &Timers = World->GetTimerManager();
    Timers.ClearTimer(PendingWorldInitHandle);
    Timers.ClearTimer(PendingResumeDelayHandle);
    Timers.ClearTimer(PendingBattleResolutionKickoffHandle);
    Timers.ClearTimer(PendingResumeRetryHandle);
    Timers.ClearTimer(TerritorySnapshotRetryHandle);
  }
  PendingWorldInitHandle.Invalidate();
  PendingResumeWorld.Reset();
  PendingResumeDelayHandle.Invalidate();
  PendingBattleResolutionKickoffHandle.Invalidate();
  PendingResumeRetryHandle.Invalidate();
  TerritorySnapshotRetryHandle.Invalidate();
  if (auto *Dice = GetSubsystem<USkaldDiceManager>()) {
    Dice->ResetMatchRolls();
  }

  if (TerminalMatchWidget.IsValid()) {
    if (UGameViewportClient *Viewport = GetGameViewportClient()) {
      Viewport->RemoveViewportWidgetContent(TerminalMatchWidget.ToSharedRef());
    }
    TerminalMatchWidget.Reset();
  }
  FinalMatchWinnerId = INDEX_NONE;
  FinalMatchLocalPlayerId = INDEX_NONE;

  // Clear any per-session state so a fresh lobby is created.
  JoinAddress.Empty();
  AIPlayersToSpawn = 0;
  bIsMultiplayer = false;
  bIsHost = false;
  Faction = ESkaldFaction::Human;
  TakenFactions.Empty();
  PendingLobbyAIPlayers.Reset();
  PendingLobbyPlayers.Reset();
  ExpectedLobbyPlayerCount = 0;
  bTurnStateFrozenForTravel = false;
  bResumeTurns = false;
  LoadedSaveGame = nullptr;
  PendingBattle = FS_BattlePayload();
  PendingBattleResolution = FGridBattleResolution();
  bPendingBattleResolution = false;
  GridBattleManager = nullptr;
  PendingReturnMap.Reset();
  CachedWorldMapTerritories.Empty();
  PendingTravelTerritories.Empty();
  TravelState = FSkaldTravelState();
  const auto PreviousMode = ActiveBattleGameMode;
  if (BattleLevelStreamingManager) {
    BattleLevelStreamingManager->ResetForMatchExit();
  }
  if (ASkald_BattleGameMode *BattleGM = PreviousMode.Get()) {
    if (!BattleGM->IsActorBeingDestroyed()) {
      BattleGM->Destroy();
    }
  }
  SetActiveBattleGameMode(nullptr);
  SetBattleMapActive(false);
  SetTravelPending(false);
  SeedCombatRandomStream(FMath::Rand());
  SavedTurnIndex = 0;
  SavedTurnPlayerId = 0;
  SavedTurnPhase = ETurnPhase::Reinforcement;
  if (DeployWidget) {
    DeployWidget->RemoveFromParent();
    DeployWidget = nullptr;
  }

  ActiveStatusMessage = FText::GetEmpty();
  bStatusMessagePersistent = false;
  PendingStatusMessage = FText::GetEmpty();
  bHasPendingStatusMessage = false;
  bPendingStatusPersistent = true;
  ActiveStatusMessageDuration = 0.f;
  OnFactionsUpdated.Broadcast();
}

bool USkaldGameInstance::ConsumePendingLobbyPlayerData(int32 PlayerId,
                                                       const FString &InDisplayName,
                                                       FS_PlayerData &OutData) {
  auto Normalise = [](const FString &InValue) {
    FString Result = InValue;
    Result.TrimStartAndEndInline();
    Result.ToLowerInline();
    return Result;
  };

  int32 MatchedIndex = INDEX_NONE;
  if (PlayerId > 0) {
    MatchedIndex = PendingLobbyPlayers.IndexOfByPredicate(
        [PlayerId](const FS_PlayerData &Data) { return Data.PlayerID == PlayerId; });
  }

  if (MatchedIndex == INDEX_NONE) {
    const FString NormalisedName = Normalise(InDisplayName);
    if (!NormalisedName.IsEmpty()) {
      MatchedIndex = PendingLobbyPlayers.IndexOfByPredicate(
          [&NormalisedName, &Normalise](const FS_PlayerData &Data) {
            return Normalise(Data.DisplayName) == NormalisedName ||
                   Normalise(Data.PlayerName) == NormalisedName;
          });
    }
  }

  if (MatchedIndex == INDEX_NONE) {
    return false;
  }

  OutData = PendingLobbyPlayers[MatchedIndex];
  PendingLobbyPlayers.RemoveAtSwap(MatchedIndex);
  return true;
}
