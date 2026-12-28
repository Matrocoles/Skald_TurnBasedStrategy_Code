#include "Skald_BattleLevelManager.h"

#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/LevelStreaming.h"
#include "Containers/Ticker.h"
#include "Engine/Level.h"
#include "UObject/Package.h"
#include "Engine/LevelStreamingDynamic.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Skald_BattleGameMode.h"
#include "Skald_GameInstance.h"
#include "Skald_PlayerCharacter.h"
#include "SkaldLogging.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/SoftObjectPtr.h"

namespace
{
static ULevelStreaming *FindStreamingLevelFor(ULevel *Level)
{
  if (!Level) {
    return nullptr;
  }

  UWorld *OwningWorld = Level->GetWorld();
  if (!OwningWorld) {
    return nullptr;
  }

  for (ULevelStreaming *StreamingLevel : OwningWorld->GetStreamingLevels()) {
    if (StreamingLevel && StreamingLevel->GetLoadedLevel() == Level) {
      return StreamingLevel;
    }
  }

  return nullptr;
}


static APlayerStart *FindOverviewPlayerStart(UWorld *World, const TSoftObjectPtr<UWorld> &ConfiguredOverviewLevel)
{
  if (!World) {
    return nullptr;
  }

  const FString OverviewPackage = ConfiguredOverviewLevel.ToSoftObjectPath().GetLongPackageName();
  APlayerStart *FallbackStart = nullptr;

  for (TActorIterator<APlayerStart> It(World); It; ++It) {
    APlayerStart *Start = *It;
    if (!Start) {
      continue;
    }

    if (!FallbackStart) {
      FallbackStart = Start;
    }

    if (OverviewPackage.IsEmpty()) {
      continue;
    }

    const ULevel *StartLevel = Start->GetLevel();
    const UPackage *LevelPackage = StartLevel ? StartLevel->GetOutermost() : nullptr;
    const FString StartPackage = LevelPackage ? LevelPackage->GetName() : FString();
    if (StartPackage.Equals(OverviewPackage, ESearchCase::IgnoreCase) ||
        StartPackage.StartsWith(OverviewPackage + TEXT("."), ESearchCase::IgnoreCase)) {
      return Start;
    }
  }

  return FallbackStart;
}

static FString ResolveStreamingLevelPackageName(const ULevelStreaming *Level)
{
  if (!Level)
  {
    return FString();
  }

  FString PackageName = Level->GetWorldAssetPackageName();
  if (PackageName.IsEmpty())
  {
    PackageName = Level->GetWorldAsset().ToSoftObjectPath().GetLongPackageName();
  }

  if (!PackageName.IsEmpty())
  {
    FString LongPackageName;
    if (FPackageName::TryConvertFilenameToLongPackageName(PackageName, LongPackageName))
    {
      PackageName = MoveTemp(LongPackageName);
    }
  }

  return PackageName;
}
} // namespace

void USkaldBattleLevelManager::Initialise(USkaldGameInstance *InOwner) {

  OwningInstance = InOwner;
}

void USkaldBattleLevelManager::ConfigurePersistentSublevels(
    const TSoftObjectPtr<UWorld>& InOverviewLevel,
    const TSoftObjectPtr<UWorld>& InDiceBoardLevel) {
  ConfiguredOverviewLevel = InOverviewLevel;
  ConfiguredDiceBoardLevel = InDiceBoardLevel;
  UE_LOG(LogSkald, Log,
         TEXT("BattleLevelManager: configured persistent sublevels (overview=%s dice=%s)"),
         *ConfiguredOverviewLevel.ToString(), *ConfiguredDiceBoardLevel.ToString());
}

