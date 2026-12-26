#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GridBattleManager.h"
#include "OnlineSubsystemTypes.h"
#include "SkaldTypes.h"
#include "TimerManager.h"
#include "Containers/Set.h"
#include "Containers/Map.h"
#include "UObject/WeakObjectPtr.h"
#include "Skald_GameMode.generated.h"
class ATerritory;
class ATurnManager;
class ASkaldAIController;
class ASkaldGameState;
class ASkaldPlayerController;
class ASkaldPlayerState;
class USkaldDiceManager;
class AWorldMap;
class ATerritory;
class APlayerController;
class USkaldSaveGame;

#if defined(WITH_AUTOMATION_TESTS) && WITH_AUTOMATION_TESTS
class FArmyPlacementInitiativeOrderTest;
class FAIArmyPlacementAutoAdvanceTest;
#endif // WITH_AUTOMATION_TESTS
struct FSkaldGameModeAutomationAccessor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSkaldGameOver, ASkaldPlayerState *,
                                            Winner);

/**
 * GameMode responsible for managing player login and spawning the turn manager.
 */
UCLASS(Blueprintable, BlueprintType)
class SKALD_API ASkaldGameMode : public AGameModeBase {
  GENERATED_BODY()

#if defined(WITH_AUTOMATION_TESTS) && WITH_AUTOMATION_TESTS
  // Allow automation tests to drive protected game flow entry points.
  friend class FArmyPlacementInitiativeOrderTest;
  friend class FAIArmyPlacementAutoAdvanceTest;
  friend class FInitializeWorldSingleInitiativeRollTest;
  friend class FSkaldGameModeShutdownInitializationTest;
#endif // WITH_AUTOMATION_TESTS
  friend struct FSkaldGameModeAutomationAccessor;
  friend class ASkaldAIController;
  friend class USkaldGameInstance;

public:
  ASkaldGameMode();
  virtual void InitGame(const FString &Map, const FString &Options,
                        FString &Error) override;
  virtual FString InitNewPlayer(APlayerController *NewPlayer,
                                const FUniqueNetIdRepl &UniqueId,
                                const FString &Options,
                                const FString &Portal) override;
  virtual void PostLogin(APlayerController *NewPlayer) override;
  virtual void Logout(AController *Exiting) override;
  virtual void HandleSeamlessTravelPlayer(AController *&C) override;
  virtual void
  GetSeamlessTravelActorList(bool bToEntry, TArray<AActor *> &ActorList) override;

  /** Advance army placement to the next controller. */
  void AdvanceArmyPlacement();

  // Fresh duels only. Existing saves and larger matches use their own flow.
  UPROPERTY(EditDefaultsOnly, Category="Campaign")
  bool bUseTabletopDuel = true;

  // Optional local data-table spelling to printed territory name.
  UPROPERTY(EditDefaultsOnly, Category="Campaign")
  TMap<FString,FString> TabletopTerritoryAliases;

  static constexpr int32 StartingResources = 100;
  bool InTabletopOpening() const { return Opening != EOpening::None; }
  void ChooseFirst(ASkaldPlayerController *Caller, bool bCampaign, bool bSelf);
  bool PlaceBatch(ASkaldPlayerController *Caller, ATerritory *Territory, int32 Amount);
  void AutoPlace(ASkaldPlayerController *Caller);

  /** Populate a save game object with the current match state. */
  UFUNCTION(BlueprintCallable, Category = "SaveGame")
  void FillSaveGame(USkaldSaveGame *SaveGameObject) const;

  /** Restore match state from a previously loaded save game. */
  void ApplyLoadedGame(USkaldSaveGame *LoadedGame);

  /** Check if only one player remains and handle victory. */
  UFUNCTION(BlueprintCallable, Category = "GameMode")
  void CheckVictoryConditions();

  /** Event fired when a winner has been determined. */
  UPROPERTY(BlueprintAssignable, Category = "GameMode")
  FSkaldGameOver OnGameOver;

  /** Retrieve the active turn manager controlling turn order. */
  UFUNCTION(BlueprintCallable, BlueprintPure, Category = "GameMode")
  ATurnManager *GetTurnManager() const { return TurnManager; }

