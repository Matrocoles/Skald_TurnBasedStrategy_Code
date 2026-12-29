#include "Skald_TurnManager.h"
#include "ArtOfWar.h"
#include "ArtifactCatalogue.h"
#include "CampaignWithdrawal.h"
#include "CampaignWarband.h"
#include "Maritime.h"
#include "TacticalArtifacts.h"
#include "CampaignDeployment.h"
#include "CampaignRevolt.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "GridBattleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "Net/UnrealNetwork.h"
#include "Runtime/Launch/Resources/Version.h"
#include "Skald.h"
#include "SkaldLogging.h"
#include "Skald_GameInstance.h"
#include "Skald_BattleLevelManager.h"
#include "Skald_BattleGameMode.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_PropertyAccess.h"
#include "Skald_PlayerController.h"
#include "Skald_AIController.h"
#include "Skald_PlayerState.h"
#include "Territory.h"
#include "UI/SkaldMainHUDWidget.h"
#include "UObject/UnrealType.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/Package.h"
#include "TimerManager.h"
#include "WorldMap.h"
#include "Templates/Function.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"

#if ENGINE_MAJOR_VERSION > 5 ||                                             \
    (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#else
#include "AssetRegistry/AssetRegistryTypes.h"
#endif

namespace {
bool IsSupportedPhaseTransition(const ETurnPhase From, const ETurnPhase To) {
  switch (From) {
  case ETurnPhase::Reinforcement:
    return To == ETurnPhase::Attack;
  case ETurnPhase::Attack:
    return To == ETurnPhase::Engineering || To == ETurnPhase::EndActions;
  case ETurnPhase::Engineering:
    return To == ETurnPhase::Treasure;
  case ETurnPhase::Treasure:
    return To == ETurnPhase::Movement;
  case ETurnPhase::Movement:
    return To == ETurnPhase::EndTurn;
  case ETurnPhase::EndTurn:
    return To == ETurnPhase::Revolt;
  default:
    return false;
  }
}
int32 ResolveStableOrPlayerId(const ASkaldPlayerState* PlayerState)
{
  if (!PlayerState)
  {
    return INDEX_NONE;
  }

  const int32 StableId = PlayerState->GetStablePlayerId();
  if (StableId > 0)
  {
    return StableId;
  }

  return PlayerState->GetPlayerId();
}

constexpr float BattleResultReturnDelaySeconds = 5.0f;
constexpr int32 MaxMovementActionsPerMovementPhase = 2;
FString GetWorldPackageName(const UWorld *World);
FString ResolveMapPackageFromRegistry(const FString &MapName);

FString GetFallbackOverviewMapPackageName()
{
  static const FString FallbackPath(TEXT("/Game/Blueprints/Maps/OverviewMap"));
  return FallbackPath;
}

FString StripStreamingPrefixFromPackageName(FString PackageName,
                                            const UWorld *ReferenceWorld) {
  if (PackageName.IsEmpty() || !ReferenceWorld) {
    return PackageName;
  }

  const FString Prefix = ReferenceWorld->StreamingLevelsPrefix;
  if (Prefix.IsEmpty()) {
    return PackageName;
  }

  auto StripPrefix = [&Prefix](FString &Value) {
    if (Value.StartsWith(Prefix)) {
      Value.RightChopInline(Prefix.Len(),
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
                             EAllowShrinking::No
#else
                             /*bAllowShrinking=*/false
#endif
      );

      if (Value.StartsWith(TEXT("_"))) {
        Value.RightChopInline(1,
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
                               EAllowShrinking::No
#else
                               /*bAllowShrinking=*/false
#endif
        );
      }
    }
  };

  FString Result = PackageName;

  if (FPackageName::IsValidLongPackageName(Result)) {
    const FString PathPart = FPackageName::GetLongPackagePath(Result);
    FString AssetPart = FPackageName::GetShortName(Result);
    if (!PathPart.IsEmpty() && !AssetPart.IsEmpty()) {
      FString TrimmedAsset = AssetPart;
      StripPrefix(TrimmedAsset);
      if (!TrimmedAsset.IsEmpty() && TrimmedAsset != AssetPart) {
        Result = PathPart + TEXT("/") + TrimmedAsset;
      }
      return Result;
    }
  }

  StripPrefix(Result);
  return Result;
}

FString EnsureLongPackageName(FString MapName, const UWorld *ReferenceWorld) {
  FString Result = MoveTemp(MapName);
  if (Result.IsEmpty()) {
    return Result;
  }

  int32 OptionsIndex = INDEX_NONE;
  if (Result.FindChar(TEXT('?'), OptionsIndex)) {
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
    Result.LeftInline(OptionsIndex, EAllowShrinking::No);
#else
    Result.LeftInline(OptionsIndex, /*bAllowShrinking=*/false);
#endif
  }

  if (Result.EndsWith(TEXT(".umap"))) {
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
    Result.LeftChopInline(5, EAllowShrinking::No);
#else
    Result.LeftChopInline(5, /*bAllowShrinking=*/false);
#endif
  }

  if (Result.Contains(TEXT("."))) {
    const FString PackageOnly = FPackageName::ObjectPathToPackageName(Result);
    if (!PackageOnly.IsEmpty()) {
      Result = PackageOnly;
    }
  }

  if (ReferenceWorld) {
    Result = StripStreamingPrefixFromPackageName(Result, ReferenceWorld);
  }

  if (!Result.IsEmpty() && FPackageName::IsShortPackageName(Result) &&
      ReferenceWorld) {
    FString ReferencePackage = GetWorldPackageName(ReferenceWorld);
    ReferencePackage = StripStreamingPrefixFromPackageName(ReferencePackage, ReferenceWorld);

    if (FPackageName::IsValidLongPackageName(ReferencePackage)) {
      const FString PathPart = FPackageName::GetLongPackagePath(ReferencePackage);
      if (!PathPart.IsEmpty()) {
        Result = PathPart + TEXT("/") + Result;
      }
    }
  }

  if (!Result.IsEmpty() && !FPackageName::IsValidLongPackageName(Result)) {
    FString Converted;
    if (FPackageName::TryConvertFilenameToLongPackageName(Result, Converted)) {
      Result = MoveTemp(Converted);
    }
  }

  if (!Result.IsEmpty() && !FPackageName::IsValidLongPackageName(Result)) {
    const FString RegistryName = ResolveMapPackageFromRegistry(Result);
    if (!RegistryName.IsEmpty()) {
      Result = RegistryName;
    }
  }

  if (ReferenceWorld && !Result.IsEmpty()) {
    Result = StripStreamingPrefixFromPackageName(Result, ReferenceWorld);
  }

  if (!Result.IsEmpty() && FPackageName::IsValidLongPackageName(Result)) {
    return Result;
  }

  return FString();
}

FString ResolveCanonicalReturnMapFromWorld(UWorld *World) {
  if (!World) {
    return FString();
  }

  struct FMapCandidate {
    FString Value;
    const TCHAR *Label;
  };

  TArray<FMapCandidate, TInlineAllocator<4>> Candidates;
  Candidates.Add({GetWorldPackageName(World), TEXT("world package")});
  Candidates.Add({World->URL.Map, TEXT("URL map")});
  Candidates.Add({UGameplayStatics::GetCurrentLevelName(World, false),
                  TEXT("current level (full)")});
  Candidates.Add({UGameplayStatics::GetCurrentLevelName(World, true),
                  TEXT("current level (stripped)")});

  for (const FMapCandidate &Candidate : Candidates) {
    FString Canonical = EnsureLongPackageName(Candidate.Value, World);
    if (!Canonical.IsEmpty()) {
      UE_LOG(LogSkald, Log,
             TEXT("ResolveCanonicalReturnMapFromWorld: %s candidate '%s' -> '%s'"),
             Candidate.Label, *Candidate.Value, *Canonical);
      return Canonical;
    }
  }

  UE_LOG(LogSkald, Error,
         TEXT("ResolveCanonicalReturnMapFromWorld: failed for world %s (URL=%s)"),
         *GetNameSafe(World), *World->URL.Map);
  return FString();
}

FString ResolveMapPackageFromRegistry(const FString &MapName) {
  if (MapName.IsEmpty()) {
    return FString();
  }

  FAssetRegistryModule *AssetRegistryModule =
      FModuleManager::LoadModulePtr<FAssetRegistryModule>("AssetRegistry");
  if (!AssetRegistryModule) {
    return FString();
  }

  IAssetRegistry &AssetRegistry = AssetRegistryModule->Get();
  AssetRegistry.WaitForCompletion();
  const FName TargetAssetName(*MapName);
  const FTopLevelAssetPath WorldClassPath =
      UWorld::StaticClass()->GetClassPathName();

  auto MatchesTarget = [&](const FAssetData &Asset) {
    return Asset.AssetName == TargetAssetName &&
           Asset.AssetClassPath == WorldClassPath;
  };

  FARFilter Filter;
  Filter.bRecursivePaths = true;
  Filter.ClassPaths.Add(WorldClassPath);
  Filter.PackagePaths.Add(FName(TEXT("/Game")));

  TArray<FAssetData> Assets;
  AssetRegistry.GetAssets(Filter, Assets);
  for (const FAssetData &Asset : Assets) {
    if (MatchesTarget(Asset)) {
      return Asset.PackageName.ToString();
    }
  }

  Assets.Reset();
  if (AssetRegistry.GetAllAssets(Assets, /*bIncludeOnlyOnDiskAssets=*/true)) {
    for (const FAssetData &Asset : Assets) {
      if (MatchesTarget(Asset)) {
        return Asset.PackageName.ToString();
      }
    }
  }

  return FString();
}

FString GetResolvedPlayerName(const ASkaldPlayerState *PlayerState,
                              const TCHAR *Context) {
  if (!PlayerState) {
    return TEXT("Unknown");
  }

  return PlayerState->GetResolvedPlayerName(Context);
}

FString GetWorldPackageName(const UWorld *World) {
  if (!World) {
    return FString();
  }

  const FSoftObjectPath WorldPath(World);
  const FString PathFromObject = WorldPath.GetLongPackageName();
  if (!PathFromObject.IsEmpty()) {
    return PathFromObject;
  }

  if (const ULevel *PersistentLevel = World->PersistentLevel) {
    if (const UPackage *Package = PersistentLevel->GetOutermost()) {
      return Package->GetPathName();
    }
  }

  if (const UPackage *WorldPackage = World->GetPackage()) {
    return WorldPackage->GetPathName();
  }

  return FString();
}

FString NormalizeMapName(UWorld *World, FString Candidate) {
  FString Result = MoveTemp(Candidate);

  if (Result.IsEmpty() && World) {
    Result = World->URL.Map;
    if (Result.IsEmpty()) {
      Result = GetWorldPackageName(World);
    }
  }

  if (!Result.IsEmpty()) {
    int32 OptionsIndex = INDEX_NONE;
    if (Result.FindChar(TEXT('?'), OptionsIndex)) {
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
      Result.LeftInline(OptionsIndex, EAllowShrinking::No);
#else
      Result.LeftInline(OptionsIndex, /*bAllowShrinking=*/false);
#endif
    }

    if (World && !World->StreamingLevelsPrefix.IsEmpty() &&
        Result.StartsWith(World->StreamingLevelsPrefix)) {
      Result.RightChopInline(World->StreamingLevelsPrefix.Len(),
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
                             EAllowShrinking::No);
#else
                             /*bAllowShrinking=*/false);
#endif

      if (Result.StartsWith(TEXT("_"))) {
        Result.RightChopInline(1,
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5)
                              EAllowShrinking::No);
#else
                              /*bAllowShrinking=*/false);
#endif
      }
    }

    if (FPackageName::IsShortPackageName(Result)) {
      FString LongPackageName;
      if (FPackageName::SearchForPackageOnDisk(Result, &LongPackageName)) {
        Result = MoveTemp(LongPackageName);
      } else {
        const FString RegistryName = ResolveMapPackageFromRegistry(Result);
        if (!RegistryName.IsEmpty()) {
          Result = RegistryName;
        }
      }
    } else {
      FSoftObjectPath MapPath(Result);
      if (MapPath.IsValid()) {
        const FString LongPackageName = MapPath.GetLongPackageName();
        if (!LongPackageName.IsEmpty()) {
          Result = LongPackageName;
        }
      } else if (Result.Contains(TEXT("."))) {
        const FString ObjectPathPackage =
            FPackageName::ObjectPathToPackageName(Result);
        if (!ObjectPathPackage.IsEmpty()) {
          Result = ObjectPathPackage;
        }
      } else if (!FPackageName::IsValidLongPackageName(Result)) {
        FString ConvertedName;
        if (FPackageName::TryConvertFilenameToLongPackageName(Result,
                                                             ConvertedName)) {
          Result = MoveTemp(ConvertedName);
        }
      }
    }
  }

  if (!Result.IsEmpty() && !FPackageName::IsValidLongPackageName(Result)) {
    FString ConvertedName;
    if (FPackageName::TryConvertFilenameToLongPackageName(Result, ConvertedName)) {
      Result = MoveTemp(ConvertedName);
    } else {
      const FSoftObjectPath ObjectPath(Result);
      const FString LongFromObject = ObjectPath.GetLongPackageName();
      if (!LongFromObject.IsEmpty()) {
        Result = LongFromObject;
      }
    }
  }

  if (!Result.IsEmpty() && !FPackageName::IsValidLongPackageName(Result) &&
      FPackageName::IsShortPackageName(Result)) {
    const FString RegistryName = ResolveMapPackageFromRegistry(Result);
    if (!RegistryName.IsEmpty()) {
      Result = RegistryName;
    }
  }

  return Result;
}
} // namespace

using Skald::PropertyAccess::ReadBoolProperty;
using Skald::PropertyAccess::ReadIntProperty;

ATurnManager::ATurnManager() {
  // These are the closest existing battle maps for the atlas board types.
  // Village, fort defence and town have no dedicated canonical layouts yet.
  RevoltMaps.Add(TEXT("Wilderness"), TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/DesertMaps/DesertMap_02.DesertMap_02"))));
  RevoltMaps.Add(TEXT("RuinedTown"), TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/Ruins/Ruins_01.Ruins_01"))));
  RevoltMaps.Add(TEXT("Village"), TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01.Skald_BM_Forest_Camp_01"))));
  RevoltMaps.Add(TEXT("FortDefence"), TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/Skald_BM_Desert_01.Skald_BM_Desert_01"))));
  RevoltMaps.Add(TEXT("Town"), TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/Ruins/Ruins_01.Ruins_01"))));
  // Existing coastal battlefield, pending the dedicated tabletop Harbour board.
  RevoltMaps.Add(TEXT("Harbour"), TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/Skald_BM_Island_01.Skald_BM_Island_01"))));

  PrimaryActorTick.bCanEverTick = false;
  bReplicates = true;
  // Turn state and battle-return RPCs must reach clients whose cameras are
  // in a streamed tactical level far away from this strategic actor.
  bAlwaysRelevant = true;
  CurrentIndex = 0;
  CachedWorldMap = nullptr;
}

void ATurnManager::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty> &OutLifetimeProps) const {
  Super::GetLifetimeReplicatedProps(OutLifetimeProps);
  DOREPLIFETIME(ATurnManager, BattleMaps);
  DOREPLIFETIME(ATurnManager, CapitalMaps);
  DOREPLIFETIME(ATurnManager, BattleMapEntries);
  DOREPLIFETIME(ATurnManager, CurrentPhase);
}

void ATurnManager::OnRep_CurrentPhase(ETurnPhase PreviousPhase) {
  const FString PreviousLabel = UEnum::GetValueAsString(PreviousPhase);
  const FString NewLabel = UEnum::GetValueAsString(CurrentPhase);
  UE_LOG(LogSkald, Verbose, TEXT("OnRep_CurrentPhase: %s -> %s"), *PreviousLabel,
         *NewLabel);

  // Ensure clients refresh their HUDs and local turn/phase visibility from
  // replicated data without waiting for the next server broadcast. This keeps
  // phase buttons correct for the owning controller even when the host isn't
  // the active player.
  if (UWorld *World = GetWorld())
  {
    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
    {
      if (ASkaldPlayerController *PC = Cast<ASkaldPlayerController>(It->Get()))
      {
        PC->RefreshTurnDataFromState();
        PC->HandleReplicatedTurnOwnership();
        PC->HandleReplicatedPhaseChange(CurrentPhase);
      }
    }
  }

  OnWorldStateChanged.Broadcast();
}

void ATurnManager::BeginPlay() {
  Super::BeginPlay();

  CachedWorldMap = ResolveWorldMap();

  const bool bOnWorldMap = (CachedWorldMap != nullptr);

  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    GI->OnBattleMapStateChanged.RemoveDynamic(
        this, &ATurnManager::HandleBattleMapStateChanged);
    GI->OnBattleMapStateChanged.AddDynamic(
        this, &ATurnManager::HandleBattleMapStateChanged);

    const bool bHasPendingResolution =
        GI->bPendingBattleResolution || GI->PendingBattleResolution.bValid;

    // If a battle finished while we were away, make sure we resolve it even if
    // the world map actors are still streaming in. ResolveGridBattleResult
    // already handles deferring until the map is ready, so we only need to
    // trigger it here when we know a resolution is pending.
    if (bHasPendingResolution) {
      ResolveGridBattleResult();
    }

    // While the streamed battle map is active, listen for its battle-end event.
    if (!bOnWorldMap) {
      AttemptBindBattleEnd(GI);
    }

  }

  if (ASkaldGameMode *GM = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) {
    if (!GM->IsWorldInitialized()) {
      GM->TryInitializeWorldAndStart();
    }
  }
}

void ATurnManager::EndPlay(const EEndPlayReason::Type EndPlayReason) {
  if (UWorld *World = GetWorld()) {
    const ENetMode NetMode = World->GetNetMode();
    UE_LOG(LogSkald, Warning,
           TEXT("TurnManager EndPlay (Reason=%d, NetMode=%d). Battle and turn flow should not tear down multiplayer sessions implicitly."),
           static_cast<int32>(EndPlayReason), static_cast<int32>(NetMode));
  }

  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    GI->OnBattleMapStateChanged.RemoveDynamic(
        this, &ATurnManager::HandleBattleMapStateChanged);
    ClearBattleEndBinding(GI);
  } else if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(BattleEndBindingRetryHandle);
  }

  if (UWorld *World = GetWorld()) {
    FTimerManager &TimerManager = World->GetTimerManager();
    TimerManager.ClearTimer(BattleConclusionDelayHandle);
    TimerManager.ClearTimer(BattleEndBindingRetryHandle);
    TimerManager.ClearTimer(PendingBattleResolutionRetryHandle);
    TimerManager.ClearTimer(PhaseBroadcastRetryHandle);
  }
  bPhaseBroadcastRetryActive = false;
  bBattleConclusionPending = false;

  ClearBattleResultAcknowledgements();
  Super::EndPlay(EndPlayReason);
}

void ATurnManager::HandleGridBattleEnded(ESkaldFaction /*WinningFaction*/, int32 /*AttackerCasualties*/, int32 /*DefenderCasualties*/) {
  USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();
  if (!HasAuthority() || IsMatchComplete() || !GI || !GI->bIsInBattleMap ||
      bBattleConclusionPending || !GI->GridBattleManager ||
      !GI->GridBattleManager->HasBroadcastBattleConclusion()) {
    return;
  }
  ClearBattleEndBinding(GI);

  UWorld *World = GetWorld();
  if (World) {
    World->GetTimerManager().ClearTimer(BattleConclusionDelayHandle);
  }

  bBattleConclusionPending = true;

  if (World && BattleResultReturnDelaySeconds > 0.f) {
    const FString Token = GI->GetTravelSessionToken();
    const FTimerDelegate Conclusion =
        FTimerDelegate::CreateWeakLambda(this, [this, Token]() {
          const USkaldGameInstance* Game = GetGameInstance<USkaldGameInstance>();
          if (Game && Game->GetTravelSessionToken() == Token) {
            CompleteBattleConclusion();
          } else {
            bBattleConclusionPending = false;
          }
        });
    World->GetTimerManager().SetTimer(
        BattleConclusionDelayHandle, Conclusion,
        BattleResultReturnDelaySeconds, false);
  } else {
    CompleteBattleConclusion();
  }
}

void ATurnManager::CompleteBattleConclusion() {
  UWorld *World = GetWorld();
  if (World) {
    World->GetTimerManager().ClearTimer(BattleConclusionDelayHandle);
  }

  ResolveGridBattleResult();
  bBattleConclusionPending = false;
}

bool ATurnManager::ResolveBattleReturnMapName(FString &OutReturnMapName,
                                              FString &OutReturnMapSource) const {
  OutReturnMapName.Reset();
  OutReturnMapSource.Reset();

  UWorld *World = GetWorld();
  USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();

  auto TryResolveReturnMap = [&](const FString &Candidate,
                                 const TCHAR *SourceLabel) {
    if (Candidate.IsEmpty()) {
      return false;
    }

    FString Canonical = EnsureLongPackageName(Candidate, nullptr);
    if (Canonical.IsEmpty() && World) {
      Canonical = EnsureLongPackageName(Candidate, World);
    }
    if (Canonical.IsEmpty()) {
      UE_LOG(LogSkald, Warning,
             TEXT("ResolveBattleReturnMapName: %s value '%s' is not a valid long package name."),
             SourceLabel, *Candidate);
      return false;
    }

    OutReturnMapName = MoveTemp(Canonical);
    OutReturnMapSource = SourceLabel;
    return true;
  };

  if (TryResolveReturnMap(PendingBattle.ReturnMap, TEXT("PendingBattle.ReturnMap"))) {
    return true;
  }

  if (GI) {
    if (TryResolveReturnMap(GI->PendingBattle.ReturnMap,
                            TEXT("GameInstance.PendingBattle.ReturnMap"))) {
      return true;
    }
    if (TryResolveReturnMap(GI->GetPendingReturnMap(),
                            TEXT("GameInstance.PendingReturnMap"))) {
      return true;
    }
  }

  const FString FallbackMap = GetFallbackOverviewMapPackageName();
  return TryResolveReturnMap(FallbackMap, TEXT("FallbackOverviewMap"));
}

bool ATurnManager::ResolveBattleReturnMapNameForTesting(
    FString &OutReturnMapName, FString &OutReturnMapSource) const {
  return ResolveBattleReturnMapName(OutReturnMapName, OutReturnMapSource);
}

void ATurnManager::HandleBattleMapStateChanged(bool bInBattleMap) {
  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    if (bInBattleMap) {
      AttemptBindBattleEnd(GI);
    } else {
      ClearBattleEndBinding(GI);
    }
  }

  if (!bInBattleMap) {
    BroadcastPrepareForBattlePrompt(PendingBattlePreparation,
                                    TEXT("HandleBattleMapStateChanged"));
  }
}

void ATurnManager::AttemptBindBattleEnd(USkaldGameInstance *GameInstance,
                                        int32 Attempt) {
  if (!GameInstance || !GameInstance->bIsInBattleMap) {
    return;
  }

  UWorld *World = GetWorld();
  if (World) {
    World->GetTimerManager().ClearTimer(BattleEndBindingRetryHandle);
  }

  UGridBattleManager *BattleManager = GameInstance->GridBattleManager;
  if (BattleManager) {
    if (UGridBattleManager *PreviouslyBound = BoundBattleManager.Get()) {
      if (PreviouslyBound != BattleManager) {
        PreviouslyBound->OnBattleEnded.RemoveDynamic(
            this, &ATurnManager::HandleGridBattleEnded);
      }
    }

    if (!BattleManager->OnBattleEnded.IsAlreadyBound(
            this, &ATurnManager::HandleGridBattleEnded)) {
      BattleManager->OnBattleEnded.AddDynamic(
          this, &ATurnManager::HandleGridBattleEnded);
    }

    BoundBattleManager = BattleManager;

    if (World) {
      constexpr float RebindPollSeconds = 0.1f;
      FTimerDelegate MonitorDelegate = FTimerDelegate::CreateWeakLambda(
          this, [this]() {
            if (USkaldGameInstance *RetryGI =
                    GetGameInstance<USkaldGameInstance>()) {
              if (RetryGI->bIsInBattleMap) {
                AttemptBindBattleEnd(RetryGI);
              }
            }
          });
      World->GetTimerManager().SetTimer(
          BattleEndBindingRetryHandle, MonitorDelegate, RebindPollSeconds,
          false);
    }
    return;
  }

  if (!World) {
    return;
  }

  constexpr int32 MaxAttempts = 40;
  if (Attempt >= MaxAttempts) {
    UE_LOG(LogSkald, Warning,
           TEXT("TurnManager could not bind battle end delegate after %d attempts."),
           Attempt);
    return;
  }

  constexpr float RetryDelaySeconds = 0.05f;
  FTimerDelegate RetryDelegate = FTimerDelegate::CreateWeakLambda(
      this, [this, Attempt]() {
        if (USkaldGameInstance *RetryGI =
                GetGameInstance<USkaldGameInstance>()) {
          AttemptBindBattleEnd(RetryGI, Attempt + 1);
        }
      });
  World->GetTimerManager().SetTimer(BattleEndBindingRetryHandle, RetryDelegate,
                                    RetryDelaySeconds, false);
}

void ATurnManager::ClearBattleEndBinding(USkaldGameInstance *GameInstance) {
  if (!GameInstance) {
    return;
  }

  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(BattleEndBindingRetryHandle);
  }

  if (GameInstance->GridBattleManager) {
    GameInstance->GridBattleManager->OnBattleEnded.RemoveDynamic(
        this, &ATurnManager::HandleGridBattleEnded);
  }

  if (UGridBattleManager *PreviouslyBound = BoundBattleManager.Get()) {
    if (PreviouslyBound != GameInstance->GridBattleManager) {
      PreviouslyBound->OnBattleEnded.RemoveDynamic(
          this, &ATurnManager::HandleGridBattleEnded);
    }
  }

  BoundBattleManager = nullptr;
}

void ATurnManager::RegisterController(ASkaldPlayerController *Controller) {
  if (IsValid(Controller) && !Controllers.Contains(Controller)) {
    Controllers.Add(Controller);
    Controller->SetTurnManager(this);
    if (UWorld *World = GetWorld()) {
      if (ASkaldGameState *GameState = World->GetGameState<ASkaldGameState>()) {
        PendingBattleReadyState = GameState->GetPendingBattleReady();
      }
    }

    if (PendingBattlePreparation.FromTerritoryID != 0 ||
        PendingBattlePreparation.TargetTerritoryID != 0) {
      BroadcastPrepareForBattlePrompt(PendingBattlePreparation,
                                      TEXT("RegisterController"));
    }
  }
}

void ATurnManager::HandleControllerDisconnected(
    ASkaldPlayerController *Controller, int32 StablePlayerId) {
  if (!HasAuthority() || !Controller) {
    return;
  }

  const TWeakObjectPtr<ASkaldPlayerController> PreviousActive =
      Controllers.IsValidIndex(CurrentIndex) ? Controllers[CurrentIndex] : nullptr;
  Controllers.RemoveAll([Controller](const TWeakObjectPtr<ASkaldPlayerController> &Entry) {
    return !Entry.IsValid() || Entry.Get() == Controller;
  });

  const bool bWasBattleParticipant = StablePlayerId > 0 &&
      (StablePlayerId == PendingBattleReadyState.AttackerPlayerID ||
       StablePlayerId == PendingBattleReadyState.DefenderPlayerID ||
       (ActiveRetreatContext.IsActive() &&
        (StablePlayerId == ActiveRetreatContext.BattlePayload.AttackerPlayerID ||
         StablePlayerId == ActiveRetreatContext.BattlePayload.DefenderPlayerID)));
  if (bWasBattleParticipant) {
    PendingBattlePreparation = FS_BattlePayload();
    PendingBattleReadyState = FSkaldBattleReadyState();
    ActiveRetreatContext.Reset();
    if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
      GI->bTurnStateFrozenForTravel = false;
    }
    CommitPendingBattleReadyState(TEXT("ControllerDisconnected"));
    BroadcastPrepareForBattlePrompt(PendingBattlePreparation,
                                    TEXT("ControllerDisconnected"));
  }

  NotifyBattleResultAcknowledged(StablePlayerId);
  const int32 PreviousActiveIndex = Controllers.IndexOfByKey(PreviousActive);
  CurrentIndex = PreviousActiveIndex != INDEX_NONE
      ? PreviousActiveIndex
      : FMath::Clamp(CurrentIndex, 0, FMath::Max(0, Controllers.Num() - 1));
  if (bHasTurnsStarted || CurrentPhase == ETurnPhase::ArmyPlacement) {
    SyncGameStateTurnIndex();
  }
}