bool USkaldBattleLevelManager::RequestBattleLevel(
    UWorld *World, const TSoftObjectPtr<UWorld> &BattleLevel,
    const FS_BattlePayload &BattlePayload) {
  if (!World) {
    UE_LOG(LogSkald, Warning,
           TEXT("BattleLevelManager RequestBattleLevel failed: World is null"));
    return false;
  }

  TSoftObjectPtr<UWorld> LevelToStream = BattleLevel;
  if (LevelToStream.IsNull()) {
    LevelToStream = TSoftObjectPtr<UWorld>(
        FSoftObjectPath(TEXT("/Game/Blueprints/Maps/Skald_BM_Desert_01.Skald_BM_Desert_01")));
  }

  if (!LevelToStream.ToSoftObjectPath().IsValid()) {
    UE_LOG(LogSkald, Warning,
           TEXT("BattleLevelManager RequestBattleLevel failed: Battle level asset invalid"));
    return false;
  }

  if (ActiveStreamingLevel.IsValid()) {
    const bool bMatchesRequestedLevel =
        RequestedBattleLevel.ToSoftObjectPath() == LevelToStream.ToSoftObjectPath();

    if (!bMatchesRequestedLevel) {
      UE_LOG(LogSkald, Warning,
             TEXT("BattleLevelManager RequestBattleLevel ignored: battle level already active"));
      return false;
    }

    if (!bActiveLevelShouldBeLoaded) {
      UE_LOG(LogSkald, Warning,
             TEXT("BattleLevelManager RequestBattleLevel retry ignored: battle level currently unloading"));
      return false;
    }

    // A streaming request is already in flight for the desired level, so treat
    // the retry as a success and refresh any pending state without issuing a
    // second load request. This prevents fallback OpenLevel travel from
    // tearing down the overworld when additional controllers retry.
    RequestedBattleLevel = LevelToStream;
    PendingPayload = BattlePayload;
    bActiveLevelShouldBeLoaded = true;

    const bool bLevelAlreadyReady =
        PromoteLoadedBattleLevelIfReady(TEXT("RequestBattleLevelReuse"));

    if (USkaldGameInstance *GI = OwningInstance.Get()) {
      GI->SetTravelPending(!bLevelAlreadyReady);
    }

    RegisterStreamingTicker();

    UE_LOG(LogSkald, Log,
           TEXT("BattleLevelManager: Battle level %s already streaming, reusing active request"),
           *LevelToStream.ToString());
    return true;
  }

  FString MapName = LevelToStream.ToString();
  if (MapName.IsEmpty()) {
    MapName = TEXT("/Game/Blueprints/Maps/Skald_BM_Desert_01");
  }

  ULevelStreaming *StreamingLevel = nullptr;
  bool bLoadSuccess = false;

  const FSoftObjectPath RequestedPath = LevelToStream.ToSoftObjectPath();
  const FString RequestedPackage = RequestedPath.GetLongPackageName();
  const FString RequestedAssetName = RequestedPath.GetAssetName();
  for (ULevelStreaming *ExistingLevel : World->GetStreamingLevels()) {
    if (!ExistingLevel) {
      continue;
    }

    FString ExistingPackage = ExistingLevel->GetWorldAssetPackageName();
    if (ExistingPackage.IsEmpty()) {
      ExistingPackage = ExistingLevel->GetWorldAsset().ToSoftObjectPath().GetLongPackageName();
    }

    FString ExistingAssetName;
    if (ExistingPackage.IsEmpty()) {
      ExistingAssetName = ExistingLevel->GetWorldAsset().ToSoftObjectPath().GetAssetName();
    } else {
      ExistingAssetName = FPackageName::GetShortName(ExistingPackage);
    }

    const bool bPackageMatches = !RequestedPackage.IsEmpty() &&
                                 ExistingPackage.Equals(RequestedPackage, ESearchCase::IgnoreCase);
    const bool bAssetMatches = !RequestedAssetName.IsEmpty() &&
                               ExistingAssetName.Equals(RequestedAssetName, ESearchCase::IgnoreCase);

    if (bPackageMatches || bAssetMatches) {
      StreamingLevel = ExistingLevel;
      bLoadSuccess = true;
      const FString LevelLabel = !ExistingPackage.IsEmpty() ? ExistingPackage : ExistingAssetName;
      UE_LOG(LogSkald, Log,
             TEXT("BattleLevelManager: Using existing streaming level %s"),
             *LevelLabel);
      break;
    }
  }

  if (!StreamingLevel) {
    FVector SpawnLocation = FVector::ZeroVector;
    FRotator SpawnRotation = FRotator::ZeroRotator;
    StreamingLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
        World, LevelToStream, SpawnLocation, SpawnRotation, bLoadSuccess);
  }

  if (StreamingLevel && !bLoadSuccess) {
    StreamingLevel = nullptr;
  }

  if ((!StreamingLevel || !bLoadSuccess) && !RequestedPackage.IsEmpty()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("BattleLevelManager: Dynamic load failed for %s, attempting manual streaming"),
           *RequestedPackage);

    if (!StreamingLevel) {
      ULevelStreamingDynamic *DynamicStreaming =
          NewObject<ULevelStreamingDynamic>(World, NAME_None, RF_Transient);

      if (DynamicStreaming) {
        DynamicStreaming->SetWorldAssetByPackageName(FName(*RequestedPackage));
        DynamicStreaming->SetShouldBeVisible(false);
        DynamicStreaming->SetShouldBeLoaded(false);
        DynamicStreaming->LevelTransform = FTransform::Identity;

        World->AddStreamingLevel(DynamicStreaming);
        StreamingLevel = DynamicStreaming;
      }
    }

    if (StreamingLevel) {
      bLoadSuccess = true;
    }
  }

  if (!StreamingLevel || !bLoadSuccess) {
    UE_LOG(LogSkald, Error,
           TEXT("BattleLevelManager RequestBattleLevel failed: Could not stream battle level"));
    return false;
  }

  RequestedBattleLevel = LevelToStream;
  PendingPayload = BattlePayload;
  ActiveStreamingLevel = StreamingLevel;
  bActiveLevelShouldBeLoaded = true;
  bActiveLevelVisibilityRequested = false;
  bActiveLevelActivationComplete = false;

  if (USkaldGameInstance *GI = OwningInstance.Get()) {
    // Keep the battle-map flag false while the streamed sublevel is only
    // requested/loading. HandleLevelLoaded promotes it after the level has been
    // loaded, made visible, and non-battle levels have been hidden.
    GI->SetTravelPending(true);
  }

  RegisterWorldDelegates();
  RegisterStreamingTicker();

  StreamingLevel->SetShouldBeVisible(false);
  StreamingLevel->SetShouldBeLoaded(true);
  World->UpdateLevelStreaming();

  PromoteLoadedBattleLevelIfReady(TEXT("RequestBattleLevelInitial"));

  UE_LOG(LogSkald, Log,
         TEXT("BattleLevelManager: Streaming battle level %s"), *MapName);
  return true;
}

void USkaldBattleLevelManager::ResetForMatchExit() {
  // The old world is leaving. Do not let its asynchronous unload complete
  // in the next session or request another return trip to the overview.
  UnregisterWorldDelegates();
  UnregisterStreamingTicker();
  if (auto *Dice = ActiveDiceStreamingLevel.Get()) {
    Dice->SetShouldBeVisible(false);
  }
  ActiveDiceStreamingLevel.Reset();
  if (auto *Battle = ActiveStreamingLevel.Get()) {
    Battle->SetShouldBeVisible(false);
    Battle->SetShouldBeLoaded(false);
  }
  HandleLevelUnloaded(false);
}