  /** Retrieve read-only player data snapshots for external systems. */
  const TArray<FS_PlayerData> &GetPlayerDataSnapshots() const {
    return PlayerDataArray;
  }

  /** Whether the world has already been initialised. */
  bool IsWorldInitialized() const { return bWorldInitialized; }

  /** Whether the game is waiting on players to roll strategic initiative. */
  bool IsAwaitingStrategicInitiative() const {
    return bAwaitingStrategicInitiativeInput;
  }

  /** Handle a player confirming their name and faction selection. */
  void HandlePlayerLockedIn(ASkaldPlayerState *PS);

  /** Initiate pre-battle fighter selection for both sides. */
  UFUNCTION(BlueprintCallable, Category="Skald|Battle")
  void BeginPreBattleSelection(ASkaldPlayerState* AttackerPS, ASkaldPlayerState* DefenderPS,
                               int32 AttackerBudget, int32 DefenderBudget);

public:
  // Manager instance created at runtime and owned by the GameMode
  UPROPERTY(Transient)
  UGridBattleManager* BattleManager = nullptr;

  // Optional override class (else uses UGridBattleManager::StaticClass())
  UPROPERTY(EditDefaultsOnly, Category="Battle")
  TSubclassOf<UGridBattleManager> BattleManagerClass = UGridBattleManager::StaticClass();

protected:
  virtual void BeginPlay() override;

  UFUNCTION()
  void HandleBattleEnded(ESkaldFaction Winner, int32 AttackerCasualties, int32 DefenderCasualties);

  /** Class used when spawning the runtime turn manager. */
  UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GameMode")
  TSubclassOf<ATurnManager> TurnManagerClass;

  /** Handles turn sequencing for the match. */
  UPROPERTY(BlueprintReadOnly, Category = "GameMode")
  ATurnManager *TurnManager;

  /** Holds all territory actors for the current map. */
  UPROPERTY(BlueprintReadOnly, Category = "GameMode")
  AWorldMap *WorldMap;

  /** Data describing each player in the match. */
  UPROPERTY(BlueprintReadOnly, Category = "Players")
  TArray<FS_PlayerData> PlayerDataArray;

  /** Minimum number of players required to start the match. */
  UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Players",
            meta = (ClampMin = "1"))
  int32 MinPlayerCount = 1;

  /** Controller class used when spawning AI players. */
  UPROPERTY(EditDefaultsOnly, Category = "Players")
  TSubclassOf<APlayerController> AIControllerClass;

  /** All siege equipment constructed on the map. */
  UPROPERTY(BlueprintReadOnly, Category = "Siege")
  TArray<FS_Siege> SiegePool;

  /** Next unique identifier for siege equipment. */
  int32 NextSiegeID = 1;

  /**
   * Setup initial territories, armies, and initiative.
   * Returns true if the world was successfully initialised with at least one
   * player present.
   */
  UFUNCTION(BlueprintCallable, Category = "GameMode")
  bool InitializeWorld();

  /** Allow players to position initial armies based on initiative. */
  UFUNCTION(BlueprintCallable, Category = "GameMode")
  void BeginArmyPlacementPhase();

  /** Notified by AI controllers once their animated placement turn finishes. */
  void HandleAIArmyPlacementSetupComplete(ASkaldAIController *AIController);

public:
  /** Build siege equipment during the engineering phase. */
  UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Siege")
  int32 BuildSiegeAtTerritory(int32 TerritoryID, ESiegeWeapon Type);

  int32 BuildSiegeForPlayer(ASkaldPlayerController *Requester, int32 TerritoryID,
                            ESiegeWeapon Type, FString &OutError);
  bool DigTreasureForPlayer(ASkaldPlayerController *Requester, int32 TerritoryID,
                            FString &OutError);
  bool ApplyCapitalEngineering(ASkaldPlayerController *Requester, int32 TerritoryID,
                               uint8 UpgradeType, FString &OutError);

  /** Consume a built siege from a territory for an attack. */
  UFUNCTION(BlueprintCallable, Category = "Siege")
  int32 ConsumeSiege(int32 TerritoryID);

  /** Update cached player resource values. */
  void UpdatePlayerResources(ASkaldPlayerState *Player);

  /** Attempt to initialise the world and start the game flow. */
  virtual void TryInitializeWorldAndStart();

  /** Record that a controller has confirmed the strategic initiative roll. */
  void ConfirmStrategicInitiativeRoll(ASkaldPlayerController *Controller);

