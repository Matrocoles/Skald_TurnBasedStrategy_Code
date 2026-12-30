#pragma once

#include "CoreMinimal.h"
#include "SkaldTypes.h"
#include "UObject/Object.h"
#include "Containers/Ticker.h"
#include "Skald_BattleLevelManager.generated.h"

class ULevelStreaming;
class ULevelStreamingDynamic;
class USkaldGameInstance;
class ULevel;
class UWorld;
class ASkald_BattleGameMode;
class AActor;
class APlayerController;
class ASkald_PlayerCharacter;

/**
 * Helper object responsible for loading and unloading tactical battle levels
 * without leaving the persistent overworld map. The manager streams battle
 * maps in as sub-levels so gameplay state in the primary world remains intact.
 */
UCLASS()
class SKALD_API USkaldBattleLevelManager : public UObject {
  GENERATED_BODY()

public:
  void Initialise(USkaldGameInstance *InOwner);
  void ConfigurePersistentSublevels(const TSoftObjectPtr<UWorld>& InOverviewLevel,
                                    const TSoftObjectPtr<UWorld>& InDiceBoardLevel);

  /** Attempt to stream in the specified battle level. Returns true when the
   * request was issued successfully. */
  bool RequestBattleLevel(UWorld *World, const TSoftObjectPtr<UWorld> &BattleLevel,
                          const FS_BattlePayload &BattlePayload);

  /** Unload any active streamed battle level. */
  void ReleaseBattleLevel();
  void ResetForMatchExit();
  bool SetDiceBoardActive(UWorld* World, bool bShouldBeActive);
  bool IsDiceBoardActive() const { return ActiveDiceStreamingLevel.IsValid(); }

  /** Returns whether a streamed battle level is currently active. */
  bool IsBattleLevelActive() const { return ActiveStreamingLevel.IsValid(); }
  bool IsBattleLevelFullyReady() const;
  bool IsArenaBattlefield() const {
    static const FName Arena(TEXT("/Game/Arena/Maps/Demonstration_Battlefields"));
    return ActiveStreamingLevel.IsValid() &&
        RequestedBattleLevel.ToSoftObjectPath().GetAssetPath().GetPackageName() == Arena;
  }

  /** Marks the active streamed battle level visible/active when it has finished loading. */
  bool PromoteLoadedBattleLevelIfReady(const TCHAR* ContextLabel = TEXT("ManualPromotion"));

private:
  void HideNonBattleLevels();
  void RestoreNonBattleLevels(bool bRequestStreamingUpdate = true);
  bool IsStreamingLevelPartOfBattleMap(ULevelStreaming *Level) const;
  bool ResolveOrStreamLevel(UWorld* World, const TSoftObjectPtr<UWorld>& LevelAsset,
                            ULevelStreaming*& OutStreamingLevel, const TCHAR* ContextLabel);
  void ApplyVisibilityForCurrentMode();
  bool IsStreamingLevelPartOfDiceBoard(ULevelStreaming* Level) const;
  bool ShouldKeepPersistentActorForBattle(AActor* Actor) const;
  void CacheLocalBattleCameraStates(UWorld* World);
  void RestoreLocalBattleCameraStates();
  void RecenterLocalBattleCameras();
  bool CalculateActiveBattleLevelBounds(FBox& OutBounds) const;

  void HandleLevelLoaded();
  void HandleLevelUnloaded(bool bRequestStreamingUpdate = true);
  void HandleLevelAddedToWorld(ULevel *InLevel, UWorld *InWorld);
  void HandleLevelRemovedFromWorld(ULevel *InLevel, UWorld *InWorld);
  bool DoesEventMatchActiveLevel(ULevel *InLevel, UWorld *InWorld) const;
  void RegisterWorldDelegates();
  void UnregisterWorldDelegates();
  void RegisterStreamingTicker();
  void UnregisterStreamingTicker();
  bool TickStreamingStatus(float DeltaTime);
  bool IsActiveStreamingLevelLoaded() const;

  TWeakObjectPtr<USkaldGameInstance> OwningInstance;
  TWeakObjectPtr<ULevelStreaming> ActiveStreamingLevel;
  TWeakObjectPtr<ULevelStreaming> ActiveDiceStreamingLevel;
  TSoftObjectPtr<UWorld> RequestedBattleLevel;
  TSoftObjectPtr<UWorld> ConfiguredOverviewLevel;
  TSoftObjectPtr<UWorld> ConfiguredDiceBoardLevel;
  FDelegateHandle LevelAddedToWorldHandle;
  FDelegateHandle LevelRemovedFromWorldHandle;
  FTSTicker::FDelegateHandle StreamingStatusTickerHandle;
  FS_BattlePayload PendingPayload;
  bool bActiveLevelShouldBeLoaded = false;
  bool bActiveLevelVisibilityRequested = false;
  bool bActiveLevelActivationComplete = false;
  bool bLastKnownLoadedState = false;
  TWeakObjectPtr<ASkald_BattleGameMode> ActiveBattleGameMode;

  struct FHiddenStreamingLevelState {
    TWeakObjectPtr<ULevelStreaming> Level;
    bool bWasVisible = false;
    bool bWasLoaded = false;
  };

  struct FHiddenPersistentActorState {
    TWeakObjectPtr<AActor> Actor;
    bool bWasHiddenInGame = false;
    bool bHadCollision = false;
    bool bWasTickEnabled = false;
  };

  struct FLocalBattleCameraState {
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<ASkald_PlayerCharacter> CameraPawn;
    TWeakObjectPtr<AActor> ViewTarget;
    FVector Location = FVector::ZeroVector;
    FRotator ActorRotation = FRotator::ZeroRotator;
    FRotator ControlRotation = FRotator::ZeroRotator;
  };

  TArray<FLocalBattleCameraState> LocalBattleCameraStates;
  TArray<FHiddenStreamingLevelState> HiddenStreamingLevels;
  TWeakObjectPtr<ULevel> HiddenPersistentLevel;
  TWeakObjectPtr<UWorld> CachedStreamingWorld;
  bool bPersistentLevelWasVisible = false;
  TArray<FHiddenPersistentActorState> HiddenPersistentActors;
};