void USkaldBattleLevelManager::ReleaseBattleLevel() {
  if (!ActiveStreamingLevel.IsValid()) {
    UnregisterWorldDelegates();
    UnregisterStreamingTicker();
    RestoreNonBattleLevels();
    RestoreLocalBattleCameraStates();
    bActiveLevelShouldBeLoaded = false;
    bActiveLevelVisibilityRequested = false;
    bActiveLevelActivationComplete = false;
    return;
  }

  if (!bActiveLevelShouldBeLoaded && !bActiveLevelVisibilityRequested &&
      !bActiveLevelActivationComplete) {
    UE_LOG(LogSkald, Verbose,
           TEXT("BattleLevelManager: ReleaseBattleLevel ignored; battle level is already unloading"));
    return;
  }

  if (USkaldGameInstance *GI = OwningInstance.Get()) {
    GI->SetTravelPending(true);
  }

  // UpdateLevelStreaming can synchronously invoke HandleLevelUnloaded.
  // Publish the transition before entering engine callbacks.
  bActiveLevelShouldBeLoaded = false;
  bActiveLevelVisibilityRequested = false;
  bActiveLevelActivationComplete = false;

  if (ULevelStreaming *StreamingLevel = ActiveStreamingLevel.Get()) {
    StreamingLevel->SetShouldBeVisible(false);
    StreamingLevel->SetShouldBeLoaded(false);
    if (UWorld *World = StreamingLevel->GetWorld()) {
      World->UpdateLevelStreaming();
    }
  }

  UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Unloading battle level"));

}

bool USkaldBattleLevelManager::SetDiceBoardActive(UWorld* World, bool bShouldBeActive) {
  if (!World) {
    UE_LOG(LogSkald, Warning, TEXT("BattleLevelManager: SetDiceBoardActive failed (world is null)"));
    return false;
  }

  if (ConfiguredDiceBoardLevel.IsNull()) {
    UE_LOG(LogSkald, Warning, TEXT("BattleLevelManager: SetDiceBoardActive failed (dice board level is not configured)"));
    return false;
  }

  if (bShouldBeActive) {
    ULevelStreaming* DiceStreamingLevel = ActiveDiceStreamingLevel.Get();
    if (!DiceStreamingLevel &&
        !ResolveOrStreamLevel(World, ConfiguredDiceBoardLevel, DiceStreamingLevel, TEXT("DiceBoard"))) {
      return false;
    }

    ActiveDiceStreamingLevel = DiceStreamingLevel;
    DiceStreamingLevel->SetShouldBeLoaded(true);
    DiceStreamingLevel->SetShouldBeVisible(true);
    ApplyVisibilityForCurrentMode();
    HideNonBattleLevels();
    UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Dice board activated as streamed sublevel"));
    return true;
  }

  if (ULevelStreaming* DiceStreamingLevel = ActiveDiceStreamingLevel.Get()) {
    DiceStreamingLevel->SetShouldBeVisible(false);
    ApplyVisibilityForCurrentMode();
    RestoreNonBattleLevels();
    UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Dice board hidden"));
  }
  ActiveDiceStreamingLevel.Reset();
  return true;
}