protected:
  /** Timer used to retry initialization until readiness checks pass. */
  FTimerHandle RetryInitTimerHandle;

  /** Tracks whether turns have already begun to avoid duplicates. */
  bool bTurnsStarted;

  /** Whether the world has been initialized and territories assigned. */
  bool bWorldInitialized;

private:
  void CheckVictoryConditionsAfterAbandonment();
  void FinishMatch(ASkaldGameState &State, ASkaldPlayerState *Winner);
  /** Attempt to resolve the world map actor, retrying until it becomes available. */
  bool CanAdvanceWorldInitialization() const;
  ATerritory *ValidateStrategicTerritoryCommand(ASkaldPlayerController *Requester,
      int32 TerritoryID, ETurnPhase Phase, FString &OutError);


  void RequestWorldMapRetry();

  /** Find the world map actor if available. */
  bool TryResolveWorldMap();

  /** Callback used to poll for the world map actor while it is still spawning. */
  void HandleWorldMapRetry();

  /** Timer handle used while polling for a world map actor. */
  FTimerHandle WorldMapRetryHandle;

  /** Timer that triggers auto-start of the turn sequence. */
  FTimerHandle StartGameTimerHandle;

  /** Flag to avoid spawning AI players multiple times. */
  bool bAIPlayersSpawned;

  /** Whether an overworld snapshot should be captured after world init completes. */
  bool bPendingInitialSnapshot = false;

  /** Controllers whose PlayerState is not yet valid, queued for retry. */
  TArray<ASkaldPlayerController *> PendingControllers;

  /** Index of the controller currently placing armies. */
  int32 PlacementIndex = 0;

  enum class EOpening : uint8 { None, Deal, DeploymentRoll, DeploymentChoice, Placement, CampaignRoll, CampaignChoice, InvalidMap, Interrupted };
  EOpening Opening = EOpening::None;
  TWeakObjectPtr<ASkaldPlayerController> ChoosingPlayer;
  TWeakObjectPtr<ASkaldPlayerController> PlacingPlayer;
  FTimerHandle OpeningTimer;
  bool DealTabletop();
  void ResolveOpeningChoice();
  void PromptOpeningChoice();
  void BeginBatch(ASkaldPlayerController *Player);
  void PlaceComputerBatch();
  TSet<TWeakObjectPtr<ASkaldPlayerController>> AutoPlacing;
  void FinishBatches();

  /** Controller that opened army placement with the highest initiative roll. */
  TWeakObjectPtr<ASkaldPlayerController> ArmyPlacementLeader;

  /** Delay handle used to let HUDs update before the next placement turn. */
  FTimerHandle ArmyPlacementAutoAdvanceHandle;

  /** Failsafe to ensure AI army placement advances the phase. */
  FTimerHandle ArmyPlacementFailsafeHandle;

  /** Retry handle used when army placement starts before all controllers register. */
  FTimerHandle ArmyPlacementStartupRetryHandle;

  /** Guard to avoid logging the failsafe warning multiple times. */
  bool bArmyPlacementFailsafeTriggered = false;

  /** Tracks which AI controller is currently animating their placement turn. */
  TWeakObjectPtr<ASkaldAIController> PendingArmyPlacementAIController;

  /** Register a newly connected player and update player data. */
  void RegisterPlayer(ASkaldPlayerController *PC);

  /** Populate remaining slots with AI players in singleplayer. */
  void PopulateAIPlayers();

  /** Notify HUDs of the current player roster. */
  void RefreshHUDs();

  /** Remove invalid player states before re-registering controllers. */
  void CleanupStalePlayerStates();

  /** Ensure player IDs remain contiguous after roster mutations. */
  void NormalizePlayerStateIds();

  /** Callback fired by the failsafe timer if the AI does not advance. */
  void HandleArmyPlacementFailsafe();

  /** Triggered after a brief delay to advance to the next placement turn. */
  void HandleArmyPlacementAutoAdvance();

  /** Execute the shared cleanup logic after an AI finishes placing units. */
  void FinalizeAIArmyPlacementTurn(ASkaldPlayerState *PlayerState);

  /** Determines whether the current environment supports animated AI placement. */
  bool CanAnimateArmyPlacement() const;

  /** Ensure a turn manager exists, spawning or reusing one as required. */
  ATurnManager *ResolveTurnManager();

  /** Determine how many controllers should participate in army placement. */
  int32 ResolveExpectedControllerCount() const;

  /** Prompt players to roll strategic initiative before world initialization. */
  void BeginStrategicInitiativePhase();

  /** Remove stale or disconnecting players from the pending confirmation set. */
  void RemovePendingStrategicInitiativePlayer(ASkaldPlayerState *PlayerState);

  /** Strip invalid weak pointers left behind after controller teardown. */
  void PrunePendingStrategicInitiativePlayers();

  /** Remove players from the resolution tracking set once their roll finishes. */
  void RemovePendingStrategicInitiativeResolutionPlayer(ASkaldPlayerState *PlayerState);

  /** Strip invalid resolution pointers before evaluating completion. */
  void PrunePendingStrategicInitiativeResolutionPlayers();

  /** Re-evaluate the initiative phase after the pending set mutates. */
  void HandlePendingStrategicInitiativeUpdate();

  /** Finalise the initiative phase once all confirmations arrive. */
  void ResolveStrategicInitiativePhase();

  /** Dispatch initiative results to the appropriate controller. */
  void NotifyStrategicInitiativeRoll(ASkaldPlayerController *Controller,
                                     int32 RoundNumber, int32 RollValue,
                                     bool bWonInitiative);

  /** Begin a dice roll for the supplied player if possible. */
  bool StartStrategicInitiativeRoll(ASkaldPlayerState *PlayerState,
                                    bool bUsePlayerTint);

  /** True when the provided player already has a roll awaiting completion. */
  bool IsStrategicInitiativeRollPending(
      const ASkaldPlayerState *PlayerState) const;

  /** Queue the AI to roll initiative after a short delay. */
  void ScheduleNextStrategicInitiativeAIRoll();

  /** Perform the next queued AI initiative roll. */
  void PerformStrategicInitiativeAIRoll(
      TWeakObjectPtr<ASkaldPlayerState> PlayerState);

  void EnsureStrategicInitiativeDiceBinding();
  USkaldDiceManager *ResolveDiceManager();

  UFUNCTION()
  void HandleStrategicInitiativeDiceCompleted(const FGuid &RollId,
                                              const TArray<int32> &Results);

  int32 ResolveStrategicInitiativeResult(const TArray<int32> &Results);

  /** Perform any deferred work that must happen once the overworld is ready. */
  void HandleWorldInitializationComplete();

  /** Track players still needing to confirm the initiative roll. */
  TSet<TWeakObjectPtr<ASkaldPlayerState>> PendingStrategicInitiativePlayers;

  /** Track all players whose initiative results have not been resolved. */
  TSet<TWeakObjectPtr<ASkaldPlayerState>>
      PendingStrategicInitiativeResolutionPlayers;

  /** AI players that still need to roll initiative this phase. */
  TArray<TWeakObjectPtr<ASkaldPlayerState>> PendingStrategicInitiativeAIPlayers;

  /** Whether the game is waiting for players to trigger the initiative roll. */
  bool bAwaitingStrategicInitiativeInput = false;

  /** Whether the strategic initiative prompt has been shown this cycle. */
  bool bStrategicInitiativePromptIssued = false;

  /** Delay before the AI rolls its strategic initiative die. */
  float StrategicInitiativeAIRollDelay = 1.f;

  /** Timer used to stagger AI initiative rolls after the player. */
  FTimerHandle StrategicInitiativeAIRollHandle;

  /** Cached dice subsystem used for strategic initiative rolls. */
  TWeakObjectPtr<USkaldDiceManager> CachedDiceManager;

  /** Active dice rolls awaiting completion for strategic initiative. */
  TMap<FGuid, TWeakObjectPtr<ASkaldPlayerState>> PendingStrategicInitiativeRolls;

  /** Current strategic initiative round, including tie-breaking rerolls. */
  int32 StrategicInitiativeRound = 0;

  /** Round number assigned to each player for strategic initiative displays. */
  TMap<const ASkaldPlayerState *, int32> StrategicInitiativeRoundByPlayer;
};