void ATurnManager::RestoreControllerOrderFromSnapshots(const TArray<FS_PlayerData> &Snapshots) {
  if (Snapshots.Num() == 0 || Controllers.Num() == 0) {
    return;
  }

  auto NormaliseName = [](const FString &InName) {
    FString Result = InName;
    Result.TrimStartAndEndInline();
    Result.ToLowerInline();
    return Result;
  };

  TMap<int32, int32> DesiredIndexById;
  TMap<FString, int32> DesiredIndexByName;

  for (const FS_PlayerData &Snapshot : Snapshots) {
    const int32 DesiredIndex = (Snapshot.DesiredControllerIndex >= 0)
                                   ? Snapshot.DesiredControllerIndex
                                   : Snapshot.DesiredTurnIndex;
    if (DesiredIndex < 0) {
      continue;
    }

    if (Snapshot.PlayerID > 0 && !DesiredIndexById.Contains(Snapshot.PlayerID)) {
      DesiredIndexById.Add(Snapshot.PlayerID, DesiredIndex);
    }

    const FString NormalisedName = NormaliseName(!Snapshot.DisplayName.IsEmpty()
                                                     ? Snapshot.DisplayName
                                                     : Snapshot.PlayerName);
    if (!NormalisedName.IsEmpty() && !DesiredIndexByName.Contains(NormalisedName)) {
      DesiredIndexByName.Add(NormalisedName, DesiredIndex);
    }
  }

  TArray<TWeakObjectPtr<ASkaldPlayerController>> Reordered;
  Reordered.SetNum(Controllers.Num());
  TArray<TWeakObjectPtr<ASkaldPlayerController>> Unplaced;
  Unplaced.Reserve(Controllers.Num());

  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr : Controllers) {
    ASkaldPlayerController *Controller = ControllerPtr.Get();
    if (!Controller) {
      Unplaced.Add(ControllerPtr);
      continue;
    }

    int32 DesiredIndex = INDEX_NONE;
    if (ASkaldPlayerState *PS = Controller->GetPlayerState<ASkaldPlayerState>()) {
      if (PS->GetStablePlayerId() > 0) {
        if (int32 *FoundIndex = DesiredIndexById.Find(PS->GetStablePlayerId())) {
          DesiredIndex = *FoundIndex;
        }
      }

      if (DesiredIndex == INDEX_NONE) {
        const FString Normalised = NormaliseName(PS->PlayerDisplayName.IsEmpty()
                                                     ? PS->GetPlayerName()
                                                     : PS->PlayerDisplayName);
        if (!Normalised.IsEmpty()) {
          if (int32 *FoundIndex = DesiredIndexByName.Find(Normalised)) {
            DesiredIndex = *FoundIndex;
          }
        }
      }
    }

    if (DesiredIndex != INDEX_NONE && Reordered.IsValidIndex(DesiredIndex) &&
        !Reordered[DesiredIndex].IsValid()) {
      Reordered[DesiredIndex] = ControllerPtr;
    } else {
      Unplaced.Add(ControllerPtr);
    }
  }

  int32 UnplacedIndex = 0;
  for (int32 Index = 0; Index < Reordered.Num(); ++Index) {
    if (!Reordered[Index].IsValid() && Unplaced.IsValidIndex(UnplacedIndex)) {
      Reordered[Index] = Unplaced[UnplacedIndex++];
    }
  }

  for (; UnplacedIndex < Unplaced.Num(); ++UnplacedIndex) {
    Reordered.Add(Unplaced[UnplacedIndex]);
  }

  Controllers = MoveTemp(Reordered);
}


bool ATurnManager::IsMatchComplete() const {
  const UWorld *World = GetWorld();
  const ASkaldGameState *State = World ? World->GetGameState<ASkaldGameState>() : nullptr;
  const USkaldGameInstance *GI = World ? World->GetGameInstance<USkaldGameInstance>() : nullptr;
  return (State && State->HasTerminalMatchResult()) || (GI && GI->HasTerminalMatchResult());
}

bool ATurnManager::TryRecordCapitalEngineering(int32 TerritoryID) {
  if (CapitalsEngineeredThisTurn.Contains(TerritoryID)) {
    return false;
  }
  CapitalsEngineeredThisTurn.Add(TerritoryID);
  return true;
}

bool ATurnManager::CanAcceptStrategicCommand() const {
  return HasAuthority() && bHasTurnsStarted && !ShouldSuspendOverworldTurnFlow() &&
      !HasPendingBattlePreparation() && !ActiveRetreatContext.IsActive() &&
      !IsAwaitingBattleResultAcknowledgement();
}

bool ATurnManager::ShouldSuspendOverworldTurnFlow() const {
  if (IsMatchComplete()) {
    return true;
  }
  const UWorld *World = GetWorld();
  const USkaldGameInstance *GI =
      World ? World->GetGameInstance<USkaldGameInstance>() : nullptr;
  if (!GI) {
    return false;
  }

  const USkaldBattleLevelManager *BattleLevelManager =
      GI->GetBattleLevelManager();
  const bool bBattleLevelActive =
      BattleLevelManager && (BattleLevelManager->IsBattleLevelActive() ||
                             BattleLevelManager->IsBattleLevelFullyReady());
  return GI->bTravelPending || GI->bIsInBattleMap ||
         GI->bTurnStateFrozenForTravel || bBattleLevelActive;
}

bool ATurnManager::AttemptResumeSavedTurnState() {
  return TryResumeSavedTurnState();
}

void ATurnManager::SelectBatchPlayer(ASkaldPlayerController *Player) {
  if (!HasAuthority() || CurrentPhase != ETurnPhase::ArmyPlacement) return;
  const int32 Index = Controllers.IndexOfByPredicate([Player](const auto &Entry){ return Entry.Get() == Player; });
  if (Index == INDEX_NONE) return;
  CurrentIndex = Index;
  SyncGameStateTurnIndex();
  ForceNetUpdate();
}

void ATurnManager::StartArmyPlacementPhase() {
  if (ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  if (const UWorld *W = GetWorld()) {
    if (const auto *GI = W->GetGameInstance<USkaldGameInstance>()) {
      if (GI->bResumeTurns) {
        return;
      }
    }
  }

  CurrentPhase = ETurnPhase::ArmyPlacement;
  CurrentIndex = 0;
  bHasTurnsStarted = false;

  // Army placement must begin from the initiative-sorted roster leader.
  // Re-sync replicated turn ownership immediately so ActivePlayerId reflects
  // Controllers[0] for this phase instead of any stale value left from prior
  // startup/travel state.
  SyncGameStateTurnIndex();

  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr :
       Controllers) {
    if (ASkaldPlayerController *Controller = ControllerPtr.Get()) {
      if (ASkaldPlayerState *PS = Controller->GetPlayerState<ASkaldPlayerState>()) {
        PS->ResetArmyPlacementDeployments();
      }
    }
  }

  BroadcastCurrentPhase();
}

void ATurnManager::OpenStrategicTurn(ASkaldPlayerState *PS, const TCHAR *Caller) {
  CurrentPhase = ETurnPhase::Reinforcement;
  if (!PS || PS->Campaign.Version != 1) {
    ApplyReinforcementsAndResources(PS, Caller);
    return;
  }
  SkaldCampaign::BeginTurn(PS->Campaign, [this, PS, Caller](SkaldCampaign::OpeningStep Step) {
    if (CurrentPhase == ETurnPhase::Revolt) return;
    StrategicRoundNumber = PS->Campaign.Turn;
    UE_LOG(LogSkald, Verbose, TEXT("[Campaign] Round=%d Player=%d OpeningStep=%d"),
           StrategicRoundNumber, PS->GetStablePlayerId(), int32(Step));
    auto& PublicSeat = PS->Campaign;
    if (Step == SkaldCampaign::OpeningStep::Fate && PublicSeat.FateRound < PublicSeat.Turn) {
      int32 Fixture = 0;
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
      FParse::Value(FCommandLine::Get(), TEXT("SkaldTestFate="), Fixture);
      if (PublicSeat.Turn == 3)
        FParse::Value(FCommandLine::Get(), TEXT("SkaldTestNextFate="), Fixture);
      if (FateTestCard) Fixture = FateTestCard;
#endif
      const int32 Card = SkaldFate::Draw(PublicSeat.FateHistory, PublicSeat.FateHistory.Num(),
          [](int N){ return FMath::RandHelper(N); }, Fixture);
      PublicSeat.FateHistory.Add(Card);
      PublicSeat.FateRound = PublicSeat.Turn;
      PublicSeat.GuildRecipient = 0;
      TArray<ASkaldPlayerState*> Participants;
      Participants.Add(PS);
      for (auto* PC : GetControllers())
        if (auto* P = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr)
          if (P->Campaign.Version==1) Participants.AddUnique(P);
      if (Card==11 && Participants.Num()==2) {
        int32 Balance = 0;
        if (auto* Board = ResolveWorldMap())
          for (const ATerritory* T : Board->Territories)
            if (T && !T->Unrest.bNeutral)
              Balance += T->OwningPlayer==PS ? 1 : T->OwningPlayer==Participants[1] ? -1 : 0;
        if (Balance) PublicSeat.GuildRecipient = Participants[Balance>0 ? 1 : 0]->GetStablePlayerId();
      }
      for (auto* Side : Participants) {
        Side->Campaign.bUsedAmnesty = false;
        Side->Campaign.AmnestySite = 0;
        if (Side!=PS) {
          Side->Campaign.FateRound = PublicSeat.Turn;
          Side->Campaign.FateHistory = PublicSeat.FateHistory;
          Side->Campaign.GuildRecipient = PublicSeat.GuildRecipient;
        }
        Side->ForceNetUpdate();
      }
      UE_LOG(LogSkald, Display, TEXT("[Fate] Round=%d Card=%d Guilds=%d Seats=%d"),
          PublicSeat.Turn, Card, PublicSeat.GuildRecipient, Participants.Num());
    }
    auto& Fleet = PS->Campaign.Fleet;
    if (Step == SkaldCampaign::OpeningStep::Crossing && Fleet.Points > 0 && !Fleet.Die) {
      const bool Safe = PublicSeat.Fate()==28;
      // 11 denotes resolved without a roll. Zero remains pending.
      Fleet.Die = Safe ? 11 : FMath::RandRange(1,10);
      const int32 Lost = SkaldSea::Loss(Fleet.Die, Fleet.Points, PublicSeat.Fate()==3, Safe);
      Fleet.Points -= Lost;
      if (auto *PC = GetActiveController()) {
        if (Safe) PC->ClientEngineeringMessage(TEXT("Safe Passage   /   No ocean losses"));
        else PC->ClientCouncilRoll(TEXT("Great Ocean   /   Attrition"),FString::Printf(TEXT("Great Ocean   /   D10 rolled %d   /   %d lost   /   %d survive"),
            Fleet.Die, Lost, Fleet.Points),{10,Fleet.Die},0);
      }
      if (!Fleet.Points) {
        if (auto *Map = ResolveWorldMap()) {
          if (auto *Port = Map->GetTerritoryById(Fleet.From)) {
            Port->Relics.Retired |= Fleet.Cargo.Artifacts;
            Port->ForceNetUpdate();
          }
        }
        Fleet = FSkaldFleet{};
      } else Fleet.Cargo.Write(SkaldSea::Salvage(Fleet.Cargo.Read(), Fleet.Points));
      PS->ForceNetUpdate();
    }
    if (Step == SkaldCampaign::OpeningStep::Revolts) {
      PS->Campaign.bChoosingRelics = false;
      PS->Campaign.EligibleRelics = 0;
      if (auto *Map = ResolveWorldMap()) {
        if (PublicSeat.Fate()==12) {
          TArray<ATerritory*> Candidates;
          for (ATerritory* T : Map->Territories)
            if (T && T->OwningPlayer==PS && !T->bIsCapital && !T->Unrest.DueTurn)
              Candidates.Add(T);
          if (!Candidates.IsEmpty()) {
            auto* T = Candidates[FMath::RandHelper(Candidates.Num())];
            T->Unrest.bCleared = false;
            T->Unrest.DueTurn = PublicSeat.Turn;
            T->ForceNetUpdate();
          }
        }
        // Freeze eligibility before any possible evacuation or loss.
        for (ATerritory *Site : Map->Territories)
          if (Site && Site->OwningPlayer == PS && Site->bIsCapital)
            PS->Campaign.EligibleRelics |= Site->Relics.Held;
        for (ATerritory *Site : Map->Territories) {
          if (PS->Campaign.EligibleRelics || (Site && Site->OwningPlayer == PS && Site->Unrest.DueTurn > 0 &&
              Site->Unrest.DueTurn <= PS->Campaign.Turn)) {
            CurrentPhase = ETurnPhase::Revolt;
            PS->DeployableUnits = PS->Campaign.Unplaced = 0;
            PS->ForceNetUpdate();
            ScheduleRevolts();
            break;
          }
        }
      }
    }
    if (CurrentPhase != ETurnPhase::Revolt && Step == SkaldCampaign::OpeningStep::Reinforcement)
      ApplyReinforcementsAndResources(PS, Caller);
  });
}

void ATurnManager::ApplyReinforcementsAndResources(ASkaldPlayerState *PS,
                                                   const TCHAR *Caller) {
  if (!PS) {
    return;
  }
  int32 Owned = 0;
  int32 ResourceGain = 0;
  SkaldCampaign::Holdings Control;
  if (AWorldMap *WorldMap = ResolveWorldMap()) {
    if (WorldMap->Territories.Num() == 0) {
      UE_LOG(LogSkald, Error, TEXT("%s: WorldMap %s has no territories"),
             Caller, *WorldMap->GetName());
      if (GEngine) {
        GEngine->AddOnScreenDebugMessage(
            -1, 5.f, FColor::Red,
            FString::Printf(TEXT("%s: %s has no territories"), Caller,
                            *WorldMap->GetName()));
      }
    } else {
      for (ATerritory *Terr : WorldMap->Territories) {
        if (Terr && Terr->OwningPlayer == PS) {
          ++Owned;
          ResourceGain += Terr->Resources;
          Control.Add(Terr->ContinentID,Terr->bIsCapital);
        }
      }
    }
  } else {
    UE_LOG(LogSkald, Error, TEXT("%s: WorldMap actor missing"), Caller);
    if (GEngine) {
      GEngine->AddOnScreenDebugMessage(
          -1, 5.f, FColor::Red,
          FString::Printf(TEXT("%s: WorldMap missing"), Caller));
    }
  }
  if (PS->Campaign.Version == 1) {
    auto &Seat = PS->Campaign;
    const bool First = Seat.Turn == 1;
    const int32 BaseGrant = SkaldFate::Income(Seat.Fate(), Control.Base(First), Seat.GuildRecipient==PS->GetStablePlayerId());
    Seat.Unplaced = Control.Capitals ? BaseGrant + Control.Bonus() : 0;
    PS->DeployableUnits = Seat.Unplaced;
    PS->ForceNetUpdate();
    BroadcastDeployableUnits(PS);
    if (!PS->bIsAI) {
      if (auto *Recipient = Cast<ASkaldPlayerController>(PS->GetOwner())) {
        Recipient->ClientOpeningMessage(Control.Capitals ?
            FString::Printf(TEXT("Reinforcements    %d base  +  %d realm bonus    /    %d available"),
              BaseGrant,Control.Bonus(),Seat.Unplaced) :
            FString(TEXT("No controlled capital. Reinforcements forfeited this turn.")));
      }
    }
    return;
  }
  const int32 Reinforcements = FMath::CeilToInt(Owned / 3.0f);
  PS->DeployableUnits += Reinforcements;
  PS->Resources += ResourceGain;
  BroadcastDeployableUnits(PS);
  BroadcastResources(PS);
}

/** Internal: set GameState.CurrentTurnIndex (and broadcast) to match
 * CurrentIndex. */
void ATurnManager::SyncGameStateTurnIndex() {
  if (ASkaldGameState *GS = GetWorld()->GetGameState<ASkaldGameState>()) {
    int32 NewIndex = -1;
    int32 NewActivePlayerId = INDEX_NONE;
    ASkaldPlayerState *ActivePlayerState = nullptr;
    if (Controllers.IsValidIndex(CurrentIndex) &&
        Controllers[CurrentIndex].IsValid()) {
      if (ASkaldPlayerState *PS =
              Controllers[CurrentIndex]->GetPlayerState<ASkaldPlayerState>()) {
        NewIndex = GS->FindTurnIndexForStableId(PS->GetStablePlayerId());
        if (NewIndex == INDEX_NONE) {
          NewIndex = GS->PlayerArray.IndexOfByKey(PS);
        }
        NewActivePlayerId = PS->GetStablePlayerId();
        ActivePlayerState = PS;
      }
    }

    if (const USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
      const FSkaldTravelState &TravelState = GI->GetTravelState();
      const bool bBattleTurnStateFrozen =
          GI->bTurnStateFrozenForTravel || GI->IsTravelPending();
      const int32 FrozenActivePlayerId =
          TravelState.AttackerPlayerId > 0 ? TravelState.AttackerPlayerId
                                           : GS->ActivePlayerId;

      if (bBattleTurnStateFrozen && FrozenActivePlayerId > 0 &&
          NewActivePlayerId != FrozenActivePlayerId) {
        GS->CurrentTurnIndex = GS->FindTurnIndexForStableId(FrozenActivePlayerId);
        GS->SetActivePlayerId(FrozenActivePlayerId);
        UE_LOG(LogSkald, Log,
               TEXT("[TurnFreeze] Ctx=SyncGameStateTurnIndex Frozen=1 PreserveActiveId=%d SuppressedActiveId=%d Phase=%s BattlePhase=%s"),
               FrozenActivePlayerId, NewActivePlayerId,
               *UEnum::GetValueAsString(CurrentPhase),
               *UEnum::GetValueAsString(GS->BattlePhase));
        return;
      }
    }

    // Avoid thrashing the replicated ActivePlayerId while players reconnect to
    // the overview map after travel. If we previously had a valid active
    // player, keep broadcasting that stable value until the controllers have
    // fully re-registered and we can resolve a new one.
    if (!ActivePlayerState && GS->ActivePlayerId != INDEX_NONE) {
      return;
    }
    if (HasAuthority()) {
      TArray<int32> Order;
      for (const auto &Entry : Controllers) {
        if (auto *PC = Entry.Get()) {
          if (auto *Member = PC->GetPlayerState<ASkaldPlayerState>()) {
            const int32 Id = Member->GetStablePlayerId();
            if (Id != INDEX_NONE && !Member->IsEliminated) Order.AddUnique(Id);
          }
        }
      }
      GS->OverviewTurnOrder = MoveTemp(Order);
      GS->OverviewTurnNumber = StrategicTurnNumber;
    }
    GS->CurrentTurnIndex = NewIndex;
    GS->SetActivePlayerId(NewActivePlayerId);
    UE_LOG(LogSkald, Log,
           TEXT("[TurnState] SyncGameStateTurnIndex -> Index=%d StableId=%d"),
           NewIndex, NewActivePlayerId);
    GS->OnTurnIndexChanged.Broadcast(NewIndex);
  }
}

bool ATurnManager::TryResumeSavedTurnState(USkaldGameInstance *GameInstance) {
  USkaldGameInstance *GI =
      GameInstance ? GameInstance : GetGameInstance<USkaldGameInstance>();
  if (!GI || !GI->bResumeTurns) {
    return false;
  }

  const int32 SavedIndex = GI->SavedTurnIndex;
  // SavedTurnPlayerId stores the stable player identifier for the active turn
  // participant when we left the overview map.
  const int32 SavedStableId = GI->SavedTurnPlayerId;

  auto ResolveIndexForStableId = [&](int32 PlayerId) -> int32 {
    if (PlayerId <= 0) {
      return INDEX_NONE;
    }

    for (int32 Index = 0; Index < Controllers.Num(); ++Index) {
      if (!Controllers[Index].IsValid()) {
        continue;
      }
      if (ASkaldPlayerController *Candidate = Controllers[Index].Get()) {
        if (ASkaldPlayerState *PS =
                Candidate->GetPlayerState<ASkaldPlayerState>()) {
          if (PS->GetStablePlayerId() == PlayerId) {
            return Index;
          }
        }
      }
    }
    return INDEX_NONE;
  };

  int32 TargetIndex = ResolveIndexForStableId(SavedStableId);
  if (!Controllers.IsValidIndex(TargetIndex) || !Controllers[TargetIndex].IsValid()) {
    TargetIndex = SavedIndex;
  }

  if (!Controllers.IsValidIndex(TargetIndex) || !Controllers[TargetIndex].IsValid()) {
    return false;
  }

  ASkaldPlayerController *Controller = Controllers[TargetIndex].Get();
  if (!Controller) {
    return false;
  }

  CurrentIndex = TargetIndex;
  CurrentPhase = GI->SavedTurnPhase;
  if (CurrentPhase == ETurnPhase::Revolt) ScheduleRevolts();
  if (auto *PS = Controller->GetPlayerState<ASkaldPlayerState>()) {
    if (PS->Campaign.Version == 1) StrategicRoundNumber = FMath::Max(1, PS->Campaign.Turn);
  }
  GI->bResumeTurns = false;
  GI->SavedTurnPlayerId = 0;
  GI->SavedTurnIndex = TargetIndex;

  SyncGameStateTurnIndex();
  bHasTurnsStarted = true;
  const bool bBroadcasted = BroadcastCurrentPhase();
  if (!bBroadcasted) {
    QueuePhaseBroadcastRetry(CurrentPhase);
  }

  BroadcastPrepareForBattlePrompt(PendingBattlePreparation,
                                  TEXT("TryResumeSavedTurnState"));
  Controller->StartTurn();

  return true;
}

void ATurnManager::StartTurns(ASkaldPlayerController *StartingController) {
  if (ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  SortControllersByInitiative();

  if (Controllers.Num() == 0) {
    UE_LOG(LogSkald, Error,
           TEXT("StartTurns failed: no controllers registered"));
    if (GEngine) {
      GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
                                       TEXT("StartTurns failed: no players"));
    }
    return;
  }

  int32 StartIndex = INDEX_NONE;
  if (StartingController) {
    StartIndex = Controllers.IndexOfByPredicate(
        [StartingController](const TWeakObjectPtr<ASkaldPlayerController> &Ptr) {
          return Ptr.Get() == StartingController;
        });
  }

  if (StartIndex == INDEX_NONE) {
    for (int32 i = 0; i < Controllers.Num(); ++i) {
      if (Controllers[i].IsValid()) {
        StartIndex = i;
        break;
      }
    }
  }

  if (StartIndex == INDEX_NONE || !Controllers.IsValidIndex(StartIndex) ||
      !Controllers[StartIndex].IsValid()) {
    UE_LOG(LogSkald, Error,
           TEXT("StartTurns failed: could not find a valid starting controller"));
    if (GEngine) {
      GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
                                       TEXT("StartTurns: no valid starting player"));
    }
    return;
  }

  CurrentIndex = StartIndex;

  ASkaldPlayerController *CurrentController = Controllers[CurrentIndex].Get();
  if (!CurrentController) {
    UE_LOG(LogSkald, Error,
           TEXT("StartTurns failed: starting controller pointer invalid"));
    return;
  }

  ASkaldPlayerState *PS = CurrentController->GetPlayerState<ASkaldPlayerState>();
  OpenStrategicTurn(PS, TEXT("StartTurns"));

  bHasTurnsStarted = true;
  // Mirror the replicated phase change path locally so the listen server host
  // refreshes HUD, camera, and turn ownership from replicated state rather
  // than host-only UI calls. Remote clients will respond via
  // OnRep_CurrentPhase.
  BroadcastCurrentPhase();

  SyncGameStateTurnIndex();
  CurrentController->StartTurn();
  if (ASkaldGameMode *GM = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) {
    GM->CheckVictoryConditions();
  }

  OnWorldStateChanged.Broadcast();
}