void USkaldBattleLevelManager::HandleLevelLoaded() {
  if (!ActiveStreamingLevel.IsValid()) {
    return;
  }

  if (!bActiveLevelShouldBeLoaded) {
    return;
  }

  bLastKnownLoadedState = true;

  if (LevelAddedToWorldHandle.IsValid()) {
    FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedToWorldHandle);
    LevelAddedToWorldHandle.Reset();
  }

  ULevelStreaming *StreamingLevel = ActiveStreamingLevel.Get();
  if (!StreamingLevel) {
    return;
  }

  if (!bActiveLevelVisibilityRequested) {
    StreamingLevel->SetShouldBeVisible(true);
    bActiveLevelVisibilityRequested = true;
    if (UWorld* World = StreamingLevel->GetWorld()) {
      World->UpdateLevelStreaming();
    }
    HideNonBattleLevels();
    UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Battle level streamed; visibility requested"));
  }

  if (!StreamingLevel->IsLevelVisible()) {
    return;
  }

  if (bActiveLevelActivationComplete) {
    return;
  }

  UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Battle level streamed and visible"));
  UE_LOG(LogSkald, Display, TEXT("[CampaignReturn] Visible Map=%s Instance=%s"), *RequestedBattleLevel.ToString(),
         *GetNameSafe(StreamingLevel->GetLoadedLevel() ? StreamingLevel->GetLoadedLevel()->GetOutermost() : nullptr));

  if (USkaldGameInstance *GI = OwningInstance.Get()) {
    // Do not publish the battle map as active until after the streamed level
    // has a battle game mode and activation callbacks have run.  Several
    // controllers immediately reconcile input/turn state when bIsInBattleMap
    // flips; doing that before the sublevel BattleGameMode bootstraps leaves
    // fighter selection and AI automation observing a half-initialized battle.
    if (!GI->GetActiveBattleGameMode() && ActiveStreamingLevel.IsValid()) {
      UWorld *OwningWorld = ActiveStreamingLevel->GetWorld();
      ULevel *LoadedLevel = ActiveStreamingLevel->GetLoadedLevel();
      if (OwningWorld && LoadedLevel && OwningWorld->GetNetMode() != NM_Client) {
        ASkald_BattleGameMode *ExistingBattleGM = nullptr;
        for (AActor *LevelActor : LoadedLevel->Actors) {
          ASkald_BattleGameMode *CandidateBattleGM = Cast<ASkald_BattleGameMode>(LevelActor);
          if (CandidateBattleGM) {
            ExistingBattleGM = CandidateBattleGM;
            break;
          }
        }

        if (ExistingBattleGM) {
          ActiveBattleGameMode = ExistingBattleGM;
          GI->SetActiveBattleGameMode(ExistingBattleGM);
          UE_LOG(LogSkald, Log,
                 TEXT("BattleLevelManager: Reusing existing battle game mode actor %s from streamed level."),
                 *GetNameSafe(ExistingBattleGM));
        }

        TSubclassOf<ASkald_BattleGameMode> BattleGameModeClass = nullptr;
        if (AWorldSettings *WorldSettings = LoadedLevel->GetWorldSettings()) {
          UClass *DefaultGameModeClass = nullptr;

          if (UClass *ResolvedClass = WorldSettings->DefaultGameMode.Get()) {
            DefaultGameModeClass = ResolvedClass;
          }

          if (DefaultGameModeClass) {
            const FString DefaultClassPath = DefaultGameModeClass->GetPathName();
            UE_LOG(LogSkald, Log,
                   TEXT("BattleLevelManager: Level %s default GameMode=%s (%s)"),
                   *GetNameSafe(LoadedLevel), *GetNameSafe(DefaultGameModeClass),
                   *DefaultClassPath);

            const bool bMatchesCanonicalBlueprint =
                DefaultClassPath.Contains(TEXT("Skald_BattleGameMode_SC"));
            const bool bMatchesLegacyTypoBlueprint =
                DefaultClassPath.Contains(TEXT("Skald_BatlleGameMode_SC"));
            if (!bMatchesCanonicalBlueprint && !bMatchesLegacyTypoBlueprint) {
              UE_LOG(LogSkald, Warning,
                     TEXT("BattleLevelManager: Expected Skald_BattleGameMode_SC (or legacy Skald_BatlleGameMode_SC) as the default battle GameMode for streamed maps."));
            }

            if (DefaultGameModeClass->IsChildOf(
                    ASkald_BattleGameMode::StaticClass())) {
              BattleGameModeClass = DefaultGameModeClass;
            } else {
              UE_LOG(LogSkald, Warning,
                     TEXT("BattleLevelManager: Default GameMode is not derived from Skald_BattleGameMode."));
            }
          }
        }

        if (!BattleGameModeClass ||
            BattleGameModeClass == ASkald_BattleGameMode::StaticClass()) {
          static const TSoftClassPtr<ASkald_BattleGameMode>
              BlueprintBattleGameModeClass(
                  FSoftObjectPath(TEXT("/Game/C++_BPs/Skald_BatlleGameMode_SC.Skald_BatlleGameMode_SC_C")));

          if (!BlueprintBattleGameModeClass.IsNull()) {
            if (UClass *LoadedClass = BlueprintBattleGameModeClass.LoadSynchronous()) {
              BattleGameModeClass = LoadedClass;
            } else {
              UE_LOG(LogSkald, Warning,
                     TEXT("BattleLevelManager: Failed to load Skald_BatlleGameMode_SC blueprint. Falling back to C++ class."));
            }
          }
        }

        if (!BattleGameModeClass) {
          BattleGameModeClass = ASkald_BattleGameMode::StaticClass();
          UE_LOG(LogSkald, Warning,
                 TEXT("BattleLevelManager: Falling back to native Skald_BattleGameMode for battle map."));
        }

        if (BattleGameModeClass && !ExistingBattleGM) {
          const FTransform SpawnTransform = FTransform::Identity;
          FActorSpawnParameters SpawnParams;
          SpawnParams.SpawnCollisionHandlingOverride =
              ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
          SpawnParams.OverrideLevel = LoadedLevel;
          SpawnParams.bDeferConstruction = true;

          ASkald_BattleGameMode *BattleGM = OwningWorld->SpawnActor<ASkald_BattleGameMode>(
              BattleGameModeClass, SpawnTransform, SpawnParams);

          if (BattleGM) {
            FString Error;
            const FString MapName =
                RequestedBattleLevel.IsValid()
                    ? RequestedBattleLevel.ToSoftObjectPath().ToString()
                    : LoadedLevel->GetPackage()->GetName();
            BattleGM->InitializeBattleGameMode(MapName, FString(), Error);

            UGameplayStatics::FinishSpawningActor(BattleGM, SpawnTransform);

            ActiveBattleGameMode = BattleGM;
            GI->SetActiveBattleGameMode(BattleGM);

            if (!Error.IsEmpty()) {
              UE_LOG(LogSkald, Warning,
                     TEXT("BattleLevelManager: InitGame for %s reported: %s"),
                     *GetNameSafe(BattleGM), *Error);
            }

            UE_LOG(LogSkald, Log,
                   TEXT("BattleLevelManager: Spawned battle game mode %s (Class=%s)"),
                   *GetNameSafe(BattleGM), *GetNameSafe(BattleGameModeClass));
          } else {
            UE_LOG(LogSkald, Error,
                   TEXT("BattleLevelManager: Failed to spawn battle game mode from %s"),
                   *GetNameSafe(BattleGameModeClass));
          }
        }
      }
    }
    ASkald_BattleGameMode *BattleGM = ActiveBattleGameMode.Get();
    RecenterLocalBattleCameras();

    if (BattleGM) {
      BattleGM->NotifyBattleLevelActivated();
    } else {
      BattleGM = GI->GetActiveBattleGameMode();
      if (BattleGM) {
        BattleGM->NotifyBattleLevelActivated();
        ActiveBattleGameMode = BattleGM;
      }
    }
  }

  bActiveLevelActivationComplete = true;

  if (USkaldGameInstance *GI = OwningInstance.Get()) {
    GI->SetTravelPending(false);
    GI->SetBattleMapActive(true);
  }
}

void USkaldBattleLevelManager::HandleLevelUnloaded(bool bRequestStreamingUpdate) {
  UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Battle level unloaded"));

  UnregisterWorldDelegates();
  UnregisterStreamingTicker();
  RestoreNonBattleLevels(bRequestStreamingUpdate);
  RestoreLocalBattleCameraStates();

  bActiveLevelShouldBeLoaded = false;
  bActiveLevelVisibilityRequested = false;
  bActiveLevelActivationComplete = false;
  bLastKnownLoadedState = false;
  ActiveStreamingLevel.Reset();
  RequestedBattleLevel.Reset();
  PendingPayload = FS_BattlePayload();

  if (USkaldGameInstance *GI = OwningInstance.Get()) {
    if (ActiveBattleGameMode.IsValid()) {
      if (ASkald_BattleGameMode *BattleGM = ActiveBattleGameMode.Get()) {
        if (!BattleGM->IsActorBeingDestroyed()) {
          BattleGM->Destroy();
        }
      }
      ActiveBattleGameMode.Reset();
    }
    GI->SetActiveBattleGameMode(nullptr);
    GI->SetTravelPending(false);
    GI->SetBattleMapActive(false);
  }
}