void ATurnManager::AdvanceTurn() {
  if (auto *Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASkaldGameMode>() : nullptr)
    if (Mode->InTabletopOpening()) return;
  if (ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  ASkaldPlayerController *PreviousController =
      Controllers.IsValidIndex(CurrentIndex) ? Controllers[CurrentIndex].Get()
                                             : nullptr;

  if (PreviousController) {
    const auto *PS = PreviousController->GetPlayerState<ASkaldPlayerState>();
    if (PS && PS->Campaign.Version == 1 && !PS->IsEliminated &&
        (!CanAcceptStrategicCommand() ||
         (CurrentPhase != ETurnPhase::EndActions && CurrentPhase != ETurnPhase::EndTurn))) return;
  }
  if (PreviousController) {
    if (auto* Outgoing=PreviousController->GetPlayerState<ASkaldPlayerState>()) {
      Outgoing->Campaign.ReleaseCompany();
      Outgoing->ForceNetUpdate();
    }
  }
  const int32 PreviousIndex = CurrentIndex;

  Controllers.RemoveAll([](const TWeakObjectPtr<ASkaldPlayerController> &Ptr) {
    if (!Ptr.IsValid()) {
      return true;
    }
    if (ASkaldPlayerController *PC = Ptr.Get()) {
      if (ASkaldPlayerState *PS = PC->GetPlayerState<ASkaldPlayerState>()) {
        return PS->IsEliminated;
      }
    }
    return false;
  });
  if (Controllers.Num() == 0) {
    return;
  }

  AWorldMap *WorldMap = ResolveWorldMap();
  if (!WorldMap || WorldMap->Territories.Num() == 0) {
    UE_LOG(LogSkald, Warning,
           TEXT("AdvanceTurn aborted: WorldMap missing or has no territories"));
    return;
  }

  auto *Outgoing = PreviousController ? PreviousController->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (Outgoing && Outgoing->Campaign.Version == 1) {
    for (ATerritory *Site : WorldMap->Territories) {
      if (!Site) continue;
      if (Site->Unrest.bNeutral && !Site->OwningPlayer) {
        SkaldRevolt::EndNeutralTurn(Site->Unrest, Site->ArmyUnits, MAX_int32);
        Site->RefreshAppearance();
        Site->ForceNetUpdate();
      } else if (Site->OwningPlayer == Outgoing && Site->Unrest.bCleared && !Site->Unrest.DueTurn) {
        Site->Unrest.ClearedOwner = Outgoing->GetStablePlayerId();
        Site->Unrest.ClearedTurn = Outgoing->Campaign.Turn;
      }
    }
  }

  int32 FoundIndex = Controllers.IndexOfByPredicate(
      [PreviousController](const TWeakObjectPtr<ASkaldPlayerController> &Ptr) {
        return Ptr.Get() == PreviousController;
      });

  if (FoundIndex != INDEX_NONE) {
    CurrentIndex = (FoundIndex + 1) % Controllers.Num();
  } else {
    const int32 SafeCount = Controllers.Num();
    if (SafeCount <= 0) {
      return;
    }

    int32 WrappedIndex = PreviousIndex % SafeCount;
    if (WrappedIndex < 0) {
      WrappedIndex += SafeCount;
    }

    CurrentIndex = WrappedIndex;
  }
  if (ASkaldPlayerController *CurrentController =
          Controllers[CurrentIndex].Get()) {
    ++StrategicTurnNumber;
    if (CurrentIndex == 0) {
      ++StrategicRoundNumber;
    }
    ASkaldPlayerState *PS =
        CurrentController->GetPlayerState<ASkaldPlayerState>();
    ResetMovementActionsForActivePlayer();
    if (PS && PS->Campaign.Version == 1) SyncGameStateTurnIndex();
    OpenStrategicTurn(PS, TEXT("AdvanceTurn"));

    // Phase replication will drive HUD/turn updates on clients; mirror that
    // path locally for the listen server host without issuing host-only RPCs.
    BroadcastCurrentPhase();

    CurrentController->StartTurn();
    SyncGameStateTurnIndex();
    if (ASkaldGameMode *GM = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) {
      GM->CheckVictoryConditions();
    }
  }

  OnWorldStateChanged.Broadcast();
}

void ATurnManager::SortControllersByInitiative() {
  Controllers.RemoveAll([](const TWeakObjectPtr<ASkaldPlayerController> &Ptr) {
    return !Ptr.IsValid();
  });
  Controllers.Sort([](const TWeakObjectPtr<ASkaldPlayerController> &A,
                      const TWeakObjectPtr<ASkaldPlayerController> &B) {
    const ASkaldPlayerState *PSA =
        A.IsValid() ? A->GetPlayerState<ASkaldPlayerState>() : nullptr;
    const ASkaldPlayerState *PSB =
        B.IsValid() ? B->GetPlayerState<ASkaldPlayerState>() : nullptr;
    const int32 RollA = PSA ? PSA->InitiativeRoll : 0;
    const int32 RollB = PSB ? PSB->InitiativeRoll : 0;
    return RollA > RollB;
  });
}

bool ATurnManager::CanPerformMovementAction(int32 PlayerID,
                                            FString *OutError) const {
  if (PlayerID <= 0) {
    if (OutError) {
      *OutError = TEXT("Unable to resolve player for movement.");
    }
    return false;
  }

  if (CurrentPhase == ETurnPhase::EndActions) {
    if (CanAcceptStrategicCommand() && GetMovementActionsRemaining(PlayerID) > 0) return true;
    if (OutError) *OutError = TEXT("No end-of-turn actions available.");
    return false;
  }
  const int32 Used = MovementActionsTaken.FindRef(PlayerID);
  if (Used >= MaxMovementActionsPerMovementPhase) {
    if (OutError) {
      *OutError =
          TEXT("You can only move troops twice during the movement phase.");
    }
    return false;
  }

  return true;
}

void ATurnManager::RecordMovementAction(int32 PlayerID) {
  if (CurrentPhase == ETurnPhase::EndActions) return; // recorded atomically by MoveBetween
  if (PlayerID <= 0) {
    return;
  }

  int32 &Used = MovementActionsTaken.FindOrAdd(PlayerID);
  Used += 1;
}

int32 ATurnManager::GetMovementActionsRemaining(int32 PlayerID) const {
  if (CurrentPhase == ETurnPhase::EndActions) {
    const auto *PC = GetActiveController();
    const auto *PS = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
    return PS && PS->Campaign.Version == 1 && PS->GetStablePlayerId() == PlayerID
        ? PS->Campaign.LeftFor(SkaldFate::Order::Move) : 0;
  }
  if (PlayerID <= 0) {
    return 0;
  }

  const int32 Used = MovementActionsTaken.FindRef(PlayerID);
  return FMath::Max(0, MaxMovementActionsPerMovementPhase - Used);
}

void ATurnManager::ResetMovementActionsForActivePlayer() {
  const int32 ActivePlayerId = GetActivePlayerId();
  if (ActivePlayerId != INDEX_NONE) {
    MovementActionsTaken.Remove(ActivePlayerId);
  }
}

void ATurnManager::SetMovementActionsSnapshot(const TMap<int32, int32> &InActions)
{
  MovementActionsTaken = InActions;
}

void ATurnManager::SetPendingBattlePayload(const FS_BattlePayload &Battle)
{
  PendingBattle = Battle;
}

void ATurnManager::SetPendingBattlePreparation(const FS_BattlePayload &Battle)
{
  PendingBattlePreparation = Battle;
}

void ATurnManager::SetPendingBattleReadyState(const FSkaldBattleReadyState &ReadyState)
{
  PendingBattleReadyState = ReadyState;
}

int32 ATurnManager::GetActivePlayerId() const {
  if (!Controllers.IsValidIndex(CurrentIndex)) {
    return INDEX_NONE;
  }

  if (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr =
          Controllers[CurrentIndex];
      ControllerPtr.IsValid()) {
    if (ASkaldPlayerController *Controller = ControllerPtr.Get()) {
      if (ASkaldPlayerState *PS = Controller->GetPlayerState<ASkaldPlayerState>()) {
        return PS->GetStablePlayerId();
      }
    }
  }

  return INDEX_NONE;
}

ASkaldPlayerController *ATurnManager::GetActiveController() const {
  return Controllers.IsValidIndex(CurrentIndex) ? Controllers[CurrentIndex].Get()
                                                 : nullptr;
}

TArray<ASkaldPlayerController *> ATurnManager::GetControllers() const {
  TArray<ASkaldPlayerController *> Result;
  for (const TWeakObjectPtr<ASkaldPlayerController> &Ptr : Controllers) {
    if (Ptr.IsValid()) {
      Result.Add(Ptr.Get());
    }
  }
  return Result;
}

void ATurnManager::ClearBattleResultAcknowledgements() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(BattleResultAckTimeoutHandle);
  }
  EarlyBattleResultAckPlayerIds.Reset();
  PendingBattleResultAckPlayerIds.Reset();
  bAwaitingBattleResultAcknowledgements = false;
}

void ATurnManager::ExpireBattleResultAcknowledgements() {
  UE_LOG(LogSkald, Warning,
         TEXT("Battle result acknowledgement timed out for %d players; resuming the AI turn."),
         PendingBattleResultAckPlayerIds.Num());
  ClearBattleResultAcknowledgements();
}

bool ATurnManager::BeginBattleResultAcknowledgementWindow() {
  const TSet<int32> AcknowledgedPlayers = MoveTemp(EarlyBattleResultAckPlayerIds);
  ClearBattleResultAcknowledgements();

  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr : Controllers) {
    ASkaldPlayerController *Controller = ControllerPtr.Get();
    if (!Controller) {
      continue;
    }

    ASkaldPlayerState *PS = Controller->GetPlayerState<ASkaldPlayerState>();
    if (!PS || PS->bIsAI || Controller->IsA<ASkaldAIController>()) {
      continue;
    }

    const int32 StableId = PS->GetStablePlayerId();
    const int32 PlayerId = StableId > 0 ? StableId : PS->GetPlayerId();
    if (PlayerId > 0 && !AcknowledgedPlayers.Contains(PlayerId)) {
      PendingBattleResultAckPlayerIds.Add(PlayerId);
    }
  }

  bAwaitingBattleResultAcknowledgements =
      PendingBattleResultAckPlayerIds.Num() > 0;
  if (bAwaitingBattleResultAcknowledgements) {
    constexpr float ResultAcknowledgementTimeoutSeconds = 30.f;
    GetWorldTimerManager().SetTimer(
        BattleResultAckTimeoutHandle, this,
        &ATurnManager::ExpireBattleResultAcknowledgements,
        ResultAcknowledgementTimeoutSeconds, false);
  }
  return bAwaitingBattleResultAcknowledgements;
}

bool ATurnManager::IsCurrentControllerAI() const {
  if (!Controllers.IsValidIndex(CurrentIndex)) {
    return false;
  }

  if (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr =
          Controllers[CurrentIndex];
      ControllerPtr.IsValid()) {
    if (ASkaldPlayerController *Controller = ControllerPtr.Get()) {
      if (ASkaldPlayerState *PS = Controller->GetPlayerState<ASkaldPlayerState>()) {
        return PS->bIsAI;
      }
    }
  }

  return false;
}

void ATurnManager::NotifyBattleResultAcknowledged(int32 PlayerID) {
  if (!HasAuthority() || PlayerID <= 0) {
    return;
  }

  if (!bAwaitingBattleResultAcknowledgements) {
    // The modal can close while the battle level is still returning to the map.
    if (const USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
      if (GI->bPendingBattleResolution ||
          (GI->bIsInBattleMap && GI->GridBattleManager &&
           GI->GridBattleManager->HasBroadcastBattleConclusion())) {
        EarlyBattleResultAckPlayerIds.Add(PlayerID);
      }
    }
    return;
  }

  PendingBattleResultAckPlayerIds.Remove(PlayerID);
  if (PendingBattleResultAckPlayerIds.Num() == 0) {
    ClearBattleResultAcknowledgements();
    UE_LOG(LogSkald, Verbose,
           TEXT("Battle result acknowledgements complete; resuming AI decisions."));
  } else {
    UE_LOG(LogSkald, Verbose,
           TEXT("Battle result acknowledgement received from StablePlayerID=%d; Remaining=%d"),
           PlayerID, PendingBattleResultAckPlayerIds.Num());
  }
}

bool ATurnManager::HasPendingBattlePreparation() const {
  const bool bHasPayload = PendingBattlePreparation.FromTerritoryID != 0 ||
                           PendingBattlePreparation.TargetTerritoryID != 0;
  const bool bHasReadyAssignments =
      PendingBattleReadyState.AttackerPlayerID != INDEX_NONE ||
      PendingBattleReadyState.DefenderPlayerID != INDEX_NONE ||
      PendingBattleReadyState.bAttackerReady ||
      PendingBattleReadyState.bDefenderReady;

  const bool bRetreatInProgress = ActiveRetreatContext.IsActive();

  return bHasPayload || bHasReadyAssignments || bRetreatInProgress;
}

void ATurnManager::HandleAttackConfirmed(const FS_BattlePayload &Battle) {
  if (!HasAuthority() || HasPendingBattlePreparation() ||
      ShouldSuspendOverworldTurnFlow()) {
    return;
  }
  BattleTravelSessionToken = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
  LastTriggeredBattlePayloadHash = 0;
  UE_LOG(LogSkald, Log, TEXT("[TravelToken] Token=%s Stage=Create World=%s Ctx=HandleAttackConfirmed PayloadValid=1"), *BattleTravelSessionToken, *GetNameSafe(GetWorld()));
  UE_LOG(LogSkaldReady, Log,
         TEXT("AttackConfirmed From=%d To=%d Attacker=%d Defender=%d"),
         Battle.FromTerritoryID, Battle.TargetTerritoryID,
         Battle.AttackerPlayerID, Battle.DefenderPlayerID);

  if (USkaldGameInstance* GI = GetGameInstance<USkaldGameInstance>()) { GI->bTurnStateFrozenForTravel = true; UE_LOG(LogSkald, Log, TEXT("[TurnFreeze] Ctx=HandleAttackConfirmed Frozen=1 ActiveId=%d LocalTurnActive=0 Action=skip"), GetActivePlayerId()); }
  BeginReadyPhase(Battle, TEXT("HandleAttackConfirmed"));
}

void ATurnManager::RequestDefenderRetreat(
    ASkaldPlayerController *RequestingController) {
  if (!HasAuthority()) {
    return;
  }

  if (!RequestingController) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("RequestDefenderRetreat ignored: requesting controller missing."));
    return;
  }

  if (ActiveRetreatContext.IsActive()) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("RequestDefenderRetreat ignored: retreat already in progress."));
    const FText AlreadyInProgressMessage =
        NSLOCTEXT("SkaldHUD", "RetreatAlreadyPending", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(AlreadyInProgressMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(AlreadyInProgressMessage);
    }
    return;
  }

  if (PendingBattlePreparation.bNeutralDefence) {
    RequestingController->ClientRetreatFailed(FText::FromString(TEXT("Neutral forces must hold their territory.")));
    return;
  }
  const int32 DefendingPlayerId = PendingBattlePreparation.DefenderPlayerID;
  const bool bHasPendingBattle =
      PendingBattlePreparation.FromTerritoryID > 0 &&
      PendingBattlePreparation.TargetTerritoryID > 0 &&
      DefendingPlayerId != INDEX_NONE;

  if (!bHasPendingBattle) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("RequestDefenderRetreat ignored: no pending battle preparation."));
    const FText NoPendingBattleMessage =
        NSLOCTEXT("SkaldHUD", "RetreatNoPendingBattle", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(NoPendingBattleMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(NoPendingBattleMessage);
    }
    return;
  }

  ASkaldPlayerState *RequestingState =
      RequestingController->GetPlayerState<ASkaldPlayerState>();
  const int32 RequestingId = ResolveStableOrPlayerId(RequestingState);
  if (!RequestingState || RequestingId != DefendingPlayerId) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("RequestDefenderRetreat rejected: controller %s is not the defender."),
           *GetNameSafe(RequestingController));
    const FText NotDefenderMessage =
        NSLOCTEXT("SkaldHUD", "RetreatNotDefender", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(NotDefenderMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(NotDefenderMessage);
    }
    return;
  }

  AWorldMap *WorldMap = ResolveWorldMap();
  if (!WorldMap) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("RequestDefenderRetreat failed: world map unavailable."));
    const FText FailureMessage =
        NSLOCTEXT("SkaldHUD", "RetreatWorldMissing", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(FailureMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(FailureMessage);
    }
    return;
  }

  ATerritory *DefendingTerritory =
      WorldMap->GetTerritoryById(PendingBattlePreparation.TargetTerritoryID);
  if (!DefendingTerritory) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("RequestDefenderRetreat failed: defending territory %d not found."),
           PendingBattlePreparation.TargetTerritoryID);
    const FText FailureMessage =
        NSLOCTEXT("SkaldHUD", "RetreatNoTerritory", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(FailureMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(FailureMessage);
    }
    return;
  }

  if ((PendingBattlePreparation.IsCapitalAttack && DefendingTerritory->bAtlasRules) ||
      (PendingBattlePreparation.bRevolt && DefendingTerritory->bIsCapital && DefendingTerritory->MobilePoints() <= 0)) {
    RequestingController->ClientRetreatFailed(FText::FromString(TEXT("The garrison must fight. Ready for battle.")));
    return;
  }
  TSet<int32> CandidateIds;
  for (ATerritory *Adjacent : DefendingTerritory->AdjacentTerritories) {
    if (DefendingTerritory->bAtlasRules && IsValid(Adjacent) && !SkaldSea::CanSail(
        DefendingTerritory, Adjacent, DefendingTerritory->ArmyUnits - DefendingTerritory->GarrisonPoints())) continue;
    if (IsValid(Adjacent) && Adjacent != DefendingTerritory &&
        Adjacent->TerritoryID > 0 && Adjacent->OwningPlayer == RequestingState) {
      CandidateIds.Add(Adjacent->TerritoryID);
    }
  }

  if (CandidateIds.Num() == 0) {
    UE_LOG(LogSkaldReady, Log,
           TEXT("RequestDefenderRetreat rejected: defender %s has no adjacent territory to retreat to."),
           *GetNameSafe(RequestingController));
    const FText NoAdjacentMessage =
        NSLOCTEXT("SkaldHUD", "RetreatNoAdjacent", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(NoAdjacentMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(NoAdjacentMessage);
    }
    return;
  }

  ActiveRetreatContext.Reset();
  ActiveRetreatContext.BattlePayload = PendingBattlePreparation;
  ActiveRetreatContext.AttackerController =
      FindControllerByPlayerId(PendingBattlePreparation.AttackerPlayerID);
  ActiveRetreatContext.DefenderController = RequestingController;
  ActiveRetreatContext.CandidateTerritoryIds = MoveTemp(CandidateIds);
  ActiveRetreatContext.DefendingTerritoryId =
      PendingBattlePreparation.TargetTerritoryID;
  ActiveRetreatContext.AttackingTerritoryId =
      PendingBattlePreparation.FromTerritoryID;
  ActiveRetreatContext.bAwaitingDestination = true;

  PendingBattlePreparation = FS_BattlePayload();
  PendingBattleReadyState = FSkaldBattleReadyState();
  CommitPendingBattleReadyState(TEXT("RequestDefenderRetreat_ClearReady"));

  auto DispatchToController =
      [](ASkaldPlayerController *Controller,
         TFunctionRef<void(ASkaldPlayerController *)> LocalAction,
         TFunctionRef<void(ASkaldPlayerController *)> ClientAction) {
        if (!Controller) {
          return;
        }
        const bool bIsLocal = Controller->IsLocalController();
        const bool bHasClientConnection =
            !bIsLocal && Controller->GetNetConnection() != nullptr;
        const bool bShouldExecuteLocal = bIsLocal || !bHasClientConnection;
        if (bShouldExecuteLocal) {
          LocalAction(Controller);
        }
        if (bHasClientConnection) {
          ClientAction(Controller);
        }
      };

  auto HidePreparePrompt = [&](ASkaldPlayerController *Controller) {
    DispatchToController(
        Controller,
        [](ASkaldPlayerController *LocalController) {
          LocalController->HidePrepareForBattlePromptLocal();
        },
        [](ASkaldPlayerController *RemoteController) {
          RemoteController->ClientHidePrepareForBattle();
        });
  };

  auto NotifyEnemyRetreated = [&](ASkaldPlayerController *Controller) {
    // A partial evacuation reopens preparation. The ordinary retreat notice
    // suppresses incoming ready prompts and incorrectly announces surrender.
    if (ActiveRetreatContext.BattlePayload.bRevolt && DefendingTerritory->bIsCapital) return;
    DispatchToController(
        Controller,
        [](ASkaldPlayerController *LocalController) {
          LocalController->NotifyEnemyRetreated();
        },
        [](ASkaldPlayerController *RemoteController) {
          RemoteController->ClientEnemyRetreated();
        });
  };

  auto BeginSelectionForController = [&](ASkaldPlayerController *Controller) {
    if (!Controller) {
      return;
    }
    TArray<int32> CandidateArray =
        ActiveRetreatContext.CandidateTerritoryIds.Array();
    DispatchToController(
        Controller,
        [&](ASkaldPlayerController *LocalController) {
          LocalController->BeginRetreatSelectionLocal(
              ActiveRetreatContext.DefendingTerritoryId, CandidateArray);
        },
        [&](ASkaldPlayerController *RemoteController) {
          RemoteController->ClientBeginRetreatSelection(
              ActiveRetreatContext.DefendingTerritoryId, CandidateArray);
        });
  };

  ASkaldPlayerController *AttackerController =
      ActiveRetreatContext.AttackerController.Get();

  HidePreparePrompt(RequestingController);

  if (AttackerController) {
    HidePreparePrompt(AttackerController);
    NotifyEnemyRetreated(AttackerController);
  }

  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr :
       Controllers) {
    ASkaldPlayerController *Controller = ControllerPtr.Get();
    if (!Controller || Controller == RequestingController ||
        Controller == AttackerController) {
      continue;
    }

    HidePreparePrompt(Controller);
    NotifyEnemyRetreated(Controller);
  }

  UE_LOG(LogSkaldReady, Log,
         TEXT("Defender %s initiated retreat from territory %d."),
         *GetNameSafe(RequestingController),
         ActiveRetreatContext.DefendingTerritoryId);

  BeginSelectionForController(RequestingController);
}

void ATurnManager::ConfirmDefenderRetreatDestination(
    ASkaldPlayerController *RequestingController, int32 TerritoryID) {
  if (!HasAuthority()) {
    return;
  }

  if (!ActiveRetreatContext.IsActive()) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("ConfirmDefenderRetreatDestination ignored: no active retreat."));
    return;
  }

  if (!RequestingController) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("ConfirmDefenderRetreatDestination ignored: missing controller."));
    return;
  }

  ASkaldPlayerState *RequestingState =
      RequestingController->GetPlayerState<ASkaldPlayerState>();
  const int32 DefenderPlayerId =
      ActiveRetreatContext.BattlePayload.DefenderPlayerID;
  if (!RequestingState || ResolveStableOrPlayerId(RequestingState) != DefenderPlayerId) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("ConfirmDefenderRetreatDestination rejected: controller %s is not the defender."),
           *GetNameSafe(RequestingController));
    return;
  }

  if (!ActiveRetreatContext.CandidateTerritoryIds.Contains(TerritoryID)) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("ConfirmDefenderRetreatDestination rejected: territory %d not a valid retreat candidate."),
           TerritoryID);
    const FText InvalidSelectionMessage = NSLOCTEXT(
        "SkaldHUD", "RetreatInvalidSelection",
        "Select a highlighted territory to retreat to.");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(InvalidSelectionMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(InvalidSelectionMessage);
    }
    return;
  }

  AWorldMap *WorldMap = ResolveWorldMap();
  if (!WorldMap) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("ConfirmDefenderRetreatDestination failed: world map unavailable."));
    const FText FailureMessage =
        NSLOCTEXT("SkaldHUD", "RetreatWorldMissingConfirm", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(FailureMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(FailureMessage);
    }
    return;
  }

  ATerritory *DefendingTerritory =
      WorldMap->GetTerritoryById(ActiveRetreatContext.DefendingTerritoryId);
  ATerritory *Destination = WorldMap->GetTerritoryById(TerritoryID);
  ATerritory *AttackerSource =
      WorldMap->GetTerritoryById(ActiveRetreatContext.AttackingTerritoryId);

  if (!DefendingTerritory || !Destination) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("ConfirmDefenderRetreatDestination failed: missing defending (%s) or destination (%s) territory."),
           *GetNameSafe(DefendingTerritory), *GetNameSafe(Destination));
    const FText FailureMessage =
        NSLOCTEXT("SkaldHUD", "RetreatInvalidTerritory", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(FailureMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(FailureMessage);
    }
    return;
  }

  if (Destination->OwningPlayer != RequestingState) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("ConfirmDefenderRetreatDestination rejected: destination territory %d is no longer owned by defender."),
           TerritoryID);
    const FText OwnershipMessage =
        NSLOCTEXT("SkaldHUD", "RetreatLostTerritory", "Cannot Retreat!");
    const bool bIsLocalController = RequestingController->IsLocalController();
    const bool bHasClientConnection =
        !bIsLocalController && RequestingController->GetNetConnection() != nullptr;
    if (bIsLocalController || !bHasClientConnection) {
      RequestingController->NotifyRetreatFailed(OwnershipMessage);
    }
    if (bHasClientConnection) {
      RequestingController->ClientRetreatFailed(OwnershipMessage);
    }
    return;
  }

  const int32 AttackerPlayerId =
      ActiveRetreatContext.BattlePayload.AttackerPlayerID;
  ASkaldPlayerController *AttackerController =
      ActiveRetreatContext.AttackerController.Get();
  ASkaldPlayerState *AttackerState = nullptr;
  if (AttackerController) {
    AttackerState = AttackerController->GetPlayerState<ASkaldPlayerState>();
  }

  if (!AttackerState) {
    if (ASkaldGameState *GameState =
            GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr) {
      AttackerState = GameState->GetPlayerById(AttackerPlayerId);
    }
  }

  const int32 DefenderArmy = FMath::Max(0, DefendingTerritory->ArmyUnits - DefendingTerritory->GarrisonPoints());
  if (DefendingTerritory->bAtlasRules && !SkaldSea::CanSail(DefendingTerritory, Destination, DefenderArmy)) return;
  if (ActiveRetreatContext.BattlePayload.bRevolt && DefendingTerritory->bIsCapital) {
    // Volume II §5. Regulars leave together. The original uprising still fights the garrison.
    FS_BattlePayload Remaining = ActiveRetreatContext.BattlePayload;
    if (DefendingTerritory->OwningPlayer != RequestingState || DefenderArmy <= 0 ||
        DefendingTerritory->GarrisonPoints() <= 0 || Remaining.DefenderArmyCount != DefendingTerritory->ArmyUnits ||
        Destination == DefendingTerritory || !DefendingTerritory->AdjacentTerritories.Contains(Destination)) {
      RequestingController->ClientRetreatFailed(FText::FromString(TEXT("Cannot withdraw these troops.")));
      return;
    }
    Destination->ArmyUnits += DefenderArmy;
    DefendingTerritory->ArmyUnits -= DefenderArmy;
    Remaining.DefenderArmyCount = DefendingTerritory->ArmyUnits;
    ClearActiveRetreatContext();
    Destination->RefreshAppearance();
    Destination->ForceNetUpdate();
    DefendingTerritory->RefreshAppearance();
    DefendingTerritory->ForceNetUpdate();
    if (auto* Instance = GetGameInstance<USkaldGameInstance>()) Instance->CacheWorldMapSnapshot(GetWorld());
    if (RequestingController->IsLocalController() || !RequestingController->GetNetConnection())
      RequestingController->CompleteRetreatSelectionLocal();
    else
      RequestingController->ClientCompleteRetreat();
    UE_LOG(LogSkaldReady, Display, TEXT("[CapitalWithdrawal] Site=%d Destination=%d Regulars=%d Garrison=%d Rebels=%d"),
        Remaining.TargetTerritoryID, Destination->TerritoryID, DefenderArmy, Remaining.DefenderArmyCount, Remaining.ArmyCountSent);
    const FString Notice = FString::Printf(TEXT("%s   /   %d regular points withdrew to %s.   %d garrison points remain."),
        *DefendingTerritory->TerritoryName, DefenderArmy, *Destination->TerritoryName, Remaining.DefenderArmyCount);
    for (auto* Viewer : GetControllers()) {
      auto* Seat = Viewer ? Viewer->GetPlayerState<ASkaldPlayerState>() : nullptr;
      if (Seat && !Seat->bIsAI) Viewer->ClientOpeningMessage(Notice);
    }
    BeginReadyPhase(Remaining, TEXT("CapitalRevoltWithdrawal"));
    return;
  }
  const int32 AttackerArmySent =
      FMath::Max(0, ActiveRetreatContext.BattlePayload.ArmyCountSent);

  Destination->ArmyUnits += DefenderArmy;
  RequestingState->Campaign.EligibleRelics &= ~DefendingTerritory->Relics.Held;
  Destination->Relics.Held |= DefendingTerritory->Relics.Held;
  DefendingTerritory->Relics.Held = 0;
  Destination->ForceNetUpdate();
  Destination->RefreshAppearance();
  DefendingTerritory->ArmyUnits = 0;

  const bool RevoltRetreat = ActiveRetreatContext.BattlePayload.bRevolt;
  if (RevoltRetreat) {
    DefendingTerritory->BecomeNeutral(AttackerArmySent, ActiveRetreatContext.BattlePayload.AttackerFaction);
  } else if (ActiveRetreatContext.BattlePayload.bOceanLanding && AttackerState) {
    DefendingTerritory->ArmyUnits = AttackerArmySent;
    SkaldSea::Unload(AttackerState, DefendingTerritory);
  } else if (AttackerSource) {
    int32 ArmyToMove = AttackerSource->bAtlasRules ? FMath::Min(AttackerArmySent, AttackerSource->MobilePoints()) : AttackerArmySent;
    if (ArmyToMove > AttackerSource->ArmyUnits) {
      UE_LOG(LogSkaldReady, Warning,
             TEXT("Retreat army adjustment: attacker source only has %d units but %d were committed."),
             AttackerSource->ArmyUnits, ArmyToMove);
      ArmyToMove = AttackerSource->ArmyUnits;
    }
    if (AttackerState) {
      const auto& Sent=ActiveRetreatContext.BattlePayload.Marching;
      AttackerState->Campaign.CommitMarch(Sent,AttackerSource->TerritoryID,DefendingTerritory->TerritoryID,true);
      for (const auto& Row : Sent) {
        DefendingTerritory->Relics.Held |= AttackerSource->Relics.Held & Row.Kit;
        AttackerSource->Relics.Held &= ~Row.Kit;
      }
      AttackerState->ForceNetUpdate();
      AttackerSource->ForceNetUpdate();
    }
    AttackerSource->ArmyUnits -= ArmyToMove;
    AttackerSource->RefreshAppearance();
    DefendingTerritory->ArmyUnits = ArmyToMove;
  } else {
    DefendingTerritory->ArmyUnits = AttackerArmySent;
  }

  if (!RevoltRetreat) {
    DefendingTerritory->RecordConquest(AttackerState);
    DefendingTerritory->OwningPlayer = AttackerState;
  }
  DefendingTerritory->RefreshAppearance();

  const int32 CapturedTerritoryId = ActiveRetreatContext.DefendingTerritoryId;
  ClearActiveRetreatContext();
  if (USkaldGameInstance *GameInstance = GetGameInstance<USkaldGameInstance>()) {
    GameInstance->PendingBattle = FS_BattlePayload();
    GameInstance->bTurnStateFrozenForTravel = false;
  }
  PendingBattle = FS_BattlePayload();
  BattleTravelSessionToken.Reset();
  if (ASkaldGameState* State = GetWorld()->GetGameState<ASkaldGameState>()) {
    State->SetActiveBattlePayload(FS_BattlePayload());
    State->ResetBattleParticipants();
  }

  auto DispatchToControllerConfirm =
      [](ASkaldPlayerController *Controller,
         TFunctionRef<void(ASkaldPlayerController *)> LocalAction,
         TFunctionRef<void(ASkaldPlayerController *)> ClientAction) {
        if (!Controller) {
          return;
        }
        const bool bIsLocal = Controller->IsLocalController();
        const bool bHasClientConnection =
            !bIsLocal && Controller->GetNetConnection() != nullptr;
        const bool bShouldExecuteLocal = bIsLocal || !bHasClientConnection;
        if (bShouldExecuteLocal) {
          LocalAction(Controller);
        }
        if (bHasClientConnection) {
          ClientAction(Controller);
        }
      };

  DispatchToControllerConfirm(
      RequestingController,
      [](ASkaldPlayerController *LocalController) {
        LocalController->CompleteRetreatSelectionLocal();
      },
      [](ASkaldPlayerController *RemoteController) {
        RemoteController->ClientCompleteRetreat();
      });

  DispatchToControllerConfirm(
      RequestingController,
      [](ASkaldPlayerController *LocalController) {
        LocalController->NotifyRetreatSuccessful();
      },
      [](ASkaldPlayerController *RemoteController) {
        RemoteController->ClientRetreatSuccessful();
      });

  DispatchToControllerConfirm(
      RequestingController,
      [](ASkaldPlayerController *LocalController) {
        LocalController->HandleWorldStateChanged();
      },
      [](ASkaldPlayerController *RemoteController) {
        RemoteController->HandleWorldStateChanged();
      });

  if (AttackerController) {
    DispatchToControllerConfirm(
        AttackerController,
        [](ASkaldPlayerController *LocalController) {
          LocalController->HandleWorldStateChanged();
        },
        [](ASkaldPlayerController *RemoteController) {
          RemoteController->HandleWorldStateChanged();
        });
  }

  if (ASkaldGameMode *GameMode =
          GetWorld() ? GetWorld()->GetAuthGameMode<ASkaldGameMode>() : nullptr) {
    GameMode->CheckVictoryConditions();
  }

  OnWorldStateChanged.Broadcast();
  if (RevoltRetreat && !IsMatchComplete()) ScheduleRevolts();

  UE_LOG(LogSkaldReady, Log,
         TEXT("Defender retreated to territory %d. Attacker claimed territory %d."),
         TerritoryID, CapturedTerritoryId);
}

void ATurnManager::RequestPrepareBattle(const FS_BattlePayload &Battle) {
  BeginReadyPhase(Battle, TEXT("RequestPrepareBattle"));
}

void ATurnManager::MarkParticipantActive(ASkaldPlayerState *Participant) const
{
  if (!Participant)
  {
    return;
  }

  Participant->bIsActiveBattlePlayer = true;
  UE_LOG(LogSkaldBattle, Log, TEXT("MarkParticipantActive PlayerId=%d Name=%s"),
         Participant->GetPlayerId(),
         *Participant->GetResolvedPlayerName(TEXT("MarkParticipantActive")));
}

void ATurnManager::CacheBattleParticipants(const FS_BattlePayload &Battle)
{
  if (!HasAuthority())
  {
    return;
  }

  ASkaldGameState *GameState = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr;
  if (!GameState)
  {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("CacheBattleParticipants aborted: GameState missing (From=%d To=%d Attacker=%d Defender=%d)."),
           Battle.FromTerritoryID, Battle.TargetTerritoryID, Battle.AttackerPlayerID,
           Battle.DefenderPlayerID);
    return;
  }

  for (APlayerState *PlayerState : GameState->PlayerArray)
  {
    if (ASkaldPlayerState *SkaldPS = Cast<ASkaldPlayerState>(PlayerState))
    {
      SkaldPS->bIsActiveBattlePlayer = false;
    }
  }

  GameState->ResetBattleParticipants();

  auto BuildEntry = [&](ASkaldPlayerState *Participant, int32 PlayerId, const FString &DisplayName,
                        ESkaldFaction Faction, bool bIsAI, bool bResolvedByStableId, int32 PendingBudget)
  {
    FBattlePlayerEntry Entry;
    Entry.PlayerId = bResolvedByStableId && Participant ? PlayerId
                                                        : Participant ? Participant->GetPlayerId()
                                                                      : PlayerId;
    Entry.DisplayName = Participant ? Participant->GetResolvedPlayerName(TEXT("CacheBattleParticipants")) : DisplayName;
    Entry.Faction = (Battle.bRevolt || Battle.bNeutralDefence) ? Faction :
        Participant && Participant->Faction != ESkaldFaction::None ? Participant->Faction : Faction;
    Entry.bIsAI = Participant ? Participant->bIsAI : bIsAI;
    Entry.PendingArmyBudget = PendingBudget;

    UE_LOG(LogSkaldBattle, Log,
           TEXT("CacheBattleParticipants: PlayerId=%d Name=%s Faction=%d AI=%s"),
           Entry.PlayerId, *Entry.DisplayName, static_cast<int32>(Entry.Faction),
           Entry.bIsAI ? TEXT("true") : TEXT("false"));

    GameState->UpsertBattleEntry(Entry);
    MarkParticipantActive(Participant);
  };

  auto ResolveParticipantStateByStableId = [GameState](int32 StableId,
                                                      const TCHAR *RoleLabel)
      -> ASkaldPlayerState * {
    ASkaldPlayerState *ByStable = GameState->GetPlayerByStableId(StableId);
    if (ByStable)
    {
      UE_LOG(LogSkaldBattle, Log,
             TEXT("CacheBattleParticipants: Resolved %s via StableId=%d -> %s"),
             RoleLabel, StableId,
             *ByStable->GetResolvedPlayerName(TEXT("CacheBattleParticipants.Stable")));
    }
    return ByStable;
  };

  ASkaldPlayerState *Attacker = GameState->GetPlayerById(Battle.AttackerPlayerID);
  const bool bAttackerResolvedByStableId = !Attacker;
  if (!Attacker)
  {
    Attacker = ResolveParticipantStateByStableId(Battle.AttackerPlayerID, TEXT("Attacker"));
  }

  ASkaldPlayerState *Defender = GameState->GetPlayerById(Battle.DefenderPlayerID);
  const bool bDefenderResolvedByStableId = !Defender;
  if (!Defender)
  {
    Defender = ResolveParticipantStateByStableId(Battle.DefenderPlayerID, TEXT("Defender"));
  }

  const int32 AttackerBudget = Battle.ArmyCountSent;
  const int32 DefenderBudget = Battle.DefenderArmyCount > 0 ? Battle.DefenderArmyCount : Battle.ArmyCountSent;

  BuildEntry(Attacker, Battle.AttackerPlayerID, Battle.AttackerDisplayName, Battle.AttackerFaction,
             Battle.bAttackerIsAI, bAttackerResolvedByStableId && Attacker != nullptr, AttackerBudget);
  BuildEntry(Defender, Battle.DefenderPlayerID, Battle.DefenderDisplayName, Battle.DefenderFaction,
             Battle.bDefenderIsAI, bDefenderResolvedByStableId && Defender != nullptr, DefenderBudget);
}

void ATurnManager::ChooseRefuge(int32 Side, int32 Site, int32 Destination) {
  auto& Pending=PendingBattlePreparation;
  if (!HasAuthority() || Side<0 || Pending.DefenderPlayerID!=Side ||
      Pending.TargetTerritoryID!=Site || PendingBattleReadyState.bDefenderReady ||
      ActiveRetreatContext.IsActive()) return;
  for (const auto& Route : Pending.Exits)
    if (Route.Site==Destination) { Pending.Refuge=Route; return; }
}

void ATurnManager::BeginReadyPhase(const FS_BattlePayload &Battle,
                                   const TCHAR *Context) {
  if (USkaldGameInstance* GI = GetGameInstance<USkaldGameInstance>()) { const FSkaldTravelState& TS = GI->GetTravelState(); const bool bComplete = TS.ExpectedControllers > 0 && TS.AttackerPlayerId > 0 && TS.DefenderPlayerId > 0 && TS.CachedTerritories.Num() > 0; UE_LOG(LogSkald, Log, TEXT("[TravelState] Validity=%s Expected=%d Attacker=%d Defender=%d CachedTerritories=%d"), bComplete ? TEXT("Complete") : (TS.bValid ? TEXT("Partial") : TEXT("Invalid")), TS.ExpectedControllers, TS.AttackerPlayerId, TS.DefenderPlayerId, TS.CachedTerritories.Num()); if (TS.bValid && !bComplete) { UE_LOG(LogSkald, Warning, TEXT("[TravelState][WARN] Consumed non-complete state")); } }
  if (!HasAuthority()) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("BeginReadyPhase called without authority; ignoring."));
    return;
  }

  // Rebuild the subset even for a preparation initiated through Blueprint.
  // Client-provided profile/HP/custody must never become campaign state.
  FS_BattlePayload NormalizedBattle = Battle;
  NormalizedBattle.Marching.Reset();
  NormalizedBattle.Exits.Reset();
  NormalizedBattle.Refuge = FSkaldExitRoute{};
  NormalizedBattle.Settlement.Reset();

  if (auto* ActivePC = GetActiveController()) {
    if (auto* PublicSide = ActivePC->GetPlayerState<ASkaldPlayerState>()) {
      const auto& CampaignBook=PublicSide->Campaign;
      NormalizedBattle.BattleFate = CampaignBook.Fate();
      if (!Battle.bRevolt && !Battle.bOceanLanding && CampaignBook.HasCompany(Battle.FromTerritoryID)) {
        auto* Board=ResolveWorldMap();
        auto* Origin=Board ? Board->GetTerritoryById(Battle.FromTerritoryID) : nullptr;
        std::vector<int> Picks;
        if (!Origin || Origin->OwningPlayer!=PublicSide || CampaignBook.bPhysicians ||
            !SkaldMarch::Select(CampaignBook.Warband,Battle.FromTerritoryID,Battle.ArmyCountSent,
                              SkaldMarch::ReserveFor(CampaignBook.Warband,Origin->TerritoryID,Origin->ArmyUnits,Origin->bIsCapital ? 10 : 1),Picks)) {
          if (auto* Instance=GetGameInstance<USkaldGameInstance>()) Instance->bTurnStateFrozenForTravel=false;
          ActivePC->ClientEngineeringMessage(TEXT("Choose whole fighters for this march."));
          return;
        }
        for (int32 I : Picks) NormalizedBattle.Marching.Add(CampaignBook.Warband[I]);
      }
    }
  }

  if (NormalizedBattle.DefenderArmyCount <= 0) {
    NormalizedBattle.DefenderArmyCount = NormalizedBattle.ArmyCountSent;
  }

  UE_LOG(LogSkaldReady, Log,
         TEXT("[BattlePrep] BeginReadyPhase Context=%s Attacker=%d Defender=%d From=%d To=%d AttackerBudget=%d DefenderBudget=%d"),
         Context ? Context : TEXT("BeginReadyPhase"), NormalizedBattle.AttackerPlayerID,
         NormalizedBattle.DefenderPlayerID, NormalizedBattle.FromTerritoryID,
         NormalizedBattle.TargetTerritoryID, NormalizedBattle.ArmyCountSent,
         NormalizedBattle.DefenderArmyCount);

  ClearActiveRetreatContext();

  USkaldGameInstance *GameInstance = GetGameInstance<USkaldGameInstance>();
  ASkaldGameState *GameState = GetWorld() ?
                                  GetWorld()->GetGameState<ASkaldGameState>()
                                  : nullptr;
  AWorldMap *WorldMap = ResolveWorldMap();

  auto ResolveParticipantState = [&](bool bIsAttacker) -> ASkaldPlayerState * {
    const int32 TerritoryId =
        bIsAttacker ? NormalizedBattle.FromTerritoryID
                    : NormalizedBattle.TargetTerritoryID;

    if (!((NormalizedBattle.bRevolt || NormalizedBattle.bOceanLanding) && bIsAttacker) && WorldMap && TerritoryId > 0) {
      if (ATerritory *Territory = WorldMap->GetTerritoryById(TerritoryId)) {
        if (ASkaldPlayerState *Owner = Territory->OwningPlayer) {
          return Owner;
        }
      }
    }

    const int32 PlayerId = bIsAttacker ? NormalizedBattle.AttackerPlayerID
                                       : NormalizedBattle.DefenderPlayerID;
    if (GameState && PlayerId > 0) {
      if (auto *ByStable = GameState->GetPlayerByStableId(PlayerId)) return ByStable;
      if (ASkaldPlayerState *ById = GameState->GetPlayerById(PlayerId)) {
        return ById;
      }
    }

    const FString ParticipantDisplayName =
        bIsAttacker ? NormalizedBattle.AttackerDisplayName
                    : NormalizedBattle.DefenderDisplayName;
    const ESkaldFaction ParticipantFaction =
        bIsAttacker ? NormalizedBattle.AttackerFaction
                    : NormalizedBattle.DefenderFaction;

    if (!GameState) {
      return nullptr;
    }

    if (!ParticipantDisplayName.IsEmpty()) {
      for (APlayerState *PlayerState : GameState->PlayerArray) {
        if (ASkaldPlayerState *SkaldPlayerState =
                Cast<ASkaldPlayerState>(PlayerState)) {
          FString CandidateName = SkaldPlayerState->PlayerDisplayName;
          if (CandidateName.IsEmpty()) {
            CandidateName = SkaldPlayerState->GetResolvedPlayerName(
                TEXT("BeginReadyPhaseNameMatch"));
          }

          if (!CandidateName.IsEmpty() &&
              CandidateName.Equals(ParticipantDisplayName,
                                   ESearchCase::IgnoreCase)) {
            return SkaldPlayerState;
          }
        }
      }
    }

    if (ParticipantFaction != ESkaldFaction::None) {
      ASkaldPlayerState *UniqueFactionMatch = nullptr;
      ASkaldPlayerState *UniqueAIFactionMatch = nullptr;
      int32 FactionMatchCount = 0;
      int32 FactionAIMatchCount = 0;

      for (APlayerState *PlayerState : GameState->PlayerArray) {
        if (ASkaldPlayerState *SkaldPlayerState =
                Cast<ASkaldPlayerState>(PlayerState)) {
          if (SkaldPlayerState->Faction != ParticipantFaction) {
            continue;
          }

          ++FactionMatchCount;
          if (!UniqueFactionMatch) {
            UniqueFactionMatch = SkaldPlayerState;
          }

          if (SkaldPlayerState->bIsAI) {
            ++FactionAIMatchCount;
            if (!UniqueAIFactionMatch) {
              UniqueAIFactionMatch = SkaldPlayerState;
            }
          }
        }
      }

      if (FactionMatchCount == 1 && UniqueFactionMatch) {
        return UniqueFactionMatch;
      }

      if (FactionMatchCount > 1 && UniqueAIFactionMatch &&
          FactionAIMatchCount == 1) {
        return UniqueAIFactionMatch;
      }
    }

    return nullptr;
  };

  ASkaldPlayerState *AttackerState = ResolveParticipantState(true);
  ASkaldPlayerState *DefenderState = ResolveParticipantState(false);

  const auto LogParticipantResolution = [&](const TCHAR *ParticipantRole,
                                            ASkaldPlayerState *Participant,
                                            int32 PlayerId) {
    if (Participant) {
      const int32 ResolvedId = ResolveStableOrPlayerId(Participant);
      if (PlayerId > 0 && ResolvedId != PlayerId) {
        UE_LOG(LogSkaldReady, Warning,
               TEXT("%s: %s resolved to PlayerId=%d but payload expected %d (potential slot mismatch)."),
               Context ? Context : TEXT("BeginReadyPhase"), ParticipantRole,
               ResolvedId, PlayerId);
      }
      return;
    }

    if (PlayerId > 0) {
      UE_LOG(LogSkaldReady, Warning,
             TEXT("%s: %s PlayerId %d missing during ready phase; clients may see ControlChannel close if state never registers."),
             Context ? Context : TEXT("BeginReadyPhase"), ParticipantRole,
             PlayerId);
    }
  };

  auto ApplyParticipantDetails =
      [&](ASkaldPlayerState *Participant, int32 &PlayerId, bool &bIsAI,
          FString &DisplayName, ESkaldFaction &Faction,
          TSoftObjectPtr<UTexture2D> &FactionEmblem, const TCHAR *ParticipantRole) {
        if (!Participant) {
          return;
        }

        const int32 ResolvedId = ResolveStableOrPlayerId(Participant);
        if (ResolvedId > 0 && ResolvedId != PlayerId) {
          UE_LOG(LogSkald, Verbose,
                 TEXT("%s: remapping %s PlayerID from %d to %d using %s"),
                 Context ? Context : TEXT("BeginReadyPhase"), ParticipantRole,
                 PlayerId, ResolvedId, *Participant->GetName());
          PlayerId = ResolvedId;
        }

        bIsAI = Participant->bIsAI;

        if (DisplayName.IsEmpty()) {
          DisplayName = Participant->GetResolvedPlayerName(ParticipantRole);
        }

        if (Faction == ESkaldFaction::None) {
          Faction = Participant->Faction;
        }

        if (GameInstance && !FactionEmblem.ToSoftObjectPath().IsValid() &&
            Faction != ESkaldFaction::None) {
          TSoftObjectPtr<UTexture2D> Emblem =
              GameInstance->GetFactionEmblem(Faction);
          if (Emblem.ToSoftObjectPath().IsValid()) {
            FactionEmblem = Emblem;
          }
        }
      };

  ApplyParticipantDetails(AttackerState, NormalizedBattle.AttackerPlayerID,
                          NormalizedBattle.bAttackerIsAI,
                          NormalizedBattle.AttackerDisplayName,
                          NormalizedBattle.AttackerFaction,
                          NormalizedBattle.AttackerFactionEmblem,
                          TEXT("Attacker"));

  ApplyParticipantDetails(DefenderState, NormalizedBattle.DefenderPlayerID,
                          NormalizedBattle.bDefenderIsAI,
                          NormalizedBattle.DefenderDisplayName,
                          NormalizedBattle.DefenderFaction,
                          NormalizedBattle.DefenderFactionEmblem,
                          TEXT("Defender"));

  LogParticipantResolution(TEXT("Attacker"), AttackerState,
                           NormalizedBattle.AttackerPlayerID);
  LogParticipantResolution(TEXT("Defender"), DefenderState,
                           NormalizedBattle.DefenderPlayerID);

  auto ResolveParticipantId = [&](ASkaldPlayerState *Participant,
                                  int32 PlayerId) {
    const int32 StableId = ResolveStableOrPlayerId(Participant);
    return StableId > 0 ? StableId : PlayerId;
  };

  NormalizedBattle.AttackerPlayerID =
      ResolveParticipantId(AttackerState, NormalizedBattle.AttackerPlayerID);
  NormalizedBattle.DefenderPlayerID =
      ResolveParticipantId(DefenderState, NormalizedBattle.DefenderPlayerID);

  if (auto* ArtifactMap = ResolveWorldMap()) {
    const auto* OriginSite = ArtifactMap->GetTerritoryById(NormalizedBattle.FromTerritoryID);
    const auto* BattleSite = ArtifactMap->GetTerritoryById(NormalizedBattle.TargetTerritoryID);
    if (!NormalizedBattle.bOceanLanding) NormalizedBattle.AttackingArtifacts = !NormalizedBattle.bRevolt && OriginSite ? OriginSite->Relics.Held : 0;
    if (AttackerState && !NormalizedBattle.Marching.IsEmpty()) {
      for (const auto& Row : AttackerState->Campaign.Warband)
        if (Row.Site==NormalizedBattle.FromTerritoryID &&
            !NormalizedBattle.Marching.ContainsByPredicate([&](const FSkaldWarrior& M){return M.Identity==Row.Identity;}))
          NormalizedBattle.AttackingArtifacts &= ~Row.Kit;
    }
    if (BattleSite && BattleSite->bAtlasRules && DefenderState &&
        !NormalizedBattle.bNeutralDefence && (!BattleSite->bIsCapital || NormalizedBattle.bRevolt)) {
      for (ATerritory* Exit : BattleSite->AdjacentTerritories) {
        if (!IsValid(Exit) || Exit == BattleSite || Exit->OwningPlayer != DefenderState ||
            !SkaldSea::CanSail(BattleSite,Exit,1)) continue;
        FSkaldExitRoute Route;
        Route.Site = Exit->TerritoryID;
        Route.Name = Exit->TerritoryName;
        Route.Capacity = NormalizedBattle.DefenderArmyCount;
        if (SkaldSea::Between(BattleSite,Exit)==SkaldSea::Route::Passage)
          Route.Capacity = int32(FMath::Min<int64>(Route.Capacity,20LL*SkaldSea::Boats(BattleSite)));
        NormalizedBattle.Exits.Add(Route);
      }
      NormalizedBattle.Exits.Sort([](const FSkaldExitRoute& A,const FSkaldExitRoute& B) {
        return A.Capacity==B.Capacity ? A.Site<B.Site : A.Capacity>B.Capacity;
      });
      if (NormalizedBattle.Exits.Num()) NormalizedBattle.Refuge=NormalizedBattle.Exits[0];
    }
    NormalizedBattle.DefendingArtifacts = BattleSite ? BattleSite->Relics.Held : 0;
  }
  if (GameState) {
    GameState->SetActiveBattlePayload(NormalizedBattle);
  }

  CacheBattleParticipants(NormalizedBattle);

  UE_LOG(LogSkaldReady, Verbose,
         TEXT("%s: caching battle participants for ready state (Attacker=%d AI=%s, Defender=%d AI=%s)"),
         Context ? Context : TEXT("BeginReadyPhase"),
         NormalizedBattle.AttackerPlayerID,
         NormalizedBattle.bAttackerIsAI ? TEXT("true") : TEXT("false"),
         NormalizedBattle.DefenderPlayerID,
         NormalizedBattle.bDefenderIsAI ? TEXT("true") : TEXT("false"));

  PendingBattlePreparation = NormalizedBattle;
  const TCHAR *ResolvedContext =
      Context ? Context : TEXT("BeginReadyPhase");

  PendingBattleReadyState = FSkaldBattleReadyState();
  PendingBattleReadyState.AttackerPlayerID =
      NormalizedBattle.AttackerPlayerID;
  PendingBattleReadyState.DefenderPlayerID =
      NormalizedBattle.DefenderPlayerID;
  PendingBattleReadyState.bAttackerIsAI = NormalizedBattle.bAttackerIsAI;
  PendingBattleReadyState.bDefenderIsAI = NormalizedBattle.bDefenderIsAI;
  PendingBattleReadyState.bAttackerReady =
      PendingBattleReadyState.AttackerPlayerID == INDEX_NONE;
  PendingBattleReadyState.bDefenderReady =
      PendingBattleReadyState.DefenderPlayerID == INDEX_NONE;

  const bool bShouldAutoReadyAttackerAI =
      PendingBattleReadyState.bAttackerIsAI &&
      PendingBattleReadyState.AttackerPlayerID != INDEX_NONE &&
      !PendingBattleReadyState.bAttackerReady;

  if (bShouldAutoReadyAttackerAI) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("%s: auto-confirming readiness for AI attacker (PlayerID=%d)."),
           ResolvedContext, PendingBattleReadyState.AttackerPlayerID);
    PendingBattleReadyState.bAttackerReady = true;
  }

  if (PendingBattleReadyState.bAttackerIsAI &&
      PendingBattleReadyState.AttackerPlayerID != INDEX_NONE &&
      !PendingBattleReadyState.bAttackerReady) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("%s: attacker AI waiting for player confirmation."),
           ResolvedContext);
  }

  if (PendingBattleReadyState.bDefenderIsAI &&
      PendingBattleReadyState.DefenderPlayerID != INDEX_NONE &&
      !PendingBattleReadyState.bDefenderReady) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("%s: defender AI waiting for player confirmation."),
           ResolvedContext);
  }

  TryAutoReadyAI(ResolvedContext);

  UE_LOG(LogSkaldReady, Log,
         TEXT("BeginReadyPhase Attacker=%d Defender=%d From=%d To=%d AI(A=%s,D=%s)"),
         PendingBattleReadyState.AttackerPlayerID,
         PendingBattleReadyState.DefenderPlayerID,
         PendingBattlePreparation.FromTerritoryID,
         PendingBattlePreparation.TargetTerritoryID,
         PendingBattleReadyState.bAttackerIsAI ? TEXT("true") : TEXT("false"),
         PendingBattleReadyState.bDefenderIsAI ? TEXT("true") : TEXT("false"));

  CommitPendingBattleReadyState(ResolvedContext);
  TryAdvanceFromReadyToBattle(ResolvedContext);
}