void USkaldBattleLevelManager::HandleLevelAddedToWorld(ULevel *InLevel,
                                                      UWorld *InWorld) {
  if (!DoesEventMatchActiveLevel(InLevel, InWorld)) {
    return;
  }

  HandleLevelLoaded();
}

void USkaldBattleLevelManager::HandleLevelRemovedFromWorld(ULevel *InLevel,
                                                           UWorld *InWorld) {
  if (!DoesEventMatchActiveLevel(InLevel, InWorld)) {
    return;
  }

  // This delegate is broadcast while UWorld::RemoveFromWorld is already
  // inside a level-streaming update.  Requesting another UpdateLevelStreaming
  // from the restore path re-enters RemoveFromWorld and can leave the engine
  // unregistering components against an invalid world pointer.  Restore the
  // desired flags now and let the in-flight streaming update continue naturally.
  HandleLevelUnloaded(false);
}

bool USkaldBattleLevelManager::DoesEventMatchActiveLevel(ULevel *InLevel,
                                                         UWorld *InWorld) const {
  if (!ActiveStreamingLevel.IsValid() || !InLevel || !InWorld) {
    return false;
  }

  if (UWorld *ActiveWorld = ActiveStreamingLevel->GetWorld()) {
    if (ActiveWorld != InWorld) {
      return false;
    }
  }

  if (ActiveStreamingLevel->GetLoadedLevel() == InLevel) {
    return true;
  }

  const FString RequestedPackage =
      RequestedBattleLevel.ToSoftObjectPath().GetLongPackageName();
  if (!RequestedPackage.IsEmpty()) {
    const FString EventPackage =
        InLevel->GetPackage() ? InLevel->GetPackage()->GetName() : FString();
    if (RequestedPackage == EventPackage) {
      return true;
    }
  }

  return false;
}

void USkaldBattleLevelManager::RegisterWorldDelegates() {
  UnregisterWorldDelegates();

  LevelAddedToWorldHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(
      this, &USkaldBattleLevelManager::HandleLevelAddedToWorld);
  LevelRemovedFromWorldHandle = FWorldDelegates::LevelRemovedFromWorld.AddUObject(
      this, &USkaldBattleLevelManager::HandleLevelRemovedFromWorld);
}

void USkaldBattleLevelManager::UnregisterWorldDelegates() {
  if (LevelAddedToWorldHandle.IsValid()) {
    FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedToWorldHandle);
    LevelAddedToWorldHandle.Reset();
  }

  if (LevelRemovedFromWorldHandle.IsValid()) {
    FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedFromWorldHandle);
    LevelRemovedFromWorldHandle.Reset();
  }
}

void USkaldBattleLevelManager::RegisterStreamingTicker() {
  UnregisterStreamingTicker();

  if (!ActiveStreamingLevel.IsValid()) {
    bLastKnownLoadedState = false;
    return;
  }

  bLastKnownLoadedState = ActiveStreamingLevel->IsLevelLoaded();
  StreamingStatusTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
      FTickerDelegate::CreateUObject(this, &USkaldBattleLevelManager::TickStreamingStatus),
      0.0f);
}

void USkaldBattleLevelManager::UnregisterStreamingTicker() {
  if (StreamingStatusTickerHandle.IsValid()) {
    FTSTicker::GetCoreTicker().RemoveTicker(StreamingStatusTickerHandle);
    StreamingStatusTickerHandle.Reset();
  }
}

bool USkaldBattleLevelManager::TickStreamingStatus(float DeltaTime) {
  if (!ActiveStreamingLevel.IsValid()) {
    HandleLevelUnloaded();
    bLastKnownLoadedState = false;
    return false;
  }

  ULevelStreaming *StreamingLevel = ActiveStreamingLevel.Get();
  if (!StreamingLevel) {
    HandleLevelUnloaded();
    bLastKnownLoadedState = false;
    return false;
  }

  const bool bIsLoaded = IsActiveStreamingLevelLoaded();
  // A request cancelled before its first loaded tick has no falling edge.
  if (!bActiveLevelShouldBeLoaded && !bIsLoaded) {
    HandleLevelUnloaded();
    return false;
  }
  if (bIsLoaded != bLastKnownLoadedState) {
    bLastKnownLoadedState = bIsLoaded;

    if (!bIsLoaded) {
      HandleLevelUnloaded();
      return false;
    }
  }

  if (bIsLoaded) {
    PromoteLoadedBattleLevelIfReady(TEXT("StreamingTicker"));
  }

  return ActiveStreamingLevel.IsValid();
}

bool USkaldBattleLevelManager::IsActiveStreamingLevelLoaded() const {
  const ULevelStreaming *StreamingLevel = ActiveStreamingLevel.Get();
  if (!StreamingLevel) {
    return false;
  }

  return StreamingLevel->IsLevelLoaded() || StreamingLevel->GetLoadedLevel() != nullptr;
}

bool USkaldBattleLevelManager::PromoteLoadedBattleLevelIfReady(
    const TCHAR* ContextLabel) {
  if (!ActiveStreamingLevel.IsValid() || !bActiveLevelShouldBeLoaded) {
    return false;
  }

  if (IsBattleLevelFullyReady()) {
    return true;
  }

  if (!IsActiveStreamingLevelLoaded()) {
    return false;
  }

  ULevelStreaming *StreamingLevel = ActiveStreamingLevel.Get();
  if (!StreamingLevel) {
    return false;
  }

  UE_LOG(LogSkald, Verbose,
         TEXT("BattleLevelManager: promoting loaded battle level (Context=%s Loaded=%d Visible=%d ShouldVisible=%d)"),
         ContextLabel ? ContextLabel : TEXT("Unknown"),
         StreamingLevel->IsLevelLoaded() ? 1 : 0,
         StreamingLevel->IsLevelVisible() ? 1 : 0,
         StreamingLevel->ShouldBeVisible() ? 1 : 0);

  HandleLevelLoaded();
  return IsBattleLevelFullyReady();
}