void ATurnManager::TriggerGridBattle(const FS_BattlePayload &Battle) {
  if (IsMatchComplete()) {
    return;
  }
  FS_BattlePayload SeededBattle = Battle;
  SeededBattle.RandomSeed = FMath::Rand();
  const uint32 BattlePayloadHash = GetTypeHash(Battle);

  USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();
  if (GI && GI->IsTravelPending() && LastTriggeredBattlePayloadHash != 0 &&
      LastTriggeredBattlePayloadHash == BattlePayloadHash) {
    UE_LOG(LogSkald, Warning,
           TEXT("TriggerGridBattle ignored duplicate while travel pending (Hash=%u From=%d To=%d Attacker=%d Defender=%d)."),
           BattlePayloadHash, Battle.FromTerritoryID, Battle.TargetTerritoryID,
           Battle.AttackerPlayerID, Battle.DefenderPlayerID);
    return;
  }
  if (GI && GI->bIsInBattleMap) {
    UE_LOG(LogSkald, Warning,
           TEXT("TriggerGridBattle ignored: battle map already active (Token=%s From=%d To=%d)."),
           *BattleTravelSessionToken, Battle.FromTerritoryID,
           Battle.TargetTerritoryID);
    return;
  }

  if (GI && (GI->bTravelPending || GI->bPendingBattleResolution)) {
    UE_LOG(LogSkald, Verbose,
           TEXT("TriggerGridBattle deferred: travel/resolution in progress (TravelPending=%s PendingResolution=%s)"),
           GI->bTravelPending ? TEXT("true") : TEXT("false"),
           (GI->bPendingBattleResolution && GI->PendingBattleResolution.bValid)
               ? TEXT("true")
               : TEXT("false"));

    DeferredPendingBattle = SeededBattle;

    if (UWorld *World = GetWorld()) {
      if (!World->GetTimerManager().IsTimerActive(PendingBattleStreamRetryHandle)) {
        FTimerDelegate RetryDelegate =
            FTimerDelegate::CreateUObject(this, &ATurnManager::RetryPendingBattleStream);
        constexpr float RetryDelaySeconds = 0.1f;
        World->GetTimerManager().SetTimer(PendingBattleStreamRetryHandle, RetryDelegate,
                                          RetryDelaySeconds, false);
      }
    }
    return;
  }

  ClearBattleResultAcknowledgements();

  bool bGameModeHasSnapshotAfterCall = GI && GI->CachedWorldMapTerritories.Num() > 0;

  if (UWorld *ExistingWorld = GetWorld()) {
    ExistingWorld->GetTimerManager().ClearTimer(PendingBattleStreamRetryHandle);
  }

  if (UWorld *World = GetWorld()) {
    SeededBattle.ReturnMap = ResolveCanonicalReturnMapFromWorld(World);

    if (SeededBattle.ReturnMap.IsEmpty()) {
      const FString FallbackMap = GetFallbackOverviewMapPackageName();
      UE_LOG(LogSkald, Error,
             TEXT("TriggerGridBattle: Failed to resolve a canonical return map for world %s. Falling back to '%s'."),
             *GetNameSafe(World), *FallbackMap);
      SeededBattle.ReturnMap = FallbackMap;
      if (GI) {
        GI->SetPendingReturnMap(FallbackMap);
      }
    } else if (!FPackageName::IsValidLongPackageName(SeededBattle.ReturnMap)) {
      UE_LOG(LogSkald, Warning,
             TEXT("TriggerGridBattle resolved return map '%s' which is not a valid long package name."),
             *SeededBattle.ReturnMap);
    } else {
      UE_LOG(LogSkald, Log,
             TEXT("TriggerGridBattle: storing overview map '%s' before streaming battle sublevel."),
             *SeededBattle.ReturnMap);
      if (GI) {
        GI->SetPendingReturnMap(SeededBattle.ReturnMap);
      }
    }

    CachedWorldMap = ResolveWorldMap();

    if (GI) {
      GI->CacheWorldMapSnapshot(World);
      bGameModeHasSnapshotAfterCall =
          (GI->CachedWorldMapTerritories.Num() > 0);
    } else {
      bGameModeHasSnapshotAfterCall = false;
    }
  }
  PendingBattle = SeededBattle;
  DeferredPendingBattle = FS_BattlePayload();
  if (BattleTravelSessionToken.IsEmpty()) {
    BattleTravelSessionToken = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
  }
  LastTriggeredBattlePayloadHash = BattlePayloadHash;

  if (GI) {
    GI->SeedCombatRandomStream(SeededBattle.RandomSeed);
    GI->PendingBattleResolution = FGridBattleResolution();
    GI->bPendingBattleResolution = false;
    if (!GI->GridBattleManager) {
      GI->GridBattleManager = NewObject<UGridBattleManager>(GI);
    }
  }

  // Save the current turn state so it can be restored after travelling.
  if (GI) {
    int32 SavedPlayerId = 0;
    if (Controllers.IsValidIndex(CurrentIndex) &&
        Controllers[CurrentIndex].IsValid()) {
      if (ASkaldPlayerState *PS =
              Controllers[CurrentIndex]->GetPlayerState<ASkaldPlayerState>()) {
        SavedPlayerId = PS->GetStablePlayerId();
      }
    }

    GI->SavedTurnIndex = CurrentIndex;
    GI->SavedTurnPlayerId = SavedPlayerId;

    ETurnPhase PhaseToResume = CurrentPhase;
    if (!SeededBattle.bRevolt && PhaseToResume != ETurnPhase::Attack) {
      UE_LOG(LogSkald, Verbose,
             TEXT("TriggerGridBattle: forcing resume phase to Attack (was %s)."),
             *UEnum::GetValueAsString(PhaseToResume));
      PhaseToResume = ETurnPhase::Attack;
      CurrentPhase = ETurnPhase::Attack;
    }

    GI->SavedTurnPhase = PhaseToResume;
    GI->bResumeTurns = true;
  }

  // Load a battle map where the grid based combat takes place.
  if (UWorld *World = GetWorld()) {
    if (!GI) {
      GI = GetGameInstance<USkaldGameInstance>();
    }

    const bool bIsCapitalAttack = SeededBattle.IsCapitalAttack;
    // Battle transitions are always in-world streamed sublevels so turn/payload
    // state remains in the same persistent world.
    TSoftObjectPtr<UWorld> SelectedBattleMap;
    if (bIsCapitalAttack && CapitalMaps.Num() > 0) {
      const int32 Index = FMath::RandRange(0, CapitalMaps.Num() - 1);
      SelectedBattleMap = CapitalMaps[Index];
      UE_LOG(LogSkald, Verbose,
             TEXT("TriggerGridBattle: capital attack selecting map '%s'."),
             *SelectedBattleMap.ToString());
    } else if (BattleMapEntries.Num() > 0) {
      const int32 Index = FMath::RandRange(0, BattleMapEntries.Num() - 1);
      const FBattleMapDescriptor &Entry = BattleMapEntries[Index];
      SelectedBattleMap = Entry.Map;
    } else if (BattleMaps.Num() > 0) {
      const int32 Index = FMath::RandRange(0, BattleMaps.Num() - 1);
      SelectedBattleMap = BattleMaps[Index];
    } else if (bIsCapitalAttack) {
      UE_LOG(LogSkald, Warning,
             TEXT("TriggerGridBattle: capital attack has no CapitalMaps configured; falling back to default map."));
    }
    if (!SeededBattle.bRevolt && !SeededBattle.IsCapitalAttack &&
        SkaldSea::Classify(TCHAR_TO_UTF8(*SeededBattle.AttackerTerritoryName),
                           TCHAR_TO_UTF8(*SeededBattle.DefenderTerritoryName)) != SkaldSea::Route::Inland) {
      const auto *Harbour = RevoltMaps.Find(FName(TEXT("Harbour")));
      if (Harbour && !Harbour->IsNull()) SelectedBattleMap = *Harbour;
      else {
        // A Blueprint may still carry its pre-maritime override map. Use the
        // configured coastal board rather than a random inland battle map.
        SelectedBattleMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Blueprints/Maps/Skald_BM_Island_01.Skald_BM_Island_01")));
        for (const auto &Candidate : BattleMaps)
          if (Candidate.ToSoftObjectPath().GetAssetName().Contains(TEXT("Harbour"))) { SelectedBattleMap = Candidate; break; }
      }
      UE_LOG(LogSkald, Display, TEXT("[Maritime] Harbour=%s"), *SelectedBattleMap.ToString());
    }
    if (SeededBattle.bRevolt) {
      const auto Board = SkaldRevolt::Battlefield(SeededBattle.RevoltBoardDie == 0, SeededBattle.RevoltBoardDie);
      const TCHAR *Keys[] = {TEXT("Wilderness"), TEXT("RuinedTown"), TEXT("Village"), TEXT("FortDefence"), TEXT("Town")};
      const FString Wanted = Keys[int32(Board)];
      auto Match = [&](const TSoftObjectPtr<UWorld> &Candidate) {
        const FString Name = Candidate.ToSoftObjectPath().GetAssetName().Replace(TEXT("_"), TEXT(""));
        return Name.Contains(Wanted) && !(Board == SkaldRevolt::Board::Town && Name.Contains(TEXT("Ruin")));
      };
      for (const auto &Entry : BattleMapEntries) if (Match(Entry.Map)) { SelectedBattleMap = Entry.Map; break; }
      for (const auto &Candidate : BattleMaps) if (Match(Candidate)) { SelectedBattleMap = Candidate; break; }
      if (const auto *OverrideMap = RevoltMaps.Find(FName(*Wanted))) {
        if (!OverrideMap->IsNull()) SelectedBattleMap = *OverrideMap;
      }
      UE_LOG(LogSkald, Display, TEXT("[Revolt] Board=%s Die=%d Map=%s"), *Wanted,
             SeededBattle.RevoltBoardDie, *SelectedBattleMap.ToString());
    }
    if (SelectedBattleMap.IsNull()) {
      SelectedBattleMap = TSoftObjectPtr<UWorld>(
          FSoftObjectPath(TEXT("/Game/Blueprints/Maps/Skald_BM_Desert_01.Skald_BM_Desert_01")));
    }

    // Resolve once on authority, before the multicast. The local art package
    // is optional on source-only checkouts. Never swap an unrelated map.
    if (SkaldWar::Enabled() && SelectedBattleMap.ToSoftObjectPath().GetLongPackageName() ==
        TEXT("/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01")) {
      const FSoftObjectPath Revised(TEXT("/Game/Blueprints/Maps/ForestMaps/Skald_BM_Forest_Camp_01_Foundation.Skald_BM_Forest_Camp_01_Foundation"));
      if (FPackageName::DoesPackageExist(Revised.GetLongPackageName())) {
        SelectedBattleMap = TSoftObjectPtr<UWorld>(Revised);
        UE_LOG(LogSkald, Display, TEXT("[Battlefield] Forest Camp Foundation selected"));
      }
    } else if (SkaldWar::Enabled() && !(bIsCapitalAttack && CapitalMaps.Num() > 0)) {
      // Resolve only reviewed local packages. Never use a wildcard that
      // could select a draft, nor change a dedicated capital siege level.
      static const struct { const TCHAR* Source; const TCHAR* Suffix; } Layouts[] = {
          {TEXT("/Game/Blueprints/Maps/Ruins/Ruins_01"), TEXT("_BattlefieldsB")},
          {TEXT("/Game/Blueprints/Maps/Skald_BM_Tundra_01"), TEXT("_Battlefields")},
          {TEXT("/Game/Blueprints/Maps/TundraMaps/Skald_Tundra_BM_02"), TEXT("_Battlefields")},
          {TEXT("/Game/Blueprints/Maps/Skald_BM_Desert_01"), TEXT("_BattlefieldsB")},
          {TEXT("/Game/Blueprints/Maps/Skald_BM_Island_01"), TEXT("_BattlefieldsB")},
          {TEXT("/Game/Arena/Maps/Demonstration"), TEXT("_Battlefields")},
      };
      const FString Original = SelectedBattleMap.ToSoftObjectPath().GetLongPackageName();
      for (const auto& Layout : Layouts) {
        if (Original != Layout.Source) continue;
        const FString Package = Original + Layout.Suffix;
        if (FPackageName::DoesPackageExist(Package)) {
          const FSoftObjectPath Path(Package + TEXT(".") + FPackageName::GetShortName(Package));
          SelectedBattleMap = TSoftObjectPtr<UWorld>(Path);
          UE_LOG(LogSkald, Display, TEXT("[Battlefield] Local layout %s"), *Package);
        }
        break;
      }
    }

    const ENetMode NetMode = World->GetNetMode();
    UE_LOG(LogSkald, Log,
           TEXT("TriggerGridBattle: streaming battle sublevel transition required (net mode %d)."),
           static_cast<int32>(NetMode));

    ASkaldGameState *GS = World->GetGameState<ASkaldGameState>();

    FSkaldTravelState TravelState;
    int32 ValidHumanControllers = 0;
    for (const TWeakObjectPtr<ASkaldPlayerController> &Ptr : Controllers) {
      if (!Ptr.IsValid()) {
        continue;
      }

      const ASkaldPlayerState *ControllerPS =
          Ptr->GetPlayerState<ASkaldPlayerState>();
      if (!ControllerPS || !ControllerPS->bIsAI) {
        ++ValidHumanControllers;
      }
    }
    TravelState.ExpectedControllers = FMath::Max(1, ValidHumanControllers);
    TravelState.AttackerTerritory = SeededBattle.FromTerritoryID;
    TravelState.DefenderTerritory = SeededBattle.TargetTerritoryID;
    TravelState.AttackerPlayerId = SeededBattle.AttackerPlayerID;
    TravelState.DefenderPlayerId = SeededBattle.DefenderPlayerID;
    TravelState.AttackerArmyBudget = SeededBattle.ArmyCountSent;
    TravelState.DefenderArmyBudget = SeededBattle.DefenderArmyCount;
    if (TravelState.DefenderArmyBudget <= 0) {
      TravelState.DefenderArmyBudget =
          SeededBattle.DefenderArmyCount > 0 ? SeededBattle.DefenderArmyCount
                                             : SeededBattle.ArmyCountSent;
    }
    // Ensure the travel state reuses the canonical (or fallback) return map we
    // already resolved for the pending battle payload so clients always know
    // where to go back after combat.
    TravelState.ReturnMap = SeededBattle.ReturnMap;

    AWorldMap *WorldMap = ResolveWorldMap();
    TArray<FS_Territory> TerritorySnapshots;
    bool bUsedCachedFallback = false;
    TSet<int32> HumanOwnedTerritoryIds;
    bool bCapturedFromLiveWorld =
        CaptureWorldSnapshot(TerritorySnapshots, &HumanOwnedTerritoryIds);

    if (bCapturedFromLiveWorld) {
      TravelState.HumanOwnedTerritories.Reserve(
          TravelState.HumanOwnedTerritories.Num() +
          HumanOwnedTerritoryIds.Num());
      for (int32 TerritoryId : HumanOwnedTerritoryIds) {
        TravelState.HumanOwnedTerritories.AddUnique(TerritoryId);
      }
    }

    const bool bHasFallbackSnapshot =
        GI && GI->CachedWorldMapTerritories.Num() > 0;

    if (!bCapturedFromLiveWorld && bHasFallbackSnapshot) {
      bUsedCachedFallback = true;
      TerritorySnapshots = GI->CachedWorldMapTerritories;
      for (const FS_Territory &Snapshot : TerritorySnapshots) {
        if (Snapshot.OwnerPlayerID > 0 && GS) {
          if (ASkaldPlayerState *OwnerPS = GS->GetPlayerById(Snapshot.OwnerPlayerID)) {
            if (OwnerPS && !OwnerPS->bIsAI && Snapshot.TerritoryID > 0) {
              TravelState.HumanOwnedTerritories.AddUnique(Snapshot.TerritoryID);
            }
          }
        }
      }
      bCapturedFromLiveWorld = false;
    }

    if (TerritorySnapshots.Num() == 0) {
      UE_LOG(LogSkald, Warning,
             TEXT("TriggerGridBattle could not capture a territory snapshot (fallbackUsed=%d)"),
             bUsedCachedFallback ? 1 : 0);
    } else {
      UE_LOG(LogSkald, Verbose,
             TEXT("TriggerGridBattle captured %d territory snapshots (fallbackUsed=%d)"),
             TerritorySnapshots.Num(), bUsedCachedFallback ? 1 : 0);
    }

    TArray<FS_Territory> TravelSnapshots = TerritorySnapshots;
    if (bCapturedFromLiveWorld && GI) {
      const int32 NewSnapshotCount = TerritorySnapshots.Num();
      if (!bGameModeHasSnapshotAfterCall && NewSnapshotCount > 0) {
        UE_LOG(LogSkald, Warning,
               TEXT("TriggerGridBattle captured world snapshot on turn manager after GameMode capture failed (%d territories)"),
               NewSnapshotCount);
      }
      GI->CachedWorldMapTerritories = MoveTemp(TerritorySnapshots);
    } else {
      TerritorySnapshots.Reset();
    }

    TravelState.CachedTerritories = MoveTemp(TravelSnapshots);

    if (UWorld *WorldContext = World) {
      if (ASkaldGameMode *GameMode = WorldContext->GetAuthGameMode<ASkaldGameMode>()) {
        const TArray<FS_PlayerData> &PlayerSnapshots =
            GameMode->GetPlayerDataSnapshots();
        if (PlayerSnapshots.Num() > 0) {
          TravelState.PlayerSnapshots = PlayerSnapshots;
        }
      }
    }

    auto ResolveSnapshotPlayerId = [](ASkaldPlayerState *PS) {
      if (!PS) {
        return 0;
      }

      const int32 StableId = PS->GetStablePlayerId();
      if (StableId > 0) {
        return StableId;
      }

      const int32 AuthoritativeId = PS->GetAuthoritativePlayerId();
      if (AuthoritativeId > 0) {
        return AuthoritativeId;
      }

      return PS->GetPlayerId();
    };

    auto ResolveControllerIndex = [&](ASkaldPlayerState *State) -> int32 {
      if (!State) {
        return INDEX_NONE;
      }
      if (ASkaldPlayerController *Owner = Cast<ASkaldPlayerController>(State->GetOwner())) {
        return Controllers.IndexOfByPredicate(
            [Owner](const TWeakObjectPtr<ASkaldPlayerController> &Ptr) {
              return Ptr.Get() == Owner;
            });
      }
      return INDEX_NONE;
    };

    if (TravelState.PlayerSnapshots.Num() == 0 && GS) {
      TravelState.PlayerSnapshots.Reserve(GS->PlayerArray.Num());
      for (APlayerState *BasePS : GS->PlayerArray) {
        if (ASkaldPlayerState *SkaldPS = Cast<ASkaldPlayerState>(BasePS)) {
          FS_PlayerData Snapshot;
          Snapshot.PlayerID = ResolveSnapshotPlayerId(SkaldPS);
          Snapshot.PlayerName = SkaldPS->GetResolvedPlayerName(TEXT("TravelState"));
          Snapshot.DisplayName = SkaldPS->PlayerDisplayName;
          Snapshot.DesiredControllerIndex = ResolveControllerIndex(SkaldPS);
          Snapshot.DesiredTurnIndex = Snapshot.DesiredControllerIndex;
          Snapshot.IsAI = SkaldPS->bIsAI;
          Snapshot.IsHuman = !SkaldPS->bIsAI;
          Snapshot.IsEliminated = SkaldPS->IsEliminated;
          Snapshot.Resources = SkaldPS->Resources;
          Snapshot.Campaign = SkaldPS->Campaign;
          Snapshot.Faction = SkaldPS->Faction;
          TravelState.PlayerSnapshots.Add(MoveTemp(Snapshot));
        }
      }
    }

    if (GS && TravelState.PlayerSnapshots.Num() > 0) {
      TMap<int32, int32> SnapshotIndexById;
      SnapshotIndexById.Reserve(TravelState.PlayerSnapshots.Num());
      for (int32 Index = 0; Index < TravelState.PlayerSnapshots.Num(); ++Index) {
        const int32 PlayerId = TravelState.PlayerSnapshots[Index].PlayerID;
        if (PlayerId > 0 && !SnapshotIndexById.Contains(PlayerId)) {
          SnapshotIndexById.Add(PlayerId, Index);
        }
      }

        TSet<int32> ValidPlayerIds;
        for (APlayerState *BasePS : GS->PlayerArray) {
          ASkaldPlayerState *SkaldPS = Cast<ASkaldPlayerState>(BasePS);
          if (!SkaldPS) {
            continue;
          }

          const int32 PlayerId = ResolveSnapshotPlayerId(SkaldPS);
          if (PlayerId <= 0) {
            continue;
          }

          ValidPlayerIds.Add(PlayerId);

        FS_PlayerData *SnapshotPtr = nullptr;
          if (int32 *ExistingIndex = SnapshotIndexById.Find(PlayerId)) {
            SnapshotPtr = &TravelState.PlayerSnapshots[*ExistingIndex];
          } else {
            const int32 NewIndex = TravelState.PlayerSnapshots.AddDefaulted();
            SnapshotPtr = &TravelState.PlayerSnapshots[NewIndex];
            SnapshotPtr->PlayerID = PlayerId;
            SnapshotIndexById.Add(PlayerId, NewIndex);
          }

        SnapshotPtr->PlayerName =
            SkaldPS->GetResolvedPlayerName(TEXT("TravelState"));
        SnapshotPtr->DisplayName = SkaldPS->PlayerDisplayName;
        SnapshotPtr->DesiredControllerIndex = ResolveControllerIndex(SkaldPS);
        SnapshotPtr->DesiredTurnIndex = SnapshotPtr->DesiredControllerIndex;
        SnapshotPtr->IsAI = SkaldPS->bIsAI;
        SnapshotPtr->IsHuman = !SkaldPS->bIsAI;
        SnapshotPtr->IsEliminated = SkaldPS->IsEliminated;
        SnapshotPtr->Resources = SkaldPS->Resources;
        SnapshotPtr->Campaign = SkaldPS->Campaign;
        SnapshotPtr->Faction = SkaldPS->Faction;
      }

      TravelState.PlayerSnapshots.RemoveAll([&](const FS_PlayerData &Snapshot) {
        return Snapshot.PlayerID <= 0 || !ValidPlayerIds.Contains(Snapshot.PlayerID);
      });
    }

    if (GI) {
      GI->SetPendingTravelSnapshot(TravelState.CachedTerritories);
    }

    if (TravelState.CachedTerritories.Num() == 0) {
      UE_LOG(LogSkald, Warning,
             TEXT("TriggerGridBattle deferred: territory snapshot unavailable; retrying before streaming."));

      if (GI) {
        GI->SetTravelPending(false);
        GI->SetBattleMapActive(false);
        GI->bResumeTurns = false;
      }

      if (World && !World->GetTimerManager().IsTimerActive(PendingBattleStreamRetryHandle)) {
        FTimerDelegate RetryDelegate = FTimerDelegate::CreateUObject(
            this, &ATurnManager::RetryPendingBattleStream);
        constexpr float RetryDelaySeconds = 0.1f;
        World->GetTimerManager().SetTimer(PendingBattleStreamRetryHandle, RetryDelegate,
                                          RetryDelaySeconds, false);
      }

      return;
    }

    if (World) {
      World->GetTimerManager().ClearTimer(PendingBattleStreamRetryHandle);
    }

    FS_BattlePayload PendingPayload = SeededBattle;
    PendingPayload.FromTerritoryID = SeededBattle.FromTerritoryID;
    PendingPayload.TargetTerritoryID = SeededBattle.TargetTerritoryID;

    auto FindTerritory = [&](int32 TerritoryId) -> ATerritory * {
      if (!WorldMap) {
        return nullptr;
      }
      for (ATerritory *Territory : WorldMap->Territories) {
        if (Territory && Territory->TerritoryID == TerritoryId) {
          return Territory;
        }
      }
      return nullptr;
    };

    auto ResolveParticipant =
        [&](int32 TerritoryId, ASkaldPlayerState *ExistingPS, int32 &OutPlayerID,
            FString &OutName, ESkaldFaction &OutFaction, bool &bOutIsAI,
            TSoftObjectPtr<UTexture2D> &OutEmblem) -> ASkaldPlayerState * {
      ASkaldPlayerState *Resolved = ExistingPS;
      if (!Resolved) {
        if (ATerritory *Territory = FindTerritory(TerritoryId)) {
          Resolved = Territory->OwningPlayer;
        }
      }
      if (!Resolved && GS && OutPlayerID > 0) {
        Resolved = GS->GetPlayerByStableId(OutPlayerID);
        if (!Resolved) {
          Resolved = GS->GetPlayerById(OutPlayerID);
        }
      }
      if (Resolved) {
        OutPlayerID = ResolveSnapshotPlayerId(Resolved);
        OutName = Resolved->GetResolvedPlayerName(TEXT("TriggerGridBattle"));
        OutFaction = Resolved->Faction;
        bOutIsAI = Resolved->bIsAI;
        if (!OutEmblem.ToSoftObjectPath().IsValid() &&
            OutFaction != ESkaldFaction::None) {
          if (USkaldGameInstance *LocalGI =
                  GetGameInstance<USkaldGameInstance>()) {
            OutEmblem = LocalGI->GetFactionEmblem(OutFaction);
          }
        }
      }
      return Resolved;
    };

    if (!PendingPayload.bRevolt && !PendingPayload.bOceanLanding) ResolveParticipant(PendingPayload.FromTerritoryID, nullptr,
                      PendingPayload.AttackerPlayerID,
                      PendingPayload.AttackerDisplayName,
                      PendingPayload.AttackerFaction,
                      PendingPayload.bAttackerIsAI,
                      PendingPayload.AttackerFactionEmblem);
    if (!PendingPayload.bNeutralDefence) ResolveParticipant(PendingPayload.TargetTerritoryID, nullptr,
                      PendingPayload.DefenderPlayerID,
                      PendingPayload.DefenderDisplayName,
                      PendingPayload.DefenderFaction,
                      PendingPayload.bDefenderIsAI,
                      PendingPayload.DefenderFactionEmblem);

    ATerritory *AttackTerritory =
        FindTerritory(PendingPayload.FromTerritoryID);
    ATerritory *DefTerritory = FindTerritory(PendingPayload.TargetTerritoryID);
    if (!PendingPayload.bOceanLanding) PendingPayload.AttackingArtifacts = !PendingPayload.bRevolt && AttackTerritory
        ? AttackTerritory->Relics.Held : 0;
    PendingPayload.DefendingArtifacts = DefTerritory ? DefTerritory->Relics.Held : 0;
    if (PendingPayload.AttackerTerritoryName.IsEmpty() && AttackTerritory) {
      PendingPayload.AttackerTerritoryName = AttackTerritory->TerritoryName;
    }
    if (PendingPayload.DefenderArmyCount <= 0) {
      if (DefTerritory) {
        PendingPayload.DefenderArmyCount = DefTerritory->ArmyUnits;
      }
    }
    if (PendingPayload.DefenderTerritoryName.IsEmpty() && DefTerritory) {
      PendingPayload.DefenderTerritoryName = DefTerritory->TerritoryName;
    }
    if (PendingPayload.DefenderArmyCount <= 0) {
      PendingPayload.DefenderArmyCount = PendingPayload.ArmyCountSent;
    }

    PendingBattle = PendingPayload;
    bool bStreamingBattle = false;
    if (GI) {
      TravelState.TravelSessionToken = BattleTravelSessionToken;
      uint32 PayloadHash = 0; PayloadHash = HashCombine(PayloadHash, ::GetTypeHash(PendingPayload.FromTerritoryID)); PayloadHash = HashCombine(PayloadHash, ::GetTypeHash(PendingPayload.TargetTerritoryID));
      UE_LOG(LogSkald, Log, TEXT("[TravelToken] Token=%s Stage=TriggerGridBattle World=%s Ctx=TriggerGridBattle PayloadValid=1 Hash=%u"), *BattleTravelSessionToken, *GetNameSafe(World), PayloadHash);
      GI->SetTravelState(TravelState);
      PendingBattle = PendingPayload;
      GI->PendingBattle = PendingPayload;
      GI->ArtifactsLeftAtOrigin = 0;

      if (USkaldBattleLevelManager *BattleLevelManager =
              GI->GetBattleLevelManager()) {
        bStreamingBattle = BattleLevelManager->RequestBattleLevel(
            World, SelectedBattleMap, PendingPayload);
      }

      if (bStreamingBattle) {
        if (World->GetNetMode() != NM_Standalone) {
          MulticastStreamBattleLevel(SelectedBattleMap.ToSoftObjectPath(),
                                     TravelState, PendingPayload);
        }
      } else {
        GI->SetTravelPending(true);
      }
    }

    UE_LOG(LogSkald, Log,
           TEXT("TriggerGridBattle: AttackerID=%d Name=%s Budget=%d DefenderID=%d Name=%s Budget=%d HumanOwned=%d CachedTerritories=%d"),
           PendingPayload.AttackerPlayerID, *PendingPayload.AttackerDisplayName,
           PendingPayload.ArmyCountSent, PendingPayload.DefenderPlayerID,
           *PendingPayload.DefenderDisplayName,
           PendingPayload.DefenderArmyCount,
           TravelState.HumanOwnedTerritories.Num(),
           TravelState.CachedTerritories.Num());

    if (!bStreamingBattle) {
      UE_LOG(LogSkald, Warning,
             TEXT("TriggerGridBattle: battle sublevel streaming failed for %s; scheduling retry."),
             *SelectedBattleMap.ToSoftObjectPath().ToString());
      if (GI) {
        // Clear the in-flight streaming gate before scheduling a retry.
        GI->SetTravelPending(false);
      }
      DeferredPendingBattle = PendingPayload;
      if (World &&
          !World->GetTimerManager().IsTimerActive(PendingBattleStreamRetryHandle)) {
        FTimerDelegate RetryDelegate = FTimerDelegate::CreateUObject(
            this, &ATurnManager::RetryPendingBattleStream);
        constexpr float RetryDelaySeconds = 0.15f;
        World->GetTimerManager().SetTimer(PendingBattleStreamRetryHandle,
                                          RetryDelegate, RetryDelaySeconds, false);
      }
    }
  }
}

bool ATurnManager::TryAutoReadyAI(const TCHAR *Context) {
  const TCHAR *ResolvedContext = Context ? Context : TEXT("TryAutoReadyAI");

  const bool bHumanPending =
      (!PendingBattleReadyState.bAttackerIsAI &&
       PendingBattleReadyState.AttackerPlayerID != INDEX_NONE &&
       !PendingBattleReadyState.bAttackerReady) ||
      (!PendingBattleReadyState.bDefenderIsAI &&
       PendingBattleReadyState.DefenderPlayerID != INDEX_NONE &&
       !PendingBattleReadyState.bDefenderReady);

  if (bHumanPending) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("%s: AI auto-ready deferred while waiting for player confirmation."),
           ResolvedContext);
    return false;
  }

  bool bChanged = false;
  const TArray<ASkaldPlayerController *> ControllerSnapshot = GetControllers();
  const auto HasControllerForParticipant =
      [&ControllerSnapshot](int32 ParticipantId) {
        if (ParticipantId == INDEX_NONE) {
          return false;
        }

        for (ASkaldPlayerController *Controller : ControllerSnapshot) {
          if (!Controller) {
            continue;
          }

          if (ASkaldPlayerState *PS =
                  Controller->GetPlayerState<ASkaldPlayerState>()) {
            if (PS->GetPlayerId() == ParticipantId) {
              return true;
            }
          }
        }

        return false;
      };

  const auto AutoReadyParticipant = [&](int32 ParticipantId,
                                        bool bParticipantIsAI,
                                        bool &bParticipantReady,
                                        const TCHAR *ParticipantLabel) {
    if (!bParticipantIsAI || ParticipantId == INDEX_NONE || bParticipantReady) {
      return false;
    }

    if (HasControllerForParticipant(ParticipantId)) {
      UE_LOG(LogSkaldReady, Verbose,
             TEXT("%s: awaiting decision from AI %s (PlayerID=%d)."),
             ResolvedContext, ParticipantLabel, ParticipantId);
      return false;
    }

    UE_LOG(LogSkaldReady, Log,
           TEXT("%s: auto-readying AI %s (PlayerID=%d) due to missing controller."),
           ResolvedContext, ParticipantLabel, ParticipantId);
    bParticipantReady = true;
    return true;
  };

  bChanged |= AutoReadyParticipant(
      PendingBattleReadyState.AttackerPlayerID,
      PendingBattleReadyState.bAttackerIsAI,
      PendingBattleReadyState.bAttackerReady, TEXT("attacker"));

  bChanged |= AutoReadyParticipant(
      PendingBattleReadyState.DefenderPlayerID,
      PendingBattleReadyState.bDefenderIsAI,
      PendingBattleReadyState.bDefenderReady, TEXT("defender"));

  if (!bChanged) {
    const bool bHasAIParticipant =
        (PendingBattleReadyState.bAttackerIsAI &&
         PendingBattleReadyState.AttackerPlayerID != INDEX_NONE) ||
        (PendingBattleReadyState.bDefenderIsAI &&
         PendingBattleReadyState.DefenderPlayerID != INDEX_NONE);

    if (bHasAIParticipant) {
      UE_LOG(LogSkaldReady, Verbose,
             TEXT("%s: AI participants already awaiting confirmation."),
             ResolvedContext);
    }

    return false;
  }

  return true;
}

void ATurnManager::NotifyPlayerReadyForBattle(int32 PlayerID, bool bReady) {
  if (IsMatchComplete()) {
    return;
  }
  const bool bHasPendingBattle =
      PendingBattlePreparation.FromTerritoryID != 0 ||
      PendingBattlePreparation.TargetTerritoryID != 0;
  if (!bHasPendingBattle) {
    UE_LOG(LogSkaldReady, Verbose,
           TEXT("NotifyPlayerReadyForBattle ignored: no pending battle."));
    return;
  }

  ASkaldGameState *GameState = GetWorld()
                                   ? GetWorld()->GetGameState<ASkaldGameState>()
                                   : nullptr;
  if (GameState) {
      ASkaldPlayerState *ResolvedPS =
          GameState->GetPlayerByStableId(PlayerID);
      if (!ResolvedPS) {
        ResolvedPS = GameState->GetPlayerById(PlayerID);
      }

      if (ResolvedPS) {
        PlayerID = ResolveStableOrPlayerId(ResolvedPS);
      }
    }

  const auto ApplyReadyState = [&](int32 ParticipantId, bool bParticipantIsAI,
                                   bool &bParticipantReady,
                                   const TCHAR *ParticipantLabel) {
    if (ParticipantId != PlayerID) {
      return false;
    }

    const bool bEffectiveReady = bReady || ParticipantId == INDEX_NONE;
    if (bParticipantReady == bEffectiveReady) {
      UE_LOG(LogSkaldReady, Verbose,
             TEXT("SetReady unchanged PlayerID=%d Role=%s Ready=%s AI=%s Requested=%s"),
             PlayerID, ParticipantLabel,
             bParticipantReady ? TEXT("true") : TEXT("false"),
             bParticipantIsAI ? TEXT("true") : TEXT("false"),
             bReady ? TEXT("true") : TEXT("false"));
      return false;
    }

    UE_LOG(LogSkaldReady, Log,
           TEXT("SetReady PlayerID=%d Role=%s Ready=%s AI=%s Requested=%s"),
           PlayerID, ParticipantLabel, bEffectiveReady ? TEXT("true") : TEXT("false"),
           bParticipantIsAI ? TEXT("true") : TEXT("false"),
           bReady ? TEXT("true") : TEXT("false"));
    bParticipantReady = bEffectiveReady;
    return true;
  };

  const bool bAttackerChanged = ApplyReadyState(
      PendingBattleReadyState.AttackerPlayerID,
      PendingBattleReadyState.bAttackerIsAI,
      PendingBattleReadyState.bAttackerReady, TEXT("attacker"));

  const bool bDefenderChanged = ApplyReadyState(
      PendingBattleReadyState.DefenderPlayerID,
      PendingBattleReadyState.bDefenderIsAI,
      PendingBattleReadyState.bDefenderReady, TEXT("defender"));

  auto ResetAIReadiness = [&](bool bChangedParticipantReady,
                              bool bOtherParticipantIsAI, bool &bOtherParticipantReady,
                              const TCHAR *OtherLabel) {
    if (bChangedParticipantReady || !bOtherParticipantIsAI ||
        !bOtherParticipantReady) {
      return false;
    }

    UE_LOG(LogSkaldReady, Log,
           TEXT("NotifyPlayerReadyForBattle: clearing AI %s readiness until player reconfirms."),
           OtherLabel);
    bOtherParticipantReady = false;
    return true;
  };

  if (bAttackerChanged && !PendingBattleReadyState.bAttackerIsAI) {
    ResetAIReadiness(PendingBattleReadyState.bAttackerReady,
                     PendingBattleReadyState.bDefenderIsAI,
                     PendingBattleReadyState.bDefenderReady, TEXT("defender"));
  }

  if (bDefenderChanged && !PendingBattleReadyState.bDefenderIsAI) {
    ResetAIReadiness(PendingBattleReadyState.bDefenderReady,
                     PendingBattleReadyState.bAttackerIsAI,
                     PendingBattleReadyState.bAttackerReady, TEXT("attacker"));
  }

  if (!bAttackerChanged && !bDefenderChanged) {
    UE_LOG(LogSkaldReady, Warning,
           TEXT("NotifyPlayerReadyForBattle: PlayerID %d is not part of the pending battle."),
           PlayerID);
    return;
  }

  TryAutoReadyAI(TEXT("NotifyPlayerReadyForBattle"));

  CommitPendingBattleReadyState(TEXT("NotifyPlayerReadyForBattle"));
  TryAdvanceFromReadyToBattle(TEXT("NotifyPlayerReadyForBattle"));
}

void ATurnManager::BroadcastPrepareForBattlePrompt(
    const FS_BattlePayload &Battle, const TCHAR *LogContext) {
  const bool bHasAuthority = HasAuthority();
  const TCHAR *ResolvedLogContext =
      LogContext ? LogContext : TEXT("BroadcastPrepareForBattlePrompt");

  const bool bNeedsAttackerConfirmation =
      !PendingBattleReadyState.bAttackerReady &&
      PendingBattleReadyState.AttackerPlayerID != INDEX_NONE;
  const bool bNeedsDefenderConfirmation =
      !PendingBattleReadyState.bDefenderReady &&
      PendingBattleReadyState.DefenderPlayerID != INDEX_NONE;

  const bool bHasPayload = Battle.FromTerritoryID != 0 ||
                           Battle.TargetTerritoryID != 0;

  const TArray<ASkaldPlayerController *> ControllerSnapshot = GetControllers();
  auto HidePromptForController = [](ASkaldPlayerController *Controller) {
    if (!Controller) {
      return;
    }

    const ENetMode NetMode = Controller->GetNetMode();
    if (NetMode == NM_Standalone) {
      Controller->HidePrepareForBattlePromptLocal();
    } else {
      Controller->ClientHidePrepareForBattle();
    }
  };

  auto HideAllControllers = [&ControllerSnapshot, &HidePromptForController]() {
    for (ASkaldPlayerController *Controller : ControllerSnapshot) {
      HidePromptForController(Controller);
    }
  };

  if (!bHasPayload) {
    if (bNeedsAttackerConfirmation || bNeedsDefenderConfirmation) {
      UE_LOG(LogSkald, Warning,
             TEXT("%s: pending battle readiness exists but cached payload is empty."),
             LogContext);
    }

    HideAllControllers();
    return;
  }

  if (!bNeedsAttackerConfirmation && !bNeedsDefenderConfirmation) {
    HideAllControllers();
    return;
  }

  UWorld *World = GetWorld();
  ASkaldGameState *GameState =
      World ? World->GetGameState<ASkaldGameState>() : nullptr;
  AWorldMap *WorldMap = ResolveWorldMap();
  USkaldGameInstance *GameInstance = GetGameInstance<USkaldGameInstance>();

  auto ResolvePlayerName = [&](int32 PlayerId, const FString &CachedName,
                               const TCHAR *Context) -> FText {
    if (!CachedName.IsEmpty()) {
      return FText::FromString(CachedName);
    }

    if (GameState && PlayerId > 0) {
      if (ASkaldPlayerState *PlayerState = GameState->GetPlayerById(PlayerId)) {
        const FString Resolved =
            PlayerState->GetResolvedPlayerName(Context);
        if (!Resolved.IsEmpty()) {
          return FText::FromString(Resolved);
        }
      }
    }

    if (PlayerId > 0) {
      UE_LOG(LogSkald, Verbose,
             TEXT("%s: using fallback name for %s (PlayerID %d)"), LogContext,
             Context, PlayerId);
      return FText::Format(
          NSLOCTEXT("SkaldHUD", "Prepare_PlayerIDFallback", "Player #{0}"),
          FText::AsNumber(PlayerId));
    }

    UE_LOG(LogSkald, Warning,
           TEXT("%s: missing player name for %s"), LogContext, Context);
    return NSLOCTEXT("SkaldHUD", "Prepare_UnknownPlayer", "Unknown Player");
  };

  auto ResolveTerritoryName = [&](int32 TerritoryId, const FString &CachedName,
                                  const TCHAR *Context) -> FText {
    if (!CachedName.IsEmpty()) {
      return FText::FromString(CachedName);
    }

    if (WorldMap && TerritoryId != 0) {
      if (ATerritory *Territory = WorldMap->GetTerritoryById(TerritoryId)) {
        if (Territory && !Territory->TerritoryName.IsEmpty()) {
          return FText::FromString(Territory->TerritoryName);
        }
      }
    }

    if (TerritoryId != 0) {
      UE_LOG(LogSkald, Verbose,
             TEXT("%s: using fallback territory ID for %s (ID %d)"),
             LogContext, Context, TerritoryId);
      return FText::Format(NSLOCTEXT("SkaldHUD", "Prepare_TerritoryIDFallback",
                                     "Territory #{0}"),
                           FText::AsNumber(TerritoryId));
    }

    UE_LOG(LogSkald, Warning,
           TEXT("%s: missing territory data for %s"), LogContext, Context);
    return NSLOCTEXT("SkaldHUD", "Prepare_UnknownTerritory",
                     "Unknown Territory");
  };

  auto ResolveFactionEmblem =
      [&](const TSoftObjectPtr<UTexture2D> &Source, ESkaldFaction Faction,
          const TCHAR *Context) -> TSoftObjectPtr<UTexture2D> {
        if (Source.ToSoftObjectPath().IsValid()) {
          return Source;
        }

        if (Faction != ESkaldFaction::None && GameInstance) {
          TSoftObjectPtr<UTexture2D> Emblem =
              GameInstance->GetFactionEmblem(Faction);
          if (Emblem.ToSoftObjectPath().IsValid()) {
            return Emblem;
          }
        }

        if (Faction != ESkaldFaction::None) {
          UE_LOG(LogSkald, Verbose,
                 TEXT("%s: missing faction emblem for %s (%s)"), LogContext,
                 Context,
                 *StaticEnum<ESkaldFaction>()->GetNameStringByValue(
                     static_cast<int64>(Faction)));
        }

        return TSoftObjectPtr<UTexture2D>();
      };

  FPrepareForBattlePromptData PromptData;
  PromptData.Exits=Battle.Exits;
  PromptData.AttackerPlayerID = Battle.AttackerPlayerID;
  PromptData.DefenderPlayerID = Battle.DefenderPlayerID;
  PromptData.AttackingTerritoryID = Battle.FromTerritoryID;
  PromptData.DefendingTerritoryID = Battle.TargetTerritoryID;
  PromptData.AttackerFaction = Battle.AttackerFaction;
  PromptData.DefenderFaction = Battle.DefenderFaction;
  PromptData.AttackerDisplayName = ResolvePlayerName(
      Battle.AttackerPlayerID, Battle.AttackerDisplayName, TEXT("Attacker"));
  PromptData.DefenderDisplayName = ResolvePlayerName(
      Battle.DefenderPlayerID, Battle.DefenderDisplayName, TEXT("Defender"));
  PromptData.AttackingTerritoryName = ResolveTerritoryName(
      Battle.FromTerritoryID, Battle.AttackerTerritoryName,
      TEXT("AttackingTerritory"));
  PromptData.DefendingTerritoryName = ResolveTerritoryName(
      Battle.TargetTerritoryID, Battle.DefenderTerritoryName,
      TEXT("DefendingTerritory"));
  PromptData.AttackerCommittedArmy =
      FMath::Max(0, Battle.ArmyCountSent);

  int32 ResolvedDefenderArmyCount = Battle.DefenderArmyCount;
  if (ResolvedDefenderArmyCount <= 0 && WorldMap) {
    if (ATerritory *DefendingTerritory =
            WorldMap->GetTerritoryById(Battle.TargetTerritoryID)) {
      ResolvedDefenderArmyCount = DefendingTerritory->ArmyUnits;
    }
  }
  PromptData.DefenderArmyCount = FMath::Max(0, ResolvedDefenderArmyCount);
  PromptData.AttackerFactionEmblem =
      ResolveFactionEmblem(Battle.AttackerFactionEmblem, Battle.AttackerFaction,
                           TEXT("Attacker"));
  PromptData.DefenderFactionEmblem =
      ResolveFactionEmblem(Battle.DefenderFactionEmblem, Battle.DefenderFaction,
                           TEXT("Defender"));

  bool bAttackerMatched = !bNeedsAttackerConfirmation;
  bool bDefenderMatched = !bNeedsDefenderConfirmation;

  const FString ExpectedAttackerName = PromptData.AttackerDisplayName.ToString();
  const FString ExpectedDefenderName = PromptData.DefenderDisplayName.ToString();

  auto ResolveParticipantStateByContext = [&](bool bIsAttacker) {
    const int32 PlayerId = bIsAttacker
                               ? PendingBattleReadyState.AttackerPlayerID
                               : PendingBattleReadyState.DefenderPlayerID;

    if (PlayerId != INDEX_NONE && GameState) {
      if (auto *Stable = GameState->GetPlayerByStableId(PlayerId)) return Stable;
      if (ASkaldPlayerState *Resolved = GameState->GetPlayerById(PlayerId)) {
        return Resolved;
      }
    }

    if (WorldMap) {
      const int32 TerritoryId =
          bIsAttacker ? Battle.FromTerritoryID : Battle.TargetTerritoryID;
      if (ATerritory *Territory = WorldMap->GetTerritoryById(TerritoryId)) {
        if (ASkaldPlayerState *Owner = Territory->OwningPlayer) {
          return Owner;
        }
      }
    }

    return static_cast<ASkaldPlayerState *>(nullptr);
  };

  ASkaldPlayerState *ExpectedAttacker = ResolveParticipantStateByContext(true);
  ASkaldPlayerState *ExpectedDefender = ResolveParticipantStateByContext(false);

  auto MatchesParticipant = [&](ASkaldPlayerState *Candidate,
                                ASkaldPlayerState *Expected, int32 ExpectedId,
                                const FString &ExpectedName) {
    if (!Candidate) {
      return false;
    }

    if (Expected && Candidate == Expected) {
      return true;
    }

    if (ExpectedId != INDEX_NONE && Candidate->GetPlayerId() == ExpectedId) {
      return true;
    }

    if (ExpectedName.IsEmpty()) {
      return false;
    }

    FString CandidateName = Candidate->PlayerDisplayName;
    if (CandidateName.IsEmpty()) {
      CandidateName = Candidate->GetResolvedPlayerName(
          TEXT("BroadcastPrepareForBattlePrompt_Match"));
    }

    return !CandidateName.IsEmpty() &&
           CandidateName.Equals(ExpectedName, ESearchCase::IgnoreCase);
  };

  for (ASkaldPlayerController *Controller : ControllerSnapshot) {
    if (!Controller) {
      continue;
    }

    ASkaldPlayerState *PS = Controller->GetPlayerState<ASkaldPlayerState>();
    if (!PS) {
      UE_LOG(LogSkald, Verbose,
             TEXT("%s: controller %s has no PlayerState when evaluating prepare-for-battle prompt."),
             LogContext, *Controller->GetName());
    }

    const bool bMatchesAttackerId = MatchesParticipant(
        PS, ExpectedAttacker, PendingBattleReadyState.AttackerPlayerID,
        ExpectedAttackerName);
    const bool bMatchesDefenderId = MatchesParticipant(
        PS, ExpectedDefender, PendingBattleReadyState.DefenderPlayerID,
        ExpectedDefenderName);

    const bool bIsAttacker = bNeedsAttackerConfirmation && bMatchesAttackerId;
    const bool bIsDefender = bNeedsDefenderConfirmation && bMatchesDefenderId;

    if (bIsAttacker || bIsDefender) {
      const bool bParticipantIsAI = PS && PS->bIsAI;
      const TCHAR *RoleLabel = bIsAttacker ? TEXT("Attacker") : TEXT("Defender");

      if (bParticipantIsAI) {
        UE_LOG(LogSkaldReady, Log,
               TEXT("%s: skipping prepare prompt for AI-controlled %s (Controller=%s PlayerID=%d)."),
               LogContext, RoleLabel, *Controller->GetName(),
               PS ? PS->GetPlayerId() : INDEX_NONE);

        if (ASkaldAIController *AIController =
                Cast<ASkaldAIController>(Controller)) {
          AIController->HandlePrepareForBattlePromptDirect(PromptData);
        } else {
          UE_LOG(LogSkaldReady, Warning,
                 TEXT("%s: participant flagged as AI but controller %s is not ASkaldAIController."),
                 LogContext, *Controller->GetName());
        }
      } else {
        UE_LOG(LogSkaldReady, Log,
               TEXT("WidgetSpawned PC=%s Role=%s Battle=%d->%d"),
               *Controller->GetName(), RoleLabel,
               PendingBattlePreparation.FromTerritoryID,
               PendingBattlePreparation.TargetTerritoryID);

        const ENetMode NetMode = Controller->GetNetMode();
        if (NetMode == NM_Standalone) {
          Controller->ShowPrepareForBattlePromptLocal(PromptData);
        } else {
          Controller->ClientShowPrepareForBattle(PromptData);
        }
      }

      if (bIsAttacker) {
        bAttackerMatched = true;
      }
      if (bIsDefender) {
        bDefenderMatched = true;
      }
      continue;
    }

    HidePromptForController(Controller);

    if (bMatchesAttackerId && !bNeedsAttackerConfirmation) {
      UE_LOG(LogSkald, Log,
             TEXT("%s: cleared attacker prompt for controller %s (PlayerID %d) because confirmation is no longer required."),
             LogContext, *Controller->GetName(),
             PS ? PS->GetPlayerId() : INDEX_NONE);
    } else if (bMatchesDefenderId && !bNeedsDefenderConfirmation) {
      UE_LOG(LogSkald, Log,
             TEXT("%s: cleared defender prompt for controller %s (PlayerID %d) because confirmation is no longer required."),
             LogContext, *Controller->GetName(),
             PS ? PS->GetPlayerId() : INDEX_NONE);
    }
  }

  if (bNeedsAttackerConfirmation && !bAttackerMatched) {
    UE_LOG(LogSkald, Warning,
           TEXT("%s: pending attacker PlayerID %d has no registered controller."),
           LogContext, PendingBattleReadyState.AttackerPlayerID);
  }

  if (bNeedsDefenderConfirmation && !bDefenderMatched) {
    UE_LOG(LogSkald, Warning,
           TEXT("%s: pending defender PlayerID %d has no registered controller."),
           LogContext, PendingBattleReadyState.DefenderPlayerID);
  }
}

void ATurnManager::CommitPendingBattleReadyState(const TCHAR *Context) {
  if (!HasAuthority()) {
    UE_LOG(LogSkald, Warning,
           TEXT("%s: CommitPendingBattleReadyState called without authority."),
           Context ? Context : TEXT("CommitPendingBattleReadyState"));
    if (UWorld *World = GetWorld()) {
      PendingBattleReadyState.LastUpdatedTimeSeconds = World->GetTimeSeconds();
    } else {
      PendingBattleReadyState.LastUpdatedTimeSeconds = FPlatformTime::Seconds();
    }
    return;
  }

  UWorld *World = GetWorld();
  ASkaldGameState *GameState =
      World ? World->GetGameState<ASkaldGameState>() : nullptr;

  if (GameState) {
    GameState->SetPendingBattleReady(PendingBattleReadyState);
    PendingBattleReadyState = GameState->GetPendingBattleReady();
  } else if (World) {
    PendingBattleReadyState.LastUpdatedTimeSeconds = World->GetTimeSeconds();
  } else {
    PendingBattleReadyState.LastUpdatedTimeSeconds = FPlatformTime::Seconds();
  }

  UE_LOG(LogSkald, Verbose,
         TEXT("%s: committed ready state (Attacker=%d Ready=%s AI=%s, Defender=%d Ready=%s AI=%s, t=%.3f)"),
         Context ? Context : TEXT("CommitPendingBattleReadyState"),
         PendingBattleReadyState.AttackerPlayerID,
         PendingBattleReadyState.bAttackerReady ? TEXT("true") : TEXT("false"),
         PendingBattleReadyState.bAttackerIsAI ? TEXT("true") : TEXT("false"),
         PendingBattleReadyState.DefenderPlayerID,
         PendingBattleReadyState.bDefenderReady ? TEXT("true") : TEXT("false"),
         PendingBattleReadyState.bDefenderIsAI ? TEXT("true") : TEXT("false"),
         PendingBattleReadyState.LastUpdatedTimeSeconds);

  MulticastOnReadyStateChanged(PendingBattleReadyState, PendingBattlePreparation);
}

bool ATurnManager::TryAdvanceFromReadyToBattle(const TCHAR *Context) {
  const bool bHasPendingBattle =
      PendingBattlePreparation.FromTerritoryID != 0 ||
      PendingBattlePreparation.TargetTerritoryID != 0;
  if (!bHasPendingBattle) {
    return false;
  }

  UWorld *World = GetWorld();
  ASkaldGameState *GameState =
      World ? World->GetGameState<ASkaldGameState>() : nullptr;

  bool bReadyToLaunch = false;
  if (GameState) {
    PendingBattleReadyState = GameState->GetPendingBattleReady();
    bReadyToLaunch = GameState->AreAllRequiredPartiesReady();
  } else {
    const bool bAttackerReady = PendingBattleReadyState.bAttackerReady ||
                                PendingBattleReadyState.AttackerPlayerID == INDEX_NONE;
    const bool bDefenderReady = PendingBattleReadyState.bDefenderReady ||
                                PendingBattleReadyState.DefenderPlayerID == INDEX_NONE;
    bReadyToLaunch = bAttackerReady && bDefenderReady;
  }

  if (!bReadyToLaunch) {
    return false;
  }

  for (ASkaldPlayerController *Controller : GetControllers()) {
    if (!Controller) {
      continue;
    }

    const ENetMode NetMode = Controller->GetNetMode();
    if (NetMode == NM_Standalone) {
      Controller->HidePrepareForBattlePromptLocal();
    } else {
      Controller->ClientHidePrepareForBattle();
    }
  }

  FS_BattlePayload BattleToLaunch = PendingBattlePreparation;
  PendingBattlePreparation = FS_BattlePayload();
  PendingBattleReadyState = FSkaldBattleReadyState();
  CommitPendingBattleReadyState(TEXT("TryAdvanceFromReadyToBattle_Clear"));

  UE_LOG(LogSkaldReady, Log,
         TEXT("AllReady=true -> StartBattleStream Battle=%d->%d (Context=%s)"),
         BattleToLaunch.FromTerritoryID, BattleToLaunch.TargetTerritoryID,
         Context ? Context : TEXT("TryAdvanceFromReadyToBattle"));

  TriggerGridBattle(BattleToLaunch);
  return true;
}

void ATurnManager::RetryPendingBattleStream() {
  if (UWorld *World = GetWorld()) {
    World->GetTimerManager().ClearTimer(PendingBattleStreamRetryHandle);
  }

  const FS_BattlePayload PendingPayload = DeferredPendingBattle;

  if (PendingPayload.FromTerritoryID <= 0 ||
      PendingPayload.TargetTerritoryID <= 0) {
    return;
  }

  TriggerGridBattle(PendingPayload);
}

void ATurnManager::MulticastStreamBattleLevel_Implementation(
    const FSoftObjectPath &BattleLevelPath, const FSkaldTravelState &TravelState,
    const FS_BattlePayload &BattlePayload) {
  if (HasAuthority()) {
    return;
  }

  USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();
  if (!GI) {
    return;
  }

  GI->SetTravelState(TravelState);
  GI->PendingBattle = BattlePayload;
  GI->SetTravelPending(true);

  if (USkaldBattleLevelManager *BattleLevelManager =
          GI->GetBattleLevelManager()) {
    if (UWorld *World = GetWorld()) {
      TSoftObjectPtr<UWorld> LevelToStream;
      if (BattleLevelPath.IsValid()) {
        LevelToStream = TSoftObjectPtr<UWorld>(BattleLevelPath);
      }

      const bool bRequested = BattleLevelManager->RequestBattleLevel(
          World, LevelToStream, BattlePayload);
      if (!bRequested) {
        GI->SetTravelPending(true);
        UE_LOG(LogSkald, Warning,
               TEXT("MulticastStreamBattleLevel failed to stream %s on client"),
               *BattleLevelPath.ToString());
      }
    }
  }
}

void ATurnManager::MulticastOnReadyStateChanged_Implementation(
    const FSkaldBattleReadyState &ReadyState,
    const FS_BattlePayload &BattlePayload) {
  PendingBattleReadyState = ReadyState;
  PendingBattlePreparation = BattlePayload;

  UE_LOG(LogSkald, Verbose,
         TEXT("MulticastOnReadyStateChanged: Attacker=%d Ready=%s AI=%s, Defender=%d Ready=%s AI=%s, t=%.3f"),
         ReadyState.AttackerPlayerID,
         ReadyState.bAttackerReady ? TEXT("true") : TEXT("false"),
         ReadyState.bAttackerIsAI ? TEXT("true") : TEXT("false"),
         ReadyState.DefenderPlayerID,
         ReadyState.bDefenderReady ? TEXT("true") : TEXT("false"),
         ReadyState.bDefenderIsAI ? TEXT("true") : TEXT("false"),
         ReadyState.LastUpdatedTimeSeconds);

  BroadcastPrepareForBattlePrompt(BattlePayload,
                                  TEXT("MulticastOnReadyStateChanged"));
}

void ATurnManager::MulticastSetBattleMapActive_Implementation(bool bInBattleMap) {
  if (HasAuthority()) {
    return;
  }

  if (USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>()) {
    if (!bInBattleMap) {
      if (USkaldBattleLevelManager *BattleLevelManager =
              GI->GetBattleLevelManager()) {
        BattleLevelManager->ReleaseBattleLevel();
      }
    }
    GI->SetBattleMapActive(bInBattleMap);
  }
}