bool USkaldBattleLevelManager::IsBattleLevelFullyReady() const {
  const ULevelStreaming* StreamingLevel = ActiveStreamingLevel.Get();
  if (!StreamingLevel) {
    return false;
  }

  return bActiveLevelShouldBeLoaded && bActiveLevelActivationComplete &&
         IsActiveStreamingLevelLoaded() && StreamingLevel->IsLevelVisible();
}

void USkaldBattleLevelManager::HideNonBattleLevels() {
  RestoreNonBattleLevels();

  if (!ActiveStreamingLevel.IsValid()) {
    return;
  }

  ULevelStreaming *StreamingLevel = ActiveStreamingLevel.Get();
  if (!StreamingLevel) {
    return;
  }

  UWorld *StreamingWorld = StreamingLevel->GetWorld();
  if (!StreamingWorld) {
    return;
  }

  CachedStreamingWorld = StreamingWorld;

  ULevel *LoadedBattleLevel = StreamingLevel->GetLoadedLevel();

  HiddenStreamingLevels.Reset();

  for (ULevelStreaming *OtherLevel : StreamingWorld->GetStreamingLevels()) {
    if (!OtherLevel || OtherLevel == StreamingLevel) {
      continue;
    }

    if (IsStreamingLevelPartOfBattleMap(OtherLevel) ||
        IsStreamingLevelPartOfDiceBoard(OtherLevel)) {
      continue;
    }

    const bool bWasVisible = OtherLevel->IsLevelVisible();
    const bool bWasLoaded = OtherLevel->ShouldBeLoaded();
    if (!bWasVisible && !bWasLoaded) {
      continue;
    }

    FHiddenStreamingLevelState State;
    State.Level = OtherLevel;
    State.bWasVisible = bWasVisible;
    State.bWasLoaded = bWasLoaded;
    HiddenStreamingLevels.Add(State);

    FString LevelLabel = OtherLevel->GetWorldAssetPackageName();
    if (LevelLabel.IsEmpty()) {
      LevelLabel = OtherLevel->GetWorldAsset().ToSoftObjectPath().ToString();
    }

    // Keep overworld streaming levels loaded while the battle map is visible.
    // Runtime territories are spawned/owned by the overview map and unloading the
    // overview level destroys them, causing the return transition to briefly show
    // an empty table and forcing reconstruction from cached snapshots.  Hiding
    // visibility/collision is enough to make the tactical map feel isolated, and
    // restoring visibility after the battle is immediate/seamless.
    OtherLevel->SetShouldBeVisible(false);
    UE_LOG(LogSkald, Verbose,
           TEXT("BattleLevelManager: Hiding streaming level %s while battle map active (kept loaded=%d)"),
           *LevelLabel, State.bWasLoaded ? 1 : 0);
  }

  HiddenPersistentLevel.Reset();
  HiddenPersistentActors.Reset();
  bPersistentLevelWasVisible = false;

  if (ULevel *PersistentLevel = StreamingWorld->PersistentLevel) {
    if (PersistentLevel != LoadedBattleLevel && PersistentLevel->bIsVisible) {
      HiddenPersistentLevel = PersistentLevel;
      bPersistentLevelWasVisible = PersistentLevel->bIsVisible;

      for (AActor *Actor : PersistentLevel->Actors) {
        if (!Actor || Actor->GetLevel() != PersistentLevel) {
          continue;
        }

        // Skip world settings and player-owned camera pawns/controllers so the
        // persistent player view keeps ticking while only the battle map is visible.
        if (ShouldKeepPersistentActorForBattle(Actor)) {
          continue;
        }

        const bool bWasHiddenInGame = Actor->IsHidden();
        const bool bHadCollision = Actor->GetActorEnableCollision();
        const bool bWasTickEnabled = Actor->IsActorTickEnabled();

        if (!bWasHiddenInGame || bHadCollision || bWasTickEnabled) {
          FHiddenPersistentActorState ActorState;
          ActorState.Actor = Actor;
          ActorState.bWasHiddenInGame = bWasHiddenInGame;
          ActorState.bHadCollision = bHadCollision;
          ActorState.bWasTickEnabled = bWasTickEnabled;
          HiddenPersistentActors.Add(ActorState);

          Actor->SetActorHiddenInGame(true);
          Actor->SetActorEnableCollision(false);
          Actor->SetActorTickEnabled(false);
        }
      }

      UE_LOG(LogSkald, Verbose,
             TEXT("BattleLevelManager: Hid persistent overworld actors in %s while keeping camera actors active"),
             *PersistentLevel->GetOutermost()->GetName());
    }
  }
}