void ATurnManager::ResolveGridBattleResult_Implementation() {
  if (!HasAuthority() || IsMatchComplete() || bApplyingBattleResolution) {
    return;
  }
  USkaldGameInstance *GI = GetGameInstance<USkaldGameInstance>();
  if (!GI) {
    return;
  }

  UWorld *World = GetWorld();
  if (!World || World->bIsTearingDown) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ResolveGridBattleResult: World unavailable or tearing down; deferring resolution."));
    GI->SetTravelPending(true);
    return;
  }

  // A callback without a concluded battle must never unload a tactical level.
  if (!CapturePendingBattleResolution(GI)) {
    return;
  }
  TGuardValue<bool> Applying(bApplyingBattleResolution, true);
  const FString Token = BattleTravelSessionToken.IsEmpty()
      ? GI->GetTravelSessionToken() : BattleTravelSessionToken;
  const bool bFirstRelease = BattleResolutionWaitStarted < 0.0 || BattleResolutionRetryToken != Token;
  if (bFirstRelease) {
    BattleResolutionRetryToken = Token;
    BattleResolutionWaitStarted = World->GetTimeSeconds();
    bBattleResolutionTimeoutLogged = false;
  }

  // Start unloading before clearing the battle-map flag. Otherwise local
  // controllers can observe a still-visible, fully-ready streamed battle level
  // and immediately promote the flag back to active while the conclusion is
  // trying to return to the overworld.
  if (USkaldBattleLevelManager *BattleLevelManager =
          GI->GetBattleLevelManager()) {
    BattleLevelManager->ReleaseBattleLevel();
  }
  GI->SetBattleMapActive(false);
  // The RPC is reliable. Retrying local snapshot restoration every 250 ms
  // must not repeatedly tear down the guest's streamed map.
  if (bFirstRelease) {
    MulticastSetBattleMapActive(false);
    UE_LOG(LogSkald, Display, TEXT("[CampaignReturn] Release Token=%s"), *Token);
  }

  // Always mirror the pending payload locally for reference.
  PendingBattle = GI->PendingBattle;

  auto HasActiveBattleLevel = [&]() {
    const USkaldBattleLevelManager *BattleLevelManager =
        GI ? GI->GetBattleLevelManager() : nullptr;
    return BattleLevelManager && BattleLevelManager->IsBattleLevelActive();
  };

  auto ClearTravelPendingIfBattleLevelReleased = [&]() {
    if (!HasActiveBattleLevel()) {
      GI->SetTravelPending(false);
    }
  };

  ASkaldGameMode *GameMode = World->GetAuthGameMode<ASkaldGameMode>();

  auto QueueRetry = [&](const TCHAR *Reason) {
    GI->SetTravelPending(true);

    UWorld *RetryWorld = GetWorld();
    if (!RetryWorld || RetryWorld->bIsTearingDown) {
      UE_LOG(LogSkald, Verbose,
             TEXT("ResolveGridBattleResult: World unavailable; awaiting streaming completion before retry."));
      return;
    }

    const double Elapsed = RetryWorld->GetTimeSeconds() - BattleResolutionWaitStarted;
    if (Elapsed >= 15.0) {
      if (!bBattleResolutionTimeoutLogged) {
        bBattleResolutionTimeoutLogged = true;
        UE_LOG(LogSkald, Error,
               TEXT("Battle restore stalled: token=%s elapsed=%.1fs expected=overworld reason=%s recovery=retain result and freeze turn"),
               *Token, Elapsed, Reason);
      }
      return;
    }

    FTimerManager &TimerManager = RetryWorld->GetTimerManager();
    if (!TimerManager.IsTimerActive(PendingBattleResolutionRetryHandle)) {
      FTimerDelegate RetryDelegate = FTimerDelegate::CreateWeakLambda(this, [this, Token]() {
        // The one-shot may still be considered active while its callback is
        // executing. Release its handle so a second deferred restoration can
        // schedule another retry instead of stalling after the first one.
        PendingBattleResolutionRetryHandle.Invalidate();
        const USkaldGameInstance *Game = GetGameInstance<USkaldGameInstance>();
        if (!Game) {
          return;
        }
        const FString CurrentToken = BattleTravelSessionToken.IsEmpty()
            ? Game->GetTravelSessionToken() : BattleTravelSessionToken;
        if (CurrentToken == Token && Game->bPendingBattleResolution &&
            Game->PendingBattleResolution.bValid) {
          ResolveGridBattleResult();
        }
      });
      TimerManager.SetTimer(PendingBattleResolutionRetryHandle, RetryDelegate, 0.25f, false);
    }
  };

  if (GameMode && GameMode->IsA(ASkald_BattleGameMode::StaticClass())) {
    // Still inside a standalone battle game mode; wait until the persistent
    // overworld is available before applying the pending resolution.
    QueueRetry(TEXT("Standalone tactical world still active"));
    return;
  }

  if (!GI->bPendingBattleResolution || !GI->PendingBattleResolution.bValid) {
    ClearTravelPendingIfBattleLevelReleased();
    return;
  }
  if (GameMode && !GameMode->IsWorldInitialized()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ResolveGridBattleResult: World not yet initialised; retrying after snapshot restoration."));

    QueueRetry(TEXT("World initialization incomplete"));
    return;
  }

  auto DeferResolution = [&](const TCHAR *Reason) {
    UE_LOG(LogSkald, Verbose,
           TEXT("ResolveGridBattleResult: %s; retrying."), Reason);
    QueueRetry(Reason);
  };

  AWorldMap *WorldMap = ResolveWorldMap();

  if (!WorldMap) {
    DeferResolution(TEXT("World map unavailable"));
    return;
  }

  if (WorldMap->Territories.Num() == 0) {
    DeferResolution(TEXT("World map territories not yet generated"));
    return;
  }

  FS_BattlePayload Battle = GI->PendingBattle;
  int32 FromTerritoryID = Battle.FromTerritoryID;
  int32 TargetTerritoryID = Battle.TargetTerritoryID;

  auto ResolveFromSnapshots = [](const TArray<FS_Territory> &Snapshots,
                                 TFunctionRef<bool(const FS_Territory &)> Predicate)
      -> int32 {
    for (const FS_Territory &Snapshot : Snapshots) {
      if (Predicate(Snapshot)) {
        return Snapshot.TerritoryID;
      }
    }
    return 0;
  };

  auto TryResolveMissingIds = [&](FS_BattlePayload &Payload) {
    if (!GI) {
      return;
    }

    const FSkaldTravelState &TravelState = GI->GetTravelState();
    if (FromTerritoryID <= 0 && TravelState.AttackerTerritory > 0) {
      FromTerritoryID = TravelState.AttackerTerritory;
    }
    if (TargetTerritoryID <= 0 && TravelState.DefenderTerritory > 0) {
      TargetTerritoryID = TravelState.DefenderTerritory;
    }

    auto ResolveUsingSnapshots = [&](const TArray<FS_Territory> &Snapshots,
                                     const TCHAR *SourceLabel) {
      if (Snapshots.Num() == 0) {
        UE_LOG(LogSkald, Verbose,
               TEXT("ResolveGridBattleResult: %s snapshot empty"), SourceLabel);
        return;
      }

      if (TargetTerritoryID <= 0 && !Payload.DefenderTerritoryName.IsEmpty()) {
        const FString TargetName = Payload.DefenderTerritoryName;
        const int32 ResolvedTarget = ResolveFromSnapshots(
            Snapshots, [&TargetName](const FS_Territory &Territory) {
              return Territory.TerritoryName.Equals(TargetName,
                                                    ESearchCase::IgnoreCase);
            });
        if (ResolvedTarget > 0) {
          TargetTerritoryID = ResolvedTarget;
          UE_LOG(LogSkald, Log,
                 TEXT("ResolveGridBattleResult: Resolved defender '%s' -> %d using %s"),
                 *TargetName, TargetTerritoryID, SourceLabel);
        }
      }

      if (FromTerritoryID <= 0 && Payload.AttackerPlayerID > 0) {
        const int32 Candidate = ResolveFromSnapshots(
            Snapshots, [&](const FS_Territory &Territory) {
              if (Territory.OwnerPlayerID != Payload.AttackerPlayerID) {
                return false;
              }
              if (TargetTerritoryID > 0) {
                return Territory.AdjacentIDs.Contains(TargetTerritoryID);
              }
              return true;
            });
        if (Candidate > 0) {
          FromTerritoryID = Candidate;
          UE_LOG(LogSkald, Log,
                 TEXT("ResolveGridBattleResult: Resolved attacker territory for PlayerID=%d -> %d using %s"),
                 Payload.AttackerPlayerID, FromTerritoryID, SourceLabel);
        }
      }
    };

    ResolveUsingSnapshots(TravelState.CachedTerritories, TEXT("TravelState"));
    if (FromTerritoryID <= 0 || TargetTerritoryID <= 0) {
      ResolveUsingSnapshots(GI->CachedWorldMapTerritories,
                            TEXT("CachedWorldMap"));
    }
    if (FromTerritoryID <= 0 || TargetTerritoryID <= 0) {
      ResolveUsingSnapshots(GI->GetPendingTravelSnapshot(),
                            TEXT("PendingSnapshot"));
    }
  };

  if (FromTerritoryID <= 0 || TargetTerritoryID <= 0) {
    TryResolveMissingIds(Battle);
    UE_LOG(LogSkald, Verbose,
           TEXT("ResolveGridBattleResult: After TryResolveMissingIds -> From=%d Target=%d"),
           FromTerritoryID, TargetTerritoryID);
  }

  if ((FromTerritoryID <= 0 || TargetTerritoryID <= 0) &&
      (PendingBattle.FromTerritoryID > 0 || PendingBattle.TargetTerritoryID > 0)) {
    if (FromTerritoryID <= 0 && PendingBattle.FromTerritoryID > 0) {
      FromTerritoryID = PendingBattle.FromTerritoryID;
    }
    if (TargetTerritoryID <= 0 && PendingBattle.TargetTerritoryID > 0) {
      TargetTerritoryID = PendingBattle.TargetTerritoryID;
    }
  }

  if (FromTerritoryID <= 0 || TargetTerritoryID <= 0) {
    UE_LOG(LogSkald, Error,
           TEXT("ResolveGridBattleResult: Unable to resolve territory ids (From=%d Target=%d)."),
           FromTerritoryID, TargetTerritoryID);
    UE_LOG(LogSkald, Error,
           TEXT(
               "ResolveGridBattleResult: TravelStateValid=%d CachedTravel=%d PendingSnapshot=%d PendingBattle From=%d Target=%d"),
           GI && GI->GetTravelState().bValid ? 1 : 0,
           GI ? GI->GetTravelState().CachedTerritories.Num() : 0,
           GI ? GI->GetPendingTravelSnapshot().Num() : 0,
           PendingBattle.FromTerritoryID, PendingBattle.TargetTerritoryID);
    QueueRetry(TEXT("Territory identifiers could not be resolved"));
    return;
  }

  if (Battle.FromTerritoryID != FromTerritoryID ||
      Battle.TargetTerritoryID != TargetTerritoryID) {
    UE_LOG(LogSkald, Warning,
           TEXT("ResolveGridBattleResult: Reconstructed territory ids From=%d Target=%d (Original From=%d Target=%d)."),
           FromTerritoryID, TargetTerritoryID, Battle.FromTerritoryID,
           Battle.TargetTerritoryID);
    Battle.FromTerritoryID = FromTerritoryID;
    Battle.TargetTerritoryID = TargetTerritoryID;
    GI->PendingBattle = Battle;
    PendingBattle = Battle;
  }

  ATerritory *Source = WorldMap->GetTerritoryById(FromTerritoryID);
  ATerritory *Target = WorldMap->GetTerritoryById(TargetTerritoryID);
  if (!Source || !Target) {
    DeferResolution(TEXT("Battle territories pending restoration"));
    return;
  }

  auto ResolvePlayerById = [&](int32 PlayerId) -> ASkaldPlayerState * {
    if (PlayerId <= 0) {
      return nullptr;
    }
    if (ASkaldGameState *GS = World->GetGameState<ASkaldGameState>()) {
      if (auto *Stable = GS->GetPlayerByStableId(PlayerId)) return Stable;
      return GS->GetPlayerById(PlayerId);
    }
    return nullptr;
  };

  ASkaldPlayerState *AttackerPS = ResolvePlayerById(Battle.AttackerPlayerID);
  ASkaldPlayerState *DefenderPS = ResolvePlayerById(Battle.DefenderPlayerID);

  // Tactical setup can temporarily assign the volunteer commander's faction.
  if (Battle.CampaignFaction != ESkaldFaction::None) {
    auto *Proxy = Battle.bRevolt ? AttackerPS : DefenderPS;
    if (Proxy) {
      Proxy->Faction = Battle.CampaignFaction;
      Proxy->ForceNetUpdate();
    }
  }
  const bool bSourceOwnedByAttacker =
      (Source && AttackerPS && Source->OwningPlayer == AttackerPS);
  const bool bTargetOwnedByDefender =
      (Target && DefenderPS && Target->OwningPlayer == DefenderPS);
  const bool bSourceOwnedByDefender =
      (Source && DefenderPS && Source->OwningPlayer == DefenderPS);
  const bool bTargetOwnedByAttacker =
      (Target && AttackerPS && Target->OwningPlayer == AttackerPS);

  if (!Battle.bOceanLanding && !bSourceOwnedByAttacker && bTargetOwnedByAttacker &&
      bSourceOwnedByDefender && !bTargetOwnedByDefender) {
    UE_LOG(LogSkald, Warning,
           TEXT("ResolveGridBattleResult detected inverted territories; swapping Source/Target (From=%d Target=%d)."),
           FromTerritoryID, TargetTerritoryID);

    Swap(Source, Target);
    Swap(FromTerritoryID, TargetTerritoryID);
    Battle.FromTerritoryID = FromTerritoryID;
    Battle.TargetTerritoryID = TargetTerritoryID;
    PendingBattle = Battle;
    if (GI) {
      GI->PendingBattle = Battle;
    }
  }

  World->GetTimerManager().ClearTimer(PendingBattleResolutionRetryHandle);

  FGridBattleResolution Resolution = GI->PendingBattleResolution;

  const int32 InitialSourceArmy = Source->ArmyUnits;
  const int32 InitialTargetArmy = Target->ArmyUnits;

  const int32 AttackerBudget =
      Battle.ArmyCountSent > 0 ? Battle.ArmyCountSent : InitialSourceArmy;
  int32 AttackerCommitted = Resolution.AttackerCommittedArmyCost;
  if (AttackerCommitted <= 0) {
    AttackerCommitted = AttackerBudget;
  }
  AttackerCommitted = (Battle.bRevolt || Battle.bOceanLanding) ? AttackerBudget :
      FMath::Clamp(AttackerCommitted, 0, FMath::Min(AttackerBudget, Source->bAtlasRules ? Source->MobilePoints() : InitialSourceArmy));

  const int32 DefenderBudget =
      Battle.DefenderArmyCount > 0 ? Battle.DefenderArmyCount : InitialTargetArmy;
  int32 DefenderCommitted = Resolution.DefenderCommittedArmyCost;
  if (DefenderCommitted <= 0) {
    DefenderCommitted = DefenderBudget;
  }
  DefenderCommitted = FMath::Clamp(DefenderCommitted, 0, FMath::Min(DefenderBudget, InitialTargetArmy));
  const int32 DefenderUnspent = FMath::Max(0, DefenderBudget - DefenderCommitted);

  const auto& Exited = Resolution.Withdrawals;
  ATerritory* Refuge = Exited.Defence ? WorldMap->GetTerritoryById(Battle.Refuge.Site) : nullptr;
  // Validate every destination before changing the first army or cargo entry.
  if (Exited.Defence && (!Refuge || !DefenderPS || Refuge->OwningPlayer!=DefenderPS ||
      Refuge==Target || Exited.Defence>Battle.Refuge.Capacity ||
      Refuge->ArmyUnits>MAX_int32-Exited.Defence)) {
    DeferResolution(TEXT("Waiting for withdrawal destination"));
    return;
  }
  if (Exited.Attack && (!AttackerPS || Battle.bRevolt ||
      (!Battle.bOceanLanding && Source->OwningPlayer!=AttackerPS) ||
      (Battle.bOceanLanding && !SkaldSea::CanReturn(AttackerPS->Campaign.Fleet.Cargo.Read(),Exited.Attack)))) {
    DeferResolution(TEXT("Waiting for returning army"));
    return;
  }
  if ((Exited.Attack || Exited.Defence) &&
      (SkaldExit::Losses(AttackerCommitted,Resolution.AttackerSurvivorArmyCost,Exited.Attack)<0 ||
       SkaldExit::Losses(DefenderCommitted,Resolution.DefenderSurvivorArmyCost,Exited.Defence)<0 ||
       (Exited.AttackKit & Exited.DefenceKit))) {
    DeferResolution(TEXT("Inconsistent withdrawal totals"));
    return;
  }
  FString Settlement;
  if (!Battle.bRevolt && !Battle.bOceanLanding) Source->ArmyUnits = FMath::Max(0, InitialSourceArmy - AttackerCommitted + Exited.Attack);
  // The current grid ends in occupation, a hold or mutual loss. The victor
  // occupies Target and collects all drops. Never grant an item twice.
  if (Battle.bOceanLanding && AttackerPS) {
    // The origin can change owner en route. Never draw equipment or troops
    // from it a second time when reconciling an ocean assault.
    if (Exited.Attack) {
      auto& Fleet=AttackerPS->Campaign.Fleet;
      auto Remainder=Fleet.Cargo.Read();
      const auto Kept=SkaldSea::ReturnCargo(Remainder,Exited.Attack);
      auto Stock=Target->Equipment.Read();
      for (int I=0; I<SkaldWorks::FixedTrebuchet; ++I)
        Stock.Qty[I]+=FMath::Min(Remainder.Qty[I],MAX_int32-Stock.Qty[I]);
      Target->Equipment.Write(Stock);
      Target->Relics.Held |= Fleet.Cargo.Artifacts;
      Fleet.Cargo.Write(Kept);
      Fleet.Cargo.Artifacts=Exited.AttackKit;
      Fleet.Points=Exited.Attack;
      Swap(Fleet.From,Fleet.To);
      Fleet.Die=0;
      AttackerPS->ForceNetUpdate();
    } else SkaldSea::Unload(AttackerPS, Target);
  } else if (!Battle.bRevolt && Source != Target && AttackerCommitted > 0) {
    const int32 Expedition = SkaldKit::Recover(Source->Relics.Held, Battle.AttackingArtifacts & ~GI->ArtifactsLeftAtOrigin);
    Source->Relics.Held &= ~Expedition;
    Target->Relics.Held |= Expedition;
    Source->ForceNetUpdate();
    Target->ForceNetUpdate();
  }
  Target->Relics.Held &= ~(Exited.AttackKit | Exited.DefenceKit);
  if (Exited.Attack) {
    if (!Battle.bOceanLanding) Source->Relics.Held |= Exited.AttackKit;
    Settlement += FString::Printf(TEXT("\nAttackers   /   %d pts %s %s"),Exited.Attack,
      Battle.bOceanLanding ? TEXT("sailing back to") : TEXT("returned to"),*Source->TerritoryName);
  }
  if (Refuge) {
    Refuge->ArmyUnits+=Exited.Defence;
    Refuge->Relics.Held|=Exited.DefenceKit;
    Refuge->RefreshAppearance();
    Refuge->ForceNetUpdate();
    Settlement+=FString::Printf(TEXT("\nDefenders   /   %d pts healed at %s"),Exited.Defence,*Refuge->TerritoryName);
  }
  const bool MutualLoss = Resolution.AttackerSurvivorArmyCost <= 0 && Resolution.DefenderSurvivorArmyCost <= 0;
  if (Battle.bRevolt) {
    const auto Result = SkaldRevolt::Resolve(Resolution.AttackerSurvivorArmyCost, Resolution.DefenderSurvivorArmyCost);
    if (!Result.Neutral) {
      Target->Unrest = FSkaldUnrest{};
      Target->Unrest.bCleared = true;
      Target->ArmyUnits = Result.Remaining;
    } else {
      Target->BecomeNeutral(Result.Remaining, Battle.AttackerFaction);
    }
  } else if (MutualLoss && AttackerPS && AttackerPS->Campaign.Version == 1) {
    ESkaldFaction NeutralSide = Battle.bNeutralDefence ? Battle.DefenderFaction : ESkaldFaction::None;
    // A mutual wipe has no surviving faction. Reserve an unused side for growth.
    for (int32 Index = 1; NeutralSide == ESkaldFaction::None && Index <= int32(ESkaldFaction::Ravpack); ++Index) {
      const auto Pick = ESkaldFaction(Index);
      if (Pick != Battle.AttackerFaction && Pick != Battle.DefenderFaction) NeutralSide = Pick;
    }
    Target->BecomeNeutral(0, NeutralSide);
  } else if (Resolution.AttackerSurvivorArmyCost > 0 &&
      Resolution.DefenderSurvivorArmyCost <= 0) {
    ASkaldPlayerState *Occupier = Source->OwningPlayer;
    if (Battle.bOceanLanding) Occupier = AttackerPS;
    Target->RecordConquest(Occupier);
    Target->OwningPlayer = Occupier;
    Target->ArmyUnits = Resolution.AttackerSurvivorArmyCost;
  } else {
    int32 DefenderResult = FMath::Max(0, Resolution.DefenderSurvivorArmyCost);
    Target->ArmyUnits = DefenderResult + DefenderUnspent;
  }

  // Ordinary combat has no machine damage or ladder evacuation yet. The committed
  // set remains at the siege site, including on a hold or a mutual wipe.
  if (Battle.IsCapitalAttack && !Battle.bRevolt && Battle.AssaultLadderToken != INDEX_NONE) {
    auto OriginStock = Source->Equipment.Read();
    auto FinalStock = Target->Equipment.Read();
    if (SkaldWorks::LandLadders(OriginStock, FinalStock, Battle.AssaultLadderToken)) {
      Source->Equipment.Write(OriginStock);
      Target->Equipment.Write(FinalStock);
    } else {
      UE_LOG(LogSkald, Error, TEXT("Missing ladder reservation for assault from %d"), Source->TerritoryID);
    }
  }
  // The point ledger above remains authoritative. A report never awards
  // points. Existing survivors at the source become the occupation force.
  // A deed from a carrier kill requires that specific fighter to retain
  // the item after the authoritative custody and retreat settlement.
  for (auto& Row : Resolution.CompanyReport) {
    Row.Site=Row.bWithdrew ? Source->TerritoryID : Target->TerritoryID;
    Row.Kit &= Row.bWithdrew ? Exited.AttackKit : Target->Relics.Held;
    Row.bAtSea=Row.bWithdrew && Battle.bOceanLanding;
    if (!(Row.Kit & Row.VictimKit)) Row.Deeds &= ~SkaldLegend::RelicHunter;
  }
  for (auto& Row : Resolution.DefenceReport) {
    Row.Site=Row.bWithdrew && Refuge ? Refuge->TerritoryID : Target->TerritoryID;
    Row.Kit &= Row.bWithdrew ? Exited.DefenceKit : Target->Relics.Held;
    if (!(Row.Kit & Row.VictimKit)) Row.Deeds &= ~SkaldLegend::RelicHunter;
  }
  if (AttackerPS && AttackerPS->Campaign.Version==1 && !Battle.bRevolt &&
      !Resolution.CompanyReport.IsEmpty()) {
    auto& Book=AttackerPS->Campaign;
    Book.CommitMarch(Battle.Marching,Source->TerritoryID,Target->TerritoryID,false);
    Book.LastBattle=Resolution.CompanyReport;
    Book.RecoveryId=FGuid::NewGuid();
    Book.bPhysicians=false;
    FGuid Candidate;
    int32 BestGain=0;
    int32 Living=0;
    for (auto& Row : Book.LastBattle) {
      if (Row.bWithdrew && Battle.IsCapitalAttack && Target->OwningPlayer!=AttackerPS)
        Row.bStationed=Row.bHold=true;
      if (Row.HP<=0) continue;
      Living+=Row.Cost;
      if (SkaldMarch::Eligible(Row.HP,Row.Maximum,Row.bHurt)) {
        Row.FirstRoll=FMath::RandRange(1,10);
        // AI compares the exact capped mean recovery to the revealed roll.
        int32 Gain=0;
        for (int32 Face=1; Face<=10; ++Face)
          Gain+=SkaldMarch::Recover(Row.HP,Row.Maximum,Face)-
                SkaldMarch::Recover(Row.HP,Row.Maximum,Row.FirstRoll);
        if (Gain>BestGain) { BestGain=Gain; Candidate=Row.Identity; }
        Book.bPhysicians=Book.Fate()==16;
      }
      if (!Row.bAtSea && (Row.bWithdrew || Target->OwningPlayer==AttackerPS)) Book.Warband.Add(Row);
    }
    ensureMsgf(Living==Resolution.AttackerSurvivorArmyCost+Exited.Attack,TEXT("Attacking company and grid survivors disagree"));
    if (!Book.bPhysicians || AttackerPS->bIsAI) {
      if (Book.bPhysicians && Candidate.IsValid()) Book.CompleteRecovery(Candidate,FMath::RandRange(1,10));
      else Book.CompleteRecovery(FGuid(),0);
    }
    UE_LOG(LogSkald,Display,TEXT("[Warband] Player=%d Site=%d Sent=%d Surviving=%d Physicians=%d"),
        AttackerPS->GetStablePlayerId(),Target->TerritoryID,AttackerCommitted,Living,Book.bPhysicians);
    AttackerPS->ForceNetUpdate();
  }
  Resolution.AttackerCommittedArmyCost = AttackerCommitted;
  Resolution.DefenderCommittedArmyCost = DefenderCommitted;
  Resolution.SourceArmyRemaining = Source->ArmyUnits;
  Resolution.TargetArmyRemaining = Target->ArmyUnits;
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
  if (Battle.bRevolt || Battle.bNeutralDefence) {
    UE_LOG(LogSkaldReady, Display,
        TEXT("[CampaignResolution] Site=%d Before=%d Sent=%d AttackLeft=%d DefenceLeft=%d Owner=%d Army=%d"),
        Target->TerritoryID, InitialSourceArmy, AttackerCommitted, Resolution.AttackerSurvivorArmyCost,
        Resolution.DefenderSurvivorArmyCost, Target->OwningPlayer ? Target->OwningPlayer->GetStablePlayerId() : 0,
        Target->ArmyUnits);
  }
#endif

  Resolution.AttackerCasualties =
      FMath::Max(0, AttackerCommitted - Resolution.AttackerSurvivorArmyCost - Exited.Attack);
  Resolution.DefenderCasualties =
      FMath::Max(0, DefenderCommitted - Resolution.DefenderSurvivorArmyCost - Exited.Defence);

  Source->RefreshAppearance();
  Target->RefreshAppearance();
  Source->ForceNetUpdate();
  Target->ForceNetUpdate();

  bool bUpdatedSnapshot = false;
  if (GI) {
    bUpdatedSnapshot = GI->CacheWorldMapSnapshot(GetWorld());
    if (!bUpdatedSnapshot && GI->CachedWorldMapTerritories.Num() > 0) {
      bUpdatedSnapshot = true;
    }
  }

  if (bUpdatedSnapshot && GI) {
    FSkaldTravelState UpdatedTravelState = GI->GetTravelState();
    if (UpdatedTravelState.bValid) {
      UpdatedTravelState.CachedTerritories = GI->CachedWorldMapTerritories;
      GI->SetTravelState(UpdatedTravelState);
    }
  }

  if (GI) {
    GI->ClearPendingTravelSnapshot();
  }

  GI->PendingBattle = FS_BattlePayload();
  PendingBattle = FS_BattlePayload();
  GI->ClearPendingReturnMap();

  // Ensure no stale retry timers trigger another battle after resolution
  World->GetTimerManager().ClearTimer(PendingBattleStreamRetryHandle);
  DeferredPendingBattle = FS_BattlePayload();

  const int32 WinningPlayerID = Resolution.WinningPlayerID;
  const int32 NewOwnerPlayerID = ResolveStableOrPlayerId(Target->OwningPlayer);
  const int32 AttackerCasualties = Resolution.AttackerCasualties;
  const int32 DefenderCasualties = Resolution.DefenderCasualties;
  const int32 ResolvedFromTerritoryID = Source->TerritoryID;
  const int32 ResolvedTargetTerritoryID = Target->TerritoryID;
  const int32 ResolvedSourceArmy = Source->ArmyUnits;
  const int32 ResolvedTargetArmy = Target->ArmyUnits;

  GI->bPendingBattleResolution = false;
  GI->PendingBattleResolution = FGridBattleResolution();
  ClearTravelPendingIfBattleLevelReleased();

  // Resume the saved turn sequence now that the battle has been resolved.
  GI->bTurnStateFrozenForTravel = false;
  BattleTravelSessionToken.Reset();
  BattleResolutionWaitStarted = -1.0;

  if (IsCurrentControllerAI() || Battle.bRevolt) {
    BeginBattleResultAcknowledgementWindow();
  } else {
    ClearBattleResultAcknowledgements();
  }

  // Push the resolved world-state values before checking victory conditions.
  // CheckVictoryConditions can ServerTravel to the end screen, so do not touch
  // Source/Target actors or issue the resolution RPC after that point.
  // Send a self-contained report to each owning client after opening the
  // acknowledgement window. Do not rely on the battle manager still existing.
  FS_BattlePayload Report;
  Report.bRevolt = Battle.bRevolt;
  Report.bNeutralDefence = Battle.bNeutralDefence;
  Report.AttackerPlayerID = Battle.AttackerPlayerID;
  Report.DefenderPlayerID = Battle.DefenderPlayerID;
  Report.AttackerFaction = Battle.AttackerFaction;
  Report.DefenderFaction = Battle.DefenderFaction;
  Report.AttackerDisplayName = Battle.AttackerDisplayName;
  Report.DefenderDisplayName = Battle.DefenderDisplayName;
  Report.DefenderTerritoryName = Target->TerritoryName;
  const int32 Spoils=Target->Relics.Held &
      (Target->OwningPlayer==AttackerPS && !Battle.bRevolt ? Battle.DefendingArtifacts : Battle.AttackingArtifacts);
  if (Spoils && Target->ArmyUnits>0) {
    TArray<FString> Prizes;
    for (int32 I=0; I<10; ++I) if (Spoils & SkaldRelics::Bit(I))
      Prizes.Add(SkaldRelics::TitleFor(SkaldRelics::Bit(I)));
    Settlement+=FString(TEXT("\nCaptured   /   "))+FString::Join(Prizes,TEXT(", "));
  }
  Report.Settlement=Settlement;
  Report.ArmyCountSent = AttackerCommitted;
  Report.DefenderArmyCount = DefenderCommitted;
  const bool bCaptured = Resolution.AttackerSurvivorArmyCost > 0 &&
                         Resolution.DefenderSurvivorArmyCost <= 0;
  const bool bDraw = Resolution.AttackerSurvivorArmyCost <= 0 &&
                     Resolution.DefenderSurvivorArmyCost <= 0;
  ClientBattleResolved(WinningPlayerID, AttackerCasualties, DefenderCasualties,
                       ResolvedFromTerritoryID, ResolvedTargetTerritoryID,
                       NewOwnerPlayerID, ResolvedSourceArmy, ResolvedTargetArmy);

  for (auto It = World->GetPlayerControllerIterator(); It; ++It) {
    auto *PC = Cast<ASkaldPlayerController>(It->Get());
    if (PC && (PC->GetLocalPlayer() || PC->GetNetConnection())) {
      const auto* LocalSeat=PC->GetPlayerState<ASkaldPlayerState>();
      const auto* DeedRows=LocalSeat && LocalSeat==AttackerPS && !Battle.bRevolt ? &Resolution.CompanyReport :
          LocalSeat && LocalSeat==DefenderPS && !Battle.bNeutralDefence ? &Resolution.DefenceReport : nullptr;
      Report.Settlement=Settlement;
      if (DeedRows) {
        int32 Qualifiers=0;
        int32 DeedMask=0;
        for (const auto& Entry : *DeedRows) if (Entry.Deeds) {
          ++Qualifiers;
          DeedMask |= Entry.Deeds;
        }
        if (Qualifiers) {
          TArray<FString> Distinctions;
          for (int32 I=0; I<8; ++I)
            if (DeedMask & (1<<I)) Distinctions.Add(UTF8_TO_TCHAR(SkaldLegend::Names[I]));
          Report.Settlement+=FString::Printf(TEXT("\nDeeds   /   %d %s   /   %s"),
              Qualifiers,Qualifiers==1 ? TEXT("survivor") : TEXT("survivors"),
              *FString::Join(Distinctions,TEXT(", ")));
        }
      }
      PC->ClientPresentBattleReport(Report, bDraw ? INDEX_NONE : WinningPlayerID,
          AttackerCasualties, DefenderCasualties, ResolvedTargetArmy, bCaptured);
    }
  }

  // The battle result multicast above is the final consumer of the replicated
  // battle context. Clear it before normal overworld play resumes so local
  // controllers do not continue treating the post-battle overview as an active
  // battle map because BattlePhase/ActiveBattlePayload are still set to Deploy.
  if (ASkaldGameState *ResolvedGameState =
          World->GetGameState<ASkaldGameState>()) {
    ResolvedGameState->SetActiveBattlePayload(FS_BattlePayload());
    ResolvedGameState->SetBattlePhase(EBattlePhase::None);
    ResolvedGameState->ResetBattleParticipants();
  }

  if (ASkaldGameMode *GM = World->GetAuthGameMode<ASkaldGameMode>()) {
    GM->CheckVictoryConditions();
  }
  if (!IsMatchComplete()) {
    TryResumeSavedTurnState(GI);
  }
}

void ATurnManager::ClientBattleResolved_Implementation(
    int32 WinningPlayerID, int32 AttackerCasualties, int32 DefenderCasualties,
    int32 FromTerritoryID, int32 TargetTerritoryID, int32 NewOwnerPlayerID,
    int32 SourceArmy, int32 TargetArmy) {
  UWorld *World = GetWorld();
  if (!World || World->bIsTearingDown) {
    return;
  }

  if (AWorldMap *WorldMapForClient = ResolveWorldMap()) {
    ATerritory *Source = WorldMapForClient->GetTerritoryById(FromTerritoryID);
    ATerritory *Target = WorldMapForClient->GetTerritoryById(TargetTerritoryID);
    if (IsValid(Source)) {
      Source->ArmyUnits = SourceArmy;
      Source->RefreshAppearance();
    }
    if (IsValid(Target)) {
      ASkaldPlayerState *NewOwner = nullptr;
      if (ASkaldGameState *GS = World->GetGameState<ASkaldGameState>()) {
        if (NewOwnerPlayerID > 0) NewOwner = GS->GetPlayerByStableId(NewOwnerPlayerID);
        if (!NewOwner && NewOwnerPlayerID > 0) NewOwner = GS->GetPlayerById(NewOwnerPlayerID);
      }
      Target->OwningPlayer = NewOwner;
      Target->ArmyUnits = TargetArmy;
      Target->RefreshAppearance();
    }
  }

  for (FConstPlayerControllerIterator It =
           World->GetPlayerControllerIterator();
       It; ++It) {
    if (ASkaldPlayerController *PC = Cast<ASkaldPlayerController>(It->Get())) {
      PC->HandleWorldStateChanged();
    }
  }

  OnWorldStateChanged.Broadcast();
}

bool ATurnManager::CaptureWorldSnapshot(
    TArray<FS_Territory> &OutSnapshot,
    TSet<int32> *OutHumanOwnedTerritories) {
  OutSnapshot.Reset();
  if (OutHumanOwnedTerritories) {
    OutHumanOwnedTerritories->Reset();
  }

  AWorldMap *WorldMapForSnapshot = CachedWorldMap;
  if (!IsValid(WorldMapForSnapshot)) {
    WorldMapForSnapshot = ResolveWorldMap();
  }

  if (!IsValid(WorldMapForSnapshot) ||
      WorldMapForSnapshot->Territories.Num() == 0) {
    return false;
  }

  UWorld *World = GetWorld();
  ASkaldGameState *GameState =
      World ? World->GetGameState<ASkaldGameState>() : nullptr;

  OutSnapshot.Reserve(WorldMapForSnapshot->Territories.Num());

    for (ATerritory *Territory : WorldMapForSnapshot->Territories) {
      if (!IsValid(Territory)) {
        continue;
      }

      FS_Territory Snapshot;
      Snapshot.TerritoryID = Territory->TerritoryID;
      Snapshot.TerritoryName = Territory->TerritoryName;
      ASkaldPlayerState *OwnerPS = Territory->OwningPlayer;
      Snapshot.OwnerPlayerID = OwnerPS ? ResolveStableOrPlayerId(OwnerPS) : 0;
      Snapshot.IsCapital = Territory->bIsCapital;
      Snapshot.CapitalOwner = Snapshot.OwnerPlayerID;
    Snapshot.ArmyUnits = Territory->ArmyUnits;
    Snapshot.bAtlasRules = Territory->bAtlasRules;
    Snapshot.Unrest = Territory->Unrest;
    Snapshot.Equipment = Territory->Equipment;
    Snapshot.Relics = Territory->Relics;
    Snapshot.ContinentID = Territory->ContinentID;
    Snapshot.Location = Territory->GetActorLocation();
    Snapshot.HasTreasure = Territory->bHasTreasure;
    Snapshot.TreasureAttachedUnitID =
        ReadIntProperty(Territory, TEXT("TreasureAttachedUnitID"));
    Snapshot.FortificationLevel =
        ReadIntProperty(Territory, TEXT("FortificationLevel"));
    Snapshot.Moat = ReadBoolProperty(Territory, TEXT("Moat"));
    Snapshot.WallHealth = ReadIntProperty(Territory, TEXT("WallHealth"));
    Snapshot.BuiltSiegeID = Territory->BuiltSiegeID;
    Snapshot.ConqueredTurn =
        ReadIntProperty(Territory, TEXT("ConqueredTurn"));
    Snapshot.IsNeutralSpawn =
        ReadBoolProperty(Territory, TEXT("IsNeutralSpawn"));
    Snapshot.AdjacentIDs.Reset();
    for (ATerritory *Adjacent : Territory->AdjacentTerritories) {
      if (IsValid(Adjacent)) {
        Snapshot.AdjacentIDs.Add(Adjacent->TerritoryID);
      }
    }

    if (!OwnerPS && GameState && Snapshot.OwnerPlayerID > 0) {
      OwnerPS = GameState->GetPlayerById(Snapshot.OwnerPlayerID);
    }
    if (OutHumanOwnedTerritories && OwnerPS && !OwnerPS->bIsAI) {
      OutHumanOwnedTerritories->Add(Snapshot.TerritoryID);
    }

    OutSnapshot.Add(MoveTemp(Snapshot));
  }

  return OutSnapshot.Num() > 0;
}

AWorldMap *ATurnManager::ResolveWorldMap() {
  if (IsValid(CachedWorldMap)) {
    return CachedWorldMap;
  }

  CachedWorldMap = nullptr;

  if (UWorld *World = GetWorld()) {
    if (AActor *Actor =
            UGameplayStatics::GetActorOfClass(World, AWorldMap::StaticClass())) {
      if (AWorldMap *FoundMap = Cast<AWorldMap>(Actor)) {
        if (IsValid(FoundMap)) {
          CachedWorldMap = FoundMap;
        }
      }
    }
  }

  return IsValid(CachedWorldMap) ? CachedWorldMap : nullptr;
}

bool ATurnManager::CapturePendingBattleResolution(
    USkaldGameInstance *GameInstance) {
  if (!GameInstance) {
    return false;
  }

  if (GameInstance->bPendingBattleResolution &&
      GameInstance->PendingBattleResolution.bValid) {
    return true;
  }

  if (!GameInstance->GridBattleManager ||
      !GameInstance->GridBattleManager->HasBroadcastBattleConclusion()) {
    return false;
  }

  FGridBattleResolution Resolution;
  Resolution.bValid = true;
  Resolution.CompanyReport = GameInstance->GridBattleManager->CompanyReport;
  Resolution.DefenceReport = GameInstance->GridBattleManager->DefenceReport;
  Resolution.Withdrawals = GameInstance->GridBattleManager->Withdrawals;
  Resolution.AttackerSurvivorArmyCost =
      GameInstance->GridBattleManager->GetAttackerSurvivorCost();
  Resolution.DefenderSurvivorArmyCost =
      GameInstance->GridBattleManager->GetDefenderSurvivorCost();
  Resolution.AttackerCommittedArmyCost =
      GameInstance->GridBattleManager->GetAttackerInitialArmyCost();
  Resolution.DefenderCommittedArmyCost =
      GameInstance->GridBattleManager->GetDefenderInitialArmyCost();
  Resolution.AttackerCasualties =
      Resolution.AttackerCommittedArmyCost -
      Resolution.AttackerSurvivorArmyCost - Resolution.Withdrawals.Attack;
  Resolution.DefenderCasualties =
      Resolution.DefenderCommittedArmyCost -
      Resolution.DefenderSurvivorArmyCost - Resolution.Withdrawals.Defence;

  const FS_BattlePayload &Battle = GameInstance->PendingBattle;
  UWorld *World = GetWorld();
  ASkaldGameState *GameState =
      World ? World->GetGameState<ASkaldGameState>() : nullptr;
  ESkaldFaction AttackerFaction = ESkaldFaction::None;
  ESkaldFaction DefenderFaction = ESkaldFaction::None;
  if (GameState) {
    if (ASkaldPlayerState *AttackerPS =
            GameState->GetPlayerById(Battle.AttackerPlayerID)) {
      AttackerFaction = AttackerPS->Faction;
    }
    if (ASkaldPlayerState *DefenderPS =
            GameState->GetPlayerById(Battle.DefenderPlayerID)) {
      DefenderFaction = DefenderPS->Faction;
    }
  }

  const bool bAttackerVictory =
      Resolution.AttackerSurvivorArmyCost > 0 &&
      Resolution.DefenderSurvivorArmyCost <= 0;
  const bool bDefenderVictory =
      Resolution.DefenderSurvivorArmyCost > 0 &&
      Resolution.AttackerSurvivorArmyCost <= 0;

  if (bAttackerVictory) {
    Resolution.WinningFaction = AttackerFaction;
    Resolution.WinningPlayerID = Battle.AttackerPlayerID;
    Resolution.NewOwnerPlayerID = Battle.AttackerPlayerID;
  } else if (bDefenderVictory) {
    Resolution.WinningFaction = DefenderFaction;
    Resolution.WinningPlayerID = Battle.DefenderPlayerID;
    Resolution.NewOwnerPlayerID = Battle.DefenderPlayerID;
  } else {
    Resolution.WinningFaction = ESkaldFaction::None;
    Resolution.WinningPlayerID = Battle.DefenderPlayerID;
    Resolution.NewOwnerPlayerID = Battle.DefenderPlayerID;
  }

  GameInstance->PendingBattleResolution = Resolution;
  GameInstance->bPendingBattleResolution = true;
  GameInstance->GridBattleManager = nullptr;

  return true;
}

void ATurnManager::ResolveLanding() {
  auto *PC = GetActiveController();
  auto *Side = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
  if (!HasAuthority() || !Side || CurrentPhase != ETurnPhase::Attack || !Side->Campaign.Fleet.Die) return;
  auto &Fleet = Side->Campaign.Fleet;
  auto *Map = ResolveWorldMap();
  auto *Site = Map ? Map->GetTerritoryById(Fleet.To) : nullptr;
  auto *Port = Map ? Map->GetTerritoryById(Fleet.From) : nullptr;
  if (!Site || !Port || Fleet.Points <= 0) return;
  ASkaldPlayerState *Rival = Site->OwningPlayer;
  const bool Friendly = Rival == Side;
  if (!Friendly && Site->bIsCapital && !Fleet.Cargo.Read().CanAssault(Fleet.Points)) {
    Swap(Fleet.From,Fleet.To);
    Fleet.Die = 0;
    Side->ForceNetUpdate();
    PC->ClientEngineeringMessage(TEXT("Siege requires 20 troops and ladders. Fleet returning next turn."));
    return;
  }
  if (Friendly || (!Rival && Site->Unrest.bNeutral && !Site->ArmyUnits)) {
    if (!Friendly) {
      Site->RecordConquest(Side);
      Site->OwningPlayer = Side;
    }
    Site->ArmyUnits += FMath::Min(Fleet.Points, MAX_int32 - Site->ArmyUnits);
    PC->ClientEngineeringMessage(FString::Printf(TEXT("Landed at %s   /   %d troops"), *Site->TerritoryName, Fleet.Points));
    SkaldSea::Unload(Side, Site);
    Site->RefreshAppearance();
    if (auto *Mode = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) Mode->CheckVictoryConditions();
    return;
  }
  const bool Neutral = !Rival && Site->Unrest.bNeutral;
  if (Neutral) {
    for (auto *Other : GetControllers()) {
      auto *Candidate = Other ? Other->GetPlayerState<ASkaldPlayerState>() : nullptr;
      if (Candidate && Candidate != Side && !Candidate->IsEliminated) { Rival = Candidate; break; }
    }
  }
  if (!Rival) return;
  FS_BattlePayload Battle;
  Battle.bOceanLanding = true;
  Battle.FromTerritoryID = Fleet.From;
  Battle.TargetTerritoryID = Fleet.To;
  Battle.AttackingArtifacts = Fleet.Cargo.Artifacts;
  Battle.AttackerPlayerID = Side->GetStablePlayerId();
  Battle.DefenderPlayerID = Rival->GetStablePlayerId();
  Battle.AttackerTerritoryName = Port->TerritoryName;
  Battle.DefenderTerritoryName = Site->TerritoryName;
  Battle.AttackerDisplayName = Side->GetResolvedPlayerName();
  Battle.DefenderDisplayName = Rival->GetResolvedPlayerName();
  Battle.AttackerFaction = Side->Faction;
  Battle.DefenderFaction = Neutral ? Site->Unrest.NeutralFaction : Rival->Faction;
  Battle.bNeutralDefence = Neutral;
  if (Neutral) Battle.CampaignFaction = Rival->Faction;
  Battle.bAttackerIsAI = Side->bIsAI;
  Battle.bDefenderIsAI = Rival->bIsAI;
  Battle.IsCapitalAttack = Site->bIsCapital;
  Battle.ArmyCountSent = Fleet.Points;
  Battle.DefenderArmyCount = Site->ArmyUnits;
  if (auto *GI = GetGameInstance<USkaldGameInstance>()) GI->CacheWorldMapSnapshot(GetWorld());
  HandleAttackConfirmed(Battle);
}

void ATurnManager::BeginAttackPhase() {
  if (ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  if (CurrentPhase != ETurnPhase::Reinforcement) return;
  {
    if (Controllers.IsValidIndex(CurrentIndex) && Controllers[CurrentIndex].IsValid()) {
      auto *Seat = Controllers[CurrentIndex]->GetPlayerState<ASkaldPlayerState>();
      if (Seat && Seat->Campaign.Version == 1 && Seat->DeployableUnits > 0) {
        if (!Seat->bIsAI) Controllers[CurrentIndex]->ClientOpeningMessage(TEXT("Deploy all remaining troop points before attacking."));
        return;
      }
    }
  }
  // Enter the attack phase and notify all listeners so they can swap controls.
  const ETurnPhase PreviousPhase = CurrentPhase;
  CurrentPhase = ETurnPhase::Attack;
  ensureAlwaysMsgf(IsSupportedPhaseTransition(PreviousPhase, CurrentPhase),
                   TEXT("Invalid phase transition: %s -> %s"),
                   *StaticEnum<ETurnPhase>()->GetValueAsString(PreviousPhase),
                   *StaticEnum<ETurnPhase>()->GetValueAsString(CurrentPhase));

  ResolveLanding();
  BroadcastCurrentPhase();
}

void ATurnManager::AdvancePhase() {
  if (ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  const auto *Active = GetActiveController();
  const auto *Player = Active ? Active->GetPlayerState<ASkaldPlayerState>() : nullptr;
  const bool Tabletop = Player && Player->Campaign.Version == 1;
  if (Tabletop && !CanAcceptStrategicCommand()) return;
  if (Tabletop && Player->Campaign.bPhysicians) return;
  const ETurnPhase PreviousPhase = CurrentPhase;
  if (CurrentPhase == ETurnPhase::Reinforcement) {
    BeginAttackPhase();
    return;
  }

  switch (CurrentPhase) {
  case ETurnPhase::Attack:
    CapitalsEngineeredThisTurn.Reset();
    CurrentPhase = Tabletop ? ETurnPhase::EndActions : ETurnPhase::Engineering;
    break;
  case ETurnPhase::EndActions:
    AdvanceTurn();
    return;
  case ETurnPhase::Engineering:
    CurrentPhase = ETurnPhase::Treasure;
    break;
  case ETurnPhase::Treasure:
    CurrentPhase = ETurnPhase::Movement;
    ResetMovementActionsForActivePlayer();
    break;
  case ETurnPhase::Movement:
    CurrentPhase = ETurnPhase::EndTurn;
    break;
  case ETurnPhase::EndTurn:
    if (Controllers.IsValidIndex(CurrentIndex) && Controllers[CurrentIndex].IsValid()) {
      auto *Seat = Controllers[CurrentIndex]->GetPlayerState<ASkaldPlayerState>();
      if (Seat && Seat->Campaign.Version == 1) {
        // Revolts belong to the next opening, never to the outgoing seat.
        AdvanceTurn();
        return;
      }
    }
    CurrentPhase = ETurnPhase::Revolt;
    break;
  default:
    return;
  }
  ensureAlwaysMsgf(IsSupportedPhaseTransition(PreviousPhase, CurrentPhase),
                   TEXT("Invalid phase transition: %s -> %s"),
                   *StaticEnum<ETurnPhase>()->GetValueAsString(PreviousPhase),
                   *StaticEnum<ETurnPhase>()->GetValueAsString(CurrentPhase));

  BroadcastCurrentPhase();
}

void ATurnManager::EndCurrentPhase() {
  if (auto *Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASkaldGameMode>() : nullptr)
    if (Mode->InTabletopOpening()) return;
  const bool bArmyPlacement = CurrentPhase == ETurnPhase::ArmyPlacement;
  bool bBlockAdvance = false;
  ASkaldPlayerState *ActivePS = nullptr;

  if (HasPendingBattlePreparation()) {
    UE_LOG(LogSkald, Verbose,
           TEXT("EndCurrentPhase blocked: pending battle preparation awaiting readiness."));
    return;
  }

  if (!bArmyPlacement && ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  if (bArmyPlacement) {
    if (ASkaldGameState *GS = GetWorld()->GetGameState<ASkaldGameState>()) {
      ActivePS = GS->GetPlayerAtTurnIndex(GS->CurrentTurnIndex);
      if (ActivePS && !ActivePS->bIsAI && ActivePS->DeployableUnits > 0) {
        bool bCanPlaceMore = false;
        if (AWorldMap *WorldMap = ResolveWorldMap()) {
          for (ATerritory *Terr : WorldMap->Territories) {
            if (Terr && Terr->OwningPlayer == ActivePS) {
              const int32 TerritoryId = Terr->GetTerritoryId();
              const int32 AlreadyPlaced =
                  ActivePS->GetArmyPlacementDeploymentForTerritory(TerritoryId);
              if (AlreadyPlaced < Skald::ArmyPlacement::DeployPerTerritoryLimit) {
                bCanPlaceMore = true;
                break;
              }
            }
          }
        }

        if (bCanPlaceMore) {
          bBlockAdvance = true;
          UE_LOG(LogSkald, Verbose,
                 TEXT("EndCurrentPhase blocked: Human player %s still has %d units to place."),
                 *ActivePS->GetResolvedPlayerName(TEXT("EndCurrentPhase_ArmyPlacement")),
                 ActivePS->DeployableUnits);
        } else {
          UE_LOG(LogSkald, Verbose,
                 TEXT("EndCurrentPhase: Allowing advance despite %d unplaced units due to per-territory placement cap."),
                 ActivePS->DeployableUnits);
        }
      }
    }

    if (bBlockAdvance) {
      return;
    }

    if (ActivePS && ActivePS->DeployableUnits > 0) {
      if (AWorldMap *WorldMap = ResolveWorldMap()) {
        const int32 Distributed =
            WorldMap->DistributeUnplacedArmyPlacementUnits(ActivePS);
        if (Distributed > 0) {
          BroadcastDeployableUnits(ActivePS);
        }
      }
    }

    if (ASkaldGameMode *GM = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) {
      GM->AdvanceArmyPlacement();
    }
    return;
  }

  AdvancePhase();
}

void ATurnManager::BroadcastDeployableUnits(ASkaldPlayerState *ForPlayer) {
  if (ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  if (!ForPlayer) {
    return;
  }
  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr :
       Controllers) {
    if (ASkaldPlayerController *Controller = ControllerPtr.Get()) {
      ASkaldPlayerState *PS = Controller->GetPlayerState<ASkaldPlayerState>();
      if (PS == ForPlayer) {
        if (USkaldMainHUDWidget *HUD = Controller->GetHUDWidget()) {
          HUD->UpdateDeployableUnits(ForPlayer->DeployableUnits);
        }
      }
    }
  }

  OnWorldStateChanged.Broadcast();
}

void ATurnManager::BroadcastResources(ASkaldPlayerState *ForPlayer) {
  if (ShouldSuspendOverworldTurnFlow()) {
    return;
  }

  if (!ForPlayer) {
    return;
  }

  if (ASkaldGameMode *GM = GetWorld()->GetAuthGameMode<ASkaldGameMode>()) {
    GM->UpdatePlayerResources(ForPlayer);
  }

  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr :
       Controllers) {
    if (ASkaldPlayerController *Controller = ControllerPtr.Get()) {
      if (USkaldMainHUDWidget *HUD = Controller->GetHUDWidget()) {
        HUD->UpdateResources(ForPlayer->Resources);
      }
    }
  }

  OnWorldStateChanged.Broadcast();
}

bool ATurnManager::BroadcastCurrentPhase() {
  if (ShouldSuspendOverworldTurnFlow()) {
    return false;
  }

  if (const UWorld *W = GetWorld()) {
    if (ASkaldGameMode *GameMode = W->GetAuthGameMode<ASkaldGameMode>()) {
      if (!GameMode->IsWorldInitialized() ||
          GameMode->IsAwaitingStrategicInitiative()) {
        return false;
      }
    }
  }

  const FString PhaseString = UEnum::GetValueAsString(CurrentPhase);
  UE_LOG(LogSkald, Log, TEXT("[PhaseGuard] From=%s To=%s Active=%d Allowed=%d Reason=%s"),
         TEXT("Unknown"), *PhaseString, GetActivePlayerId(), 1, TEXT("BroadcastCurrentPhase"));
  UE_LOG(LogSkald, Log, TEXT("BroadcastCurrentPhase: %s"), *PhaseString);
  if (ASkaldGameState *GS = GetWorld()->GetGameState<ASkaldGameState>()) {
    for (APlayerState *RawPlayerState : GS->PlayerArray) {
      if (ASkaldPlayerState *SkaldPS = Cast<ASkaldPlayerState>(RawPlayerState)) {
        const int32 StableId = SkaldPS->GetStablePlayerId();
        ATerritory *Selection = SkaldPS->SelectedTerritory.Get();
        const FString SelectionDesc = Selection
                                          ? FString::Printf(TEXT("%s (%d)"),
                                                            *Selection->GetName(),
                                                            Selection->TerritoryID)
                                          : FString(TEXT("None"));
        UE_LOG(LogSkald, Log,
               TEXT("Phase %s selection snapshot for %s (StableId=%d): %s"),
               *PhaseString,
               *SkaldPS->GetResolvedPlayerName(TEXT("BroadcastCurrentPhase")),
               StableId, *SelectionDesc);
      }
    }
  }

  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr :
       Controllers) {
    if (ASkaldPlayerController *Controller = ControllerPtr.Get()) {
      // Mirror the client-side replication path locally so the listen server
      // host refreshes phase UI, turn ownership, and battle HUD without
      // issuing host-driven RPCs. Remote clients will respond via
      // OnRep_CurrentPhase and the replicated GameState/turn state.
      Controller->RefreshTurnDataFromState();
      Controller->HandleReplicatedTurnOwnership();
      Controller->HandleReplicatedPhaseChange(CurrentPhase);
    }
  }

  OnWorldStateChanged.Broadcast();

  if (bPhaseBroadcastRetryActive) {
    bPhaseBroadcastRetryActive = false;
    PendingPhaseBroadcast = ETurnPhase::Reinforcement;
    if (UWorld *World = GetWorld()) {
      World->GetTimerManager().ClearTimer(PhaseBroadcastRetryHandle);
    }
  }

  return true;
}

void ATurnManager::QueuePhaseBroadcastRetry(ETurnPhase Phase) {
  if (UWorld *World = GetWorld()) {
    FTimerManager &TimerManager = World->GetTimerManager();
    if (bPhaseBroadcastRetryActive &&
        TimerManager.IsTimerActive(PhaseBroadcastRetryHandle) &&
        PendingPhaseBroadcast == Phase) {
      return;
    }

    PendingPhaseBroadcast = Phase;
    bPhaseBroadcastRetryActive = true;

    constexpr float RetryDelaySeconds = 0.05f;
    FTimerDelegate RetryDelegate = FTimerDelegate::CreateWeakLambda(
        this, [this, Phase]() {
          bPhaseBroadcastRetryActive = false;
          if (CurrentPhase != Phase) {
            return;
          }

          if (!BroadcastCurrentPhase()) {
            QueuePhaseBroadcastRetry(Phase);
          }
        });

    TimerManager.SetTimer(PhaseBroadcastRetryHandle, RetryDelegate,
                          RetryDelaySeconds, false);
  }
}

ASkaldPlayerController *ATurnManager::FindControllerByPlayerId(int32 PlayerId) const {
  if (PlayerId == INDEX_NONE) {
    return nullptr;
  }

  for (const TWeakObjectPtr<ASkaldPlayerController> &ControllerPtr : Controllers) {
    if (!ControllerPtr.IsValid()) {
      continue;
    }

    ASkaldPlayerController *Controller = ControllerPtr.Get();
    if (!Controller) {
      continue;
    }

    if (ASkaldPlayerState *PlayerState =
            Controller->GetPlayerState<ASkaldPlayerState>()) {
      if (PlayerState->GetPlayerId() == PlayerId) {
        return Controller;
      }
    }
  }

  return nullptr;
}

void ATurnManager::ClearActiveRetreatContext() { ActiveRetreatContext.Reset(); }

int32 ATurnManager::DistributeArmyPlacementUnits(ASkaldPlayerState *PlayerState) {
  if (!PlayerState) {
    return 0;
  }

  if (AWorldMap *WorldMap = ResolveWorldMap()) {
    return WorldMap->DistributeUnplacedArmyPlacementUnits(PlayerState);
  }

  return 0;
}