void USkaldBattleLevelManager::RestoreNonBattleLevels(bool bRequestStreamingUpdate) {
  if (!HiddenStreamingLevels.Num() && !HiddenPersistentLevel.IsValid() &&
      !HiddenPersistentActors.Num()) {
    CachedStreamingWorld.Reset();
    bPersistentLevelWasVisible = false;
    return;
  }

  UWorld *StreamingWorld = CachedStreamingWorld.Get();
  if (!StreamingWorld && ActiveStreamingLevel.IsValid()) {
    StreamingWorld = ActiveStreamingLevel->GetWorld();
  }

  for (const FHiddenStreamingLevelState &State : HiddenStreamingLevels) {
    if (ULevelStreaming *Level = State.Level.Get()) {
      Level->SetShouldBeLoaded(State.bWasLoaded);
      Level->SetShouldBeVisible(State.bWasVisible);
      if (State.bWasVisible) {
        FString LevelLabel = Level->GetWorldAssetPackageName();
        if (LevelLabel.IsEmpty()) {
          LevelLabel = Level->GetWorldAsset().ToSoftObjectPath().ToString();
        }
        UE_LOG(LogSkald, Verbose,
               TEXT("BattleLevelManager: Restoring visibility for streaming level %s"),
               *LevelLabel);
      }
    }
  }
  HiddenStreamingLevels.Reset();

  if (HiddenPersistentLevel.IsValid()) {
    ULevel *PersistentLevel = HiddenPersistentLevel.Get();
    if (PersistentLevel) {
      if (!StreamingWorld) {
        StreamingWorld = PersistentLevel->GetWorld();
      }

      if (bPersistentLevelWasVisible) {
        UE_LOG(LogSkald, Verbose,
               TEXT("BattleLevelManager: Restored persistent overworld actors in %s"),
               *PersistentLevel->GetOutermost()->GetName());
      }
    }
  }

  for (const FHiddenPersistentActorState &State : HiddenPersistentActors) {
    if (AActor *Actor = State.Actor.Get()) {
      Actor->SetActorHiddenInGame(State.bWasHiddenInGame);
      Actor->SetActorEnableCollision(State.bHadCollision);
      Actor->SetActorTickEnabled(State.bWasTickEnabled);
    }
  }

  if (bRequestStreamingUpdate && StreamingWorld) {
    StreamingWorld->UpdateLevelStreaming();
  }

  HiddenPersistentActors.Reset();
  HiddenPersistentLevel.Reset();
  CachedStreamingWorld.Reset();
  bPersistentLevelWasVisible = false;
}

bool USkaldBattleLevelManager::IsStreamingLevelPartOfBattleMap(
    ULevelStreaming *Level) const {
  if (!Level) {
    return false;
  }

  if (ActiveStreamingLevel.IsValid() && Level == ActiveStreamingLevel.Get()) {
    return true;
  }

  const FString RequestedPackage =
      RequestedBattleLevel.ToSoftObjectPath().GetLongPackageName();
  if (RequestedPackage.IsEmpty()) {
    return false;
  }

  FString LevelPackage = ResolveStreamingLevelPackageName(Level);
  if (LevelPackage.IsEmpty()) {
    return false;
  }

  if (LevelPackage.Equals(RequestedPackage, ESearchCase::IgnoreCase)) {
    return true;
  }

  const FString RequestedPrefix = RequestedPackage + TEXT(".");
  if (LevelPackage.StartsWith(RequestedPrefix, ESearchCase::IgnoreCase)) {
    return true;
  }

  const FString RequestedShortName = FPackageName::GetShortName(RequestedPackage);
  if (RequestedShortName.IsEmpty()) {
    return false;
  }

  const FString LevelShortName = FPackageName::GetShortName(LevelPackage);
  if (LevelShortName.IsEmpty()) {
    return false;
  }

  if (LevelShortName.Equals(RequestedShortName, ESearchCase::IgnoreCase)) {
    return true;
  }

  const FString RequestedSubLevelPrefix =
      RequestedShortName + TEXT("_");
  if (LevelShortName.StartsWith(RequestedSubLevelPrefix, ESearchCase::IgnoreCase)) {
    return true;
  }

  return false;
}

bool USkaldBattleLevelManager::ShouldKeepPersistentActorForBattle(AActor* Actor) const {
  if (!Actor) {
    return false;
  }

  if (Actor->IsA<AWorldSettings>() || Actor->IsA<ASkald_PlayerCharacter>()) {
    return true;
  }

  const APawn* Pawn = Cast<APawn>(Actor);
  if (Pawn && Pawn->GetController()) {
    return true;
  }

  return Actor->IsA<AController>();
}

bool USkaldBattleLevelManager::CalculateActiveBattleLevelBounds(FBox& OutBounds) const {
  OutBounds.Init();

  const ULevelStreaming* StreamingLevel = ActiveStreamingLevel.Get();
  ULevel* LoadedLevel = StreamingLevel ? StreamingLevel->GetLoadedLevel() : nullptr;
  if (!LoadedLevel) {
    return false;
  }

  for (AActor* Actor : LoadedLevel->Actors) {
    if (!Actor || Actor->IsA<AWorldSettings>() || Actor->IsA<AGameModeBase>()) {
      continue;
    }

    const FBox ActorBounds = Actor->GetComponentsBoundingBox(/*bNonColliding=*/true);
    if (ActorBounds.IsValid != 0) {
      OutBounds += ActorBounds;
    }
  }

  return OutBounds.IsValid != 0;
}


void USkaldBattleLevelManager::CacheLocalBattleCameraStates(UWorld* World) {
  if (!World) {
    return;
  }

  for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It) {
    APlayerController* PC = It->Get();
    if (!PC || !PC->IsLocalController()) {
      continue;
    }

    ASkald_PlayerCharacter* CameraPawn = Cast<ASkald_PlayerCharacter>(PC->GetPawn());
    if (!CameraPawn) {
      CameraPawn = Cast<ASkald_PlayerCharacter>(PC->GetViewTarget());
    }
    if (!CameraPawn) {
      continue;
    }

    const bool bAlreadyCached = LocalBattleCameraStates.ContainsByPredicate(
        [PC](const FLocalBattleCameraState& State) {
          return State.Controller.Get() == PC;
        });
    if (bAlreadyCached) {
      continue;
    }

    FLocalBattleCameraState State;
    State.Controller = PC;
    State.CameraPawn = CameraPawn;
    State.ViewTarget = PC->GetViewTarget();
    State.Location = CameraPawn->GetActorLocation();
    State.ActorRotation = CameraPawn->GetActorRotation();
    State.ControlRotation = PC->GetControlRotation();
    LocalBattleCameraStates.Add(State);
  }
}

void USkaldBattleLevelManager::RestoreLocalBattleCameraStates() {
  for (const FLocalBattleCameraState& State : LocalBattleCameraStates) {
    APlayerController* PC = State.Controller.Get();
    ASkald_PlayerCharacter* CameraPawn = State.CameraPawn.Get();
    if (!PC || !CameraPawn) {
      continue;
    }

    CameraPawn->SetBattleCameraActive(false);

    FVector RestoreLocation = State.Location;
    FRotator RestoreRotation = State.ActorRotation;
    FRotator RestoreControlRotation = State.ControlRotation;

    if (APlayerStart *OverviewStart =
            FindOverviewPlayerStart(PC->GetWorld(), ConfiguredOverviewLevel)) {
      RestoreLocation = OverviewStart->GetActorLocation();
      RestoreRotation = OverviewStart->GetActorRotation();
      RestoreControlRotation = RestoreRotation;
      UE_LOG(LogSkald, Verbose,
             TEXT("BattleLevelManager: restoring local overview camera for %s to PlayerStart %s"),
             *GetNameSafe(PC), *GetNameSafe(OverviewStart));
    }

    CameraPawn->SetActorLocationAndRotation(RestoreLocation, RestoreRotation, false,
                                            nullptr, ETeleportType::TeleportPhysics);
    PC->SetControlRotation(RestoreControlRotation);

    AActor* DesiredViewTarget = State.ViewTarget.Get();
    PC->SetViewTarget(DesiredViewTarget ? DesiredViewTarget : CameraPawn);
    PC->SetIgnoreMoveInput(false);
    PC->SetIgnoreLookInput(false);
  }

  LocalBattleCameraStates.Reset();
}

void USkaldBattleLevelManager::RecenterLocalBattleCameras() {
  UWorld* World = nullptr;
  if (ULevelStreaming* StreamingLevel = ActiveStreamingLevel.Get()) {
    World = StreamingLevel->GetWorld();
  }
  if (!World) {
    return;
  }

  CacheLocalBattleCameraStates(World);

  FBox BattleBounds;
  const bool bHasBounds = CalculateActiveBattleLevelBounds(BattleBounds);
  const FVector BattleCenter = bHasBounds ? BattleBounds.GetCenter() : FVector::ZeroVector;
  const FVector CameraLocation(BattleCenter.X, BattleCenter.Y,
                               bHasBounds ? FMath::Max(BattleCenter.Z, BattleBounds.Max.Z) : BattleCenter.Z);

  for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It) {
    APlayerController* PC = It->Get();
    if (!PC || !PC->IsLocalController()) {
      continue;
    }

    ASkald_PlayerCharacter* CameraPawn = Cast<ASkald_PlayerCharacter>(PC->GetPawn());
    if (!CameraPawn) {
      CameraPawn = Cast<ASkald_PlayerCharacter>(PC->GetViewTarget());
    }
    if (!CameraPawn) {
      continue;
    }

    CameraPawn->SetBattleCameraActive(true);
    CameraPawn->SetActorLocation(CameraLocation);
    PC->SetViewTarget(CameraPawn);
  }
}

bool USkaldBattleLevelManager::ResolveOrStreamLevel(
    UWorld* World, const TSoftObjectPtr<UWorld>& LevelAsset,
    ULevelStreaming*& OutStreamingLevel, const TCHAR* ContextLabel) {
  OutStreamingLevel = nullptr;
  if (!World || LevelAsset.IsNull()) {
    return false;
  }

  const FSoftObjectPath RequestedPath = LevelAsset.ToSoftObjectPath();
  const FString RequestedPackage = RequestedPath.GetLongPackageName();
  for (ULevelStreaming* ExistingLevel : World->GetStreamingLevels()) {
    if (!ExistingLevel) {
      continue;
    }

    const FString ExistingPackage = ResolveStreamingLevelPackageName(ExistingLevel);
    if (!RequestedPackage.IsEmpty() &&
        ExistingPackage.Equals(RequestedPackage, ESearchCase::IgnoreCase)) {
      OutStreamingLevel = ExistingLevel;
      UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Reusing %s streaming level %s"),
             ContextLabel, *ExistingPackage);
      return true;
    }
  }

  bool bLoadSuccess = false;
  OutStreamingLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
      World, LevelAsset, FVector::ZeroVector, FRotator::ZeroRotator, bLoadSuccess);
  if (!OutStreamingLevel || !bLoadSuccess) {
    UE_LOG(LogSkald, Error, TEXT("BattleLevelManager: Failed to stream %s level %s"),
           ContextLabel, *LevelAsset.ToString());
    OutStreamingLevel = nullptr;
    return false;
  }

  UE_LOG(LogSkald, Log, TEXT("BattleLevelManager: Stream request issued for %s level %s"),
         ContextLabel, *LevelAsset.ToString());
  return true;
}

void USkaldBattleLevelManager::ApplyVisibilityForCurrentMode() {
  if (ULevelStreaming* DiceLevel = ActiveDiceStreamingLevel.Get()) {
    DiceLevel->SetShouldBeLoaded(true);
    DiceLevel->SetShouldBeVisible(true);
  }
}

bool USkaldBattleLevelManager::IsStreamingLevelPartOfDiceBoard(ULevelStreaming* Level) const {
  if (!Level) {
    return false;
  }

  if (ActiveDiceStreamingLevel.IsValid() && Level == ActiveDiceStreamingLevel.Get()) {
    return true;
  }

  const FString DicePackage =
      ConfiguredDiceBoardLevel.ToSoftObjectPath().GetLongPackageName();
  if (DicePackage.IsEmpty()) {
    return false;
  }

  const FString LevelPackage = ResolveStreamingLevelPackageName(Level);
  if (LevelPackage.IsEmpty()) {
    return false;
  }

  if (LevelPackage.Equals(DicePackage, ESearchCase::IgnoreCase)) {
    return true;
  }

  const FString DiceShortName = FPackageName::GetShortName(DicePackage);
  const FString LevelShortName = FPackageName::GetShortName(LevelPackage);
  return !DiceShortName.IsEmpty() &&
         LevelShortName.Equals(DiceShortName, ESearchCase::IgnoreCase);
}
