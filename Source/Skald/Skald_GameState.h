#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GridBattleManager.h" // for FFighterDefinition (ensure it’s a USTRUCT)
#include "SkaldTypes.h"
#include "TimerManager.h"
#include "Skald_GameState.generated.h"

class ASkaldPlayerState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FSkaldPlayersUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSkaldTurnIndexChanged, int32, NewTurnIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSkaldActivePlayerChanged, int32, NewActivePlayerId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FFighterRosterUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FSkaldBattleRoundUpdated, int32, RoundNumber, ESkaldFaction,
                                             InitiativeWinner, int32, AttackerActivations, int32, DefenderActivations,
                                             bool, bIsAttackerTurn);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FSkaldBattleEntriesUpdated);

UENUM(BlueprintType)
enum class EBattlePhase : uint8
{
    None,
    FighterSelection,
    Deploy,
    // Additional phases can be added here as the flow expands
};

/**
 * Stores information about players and the current turn.
 */
UCLASS(Blueprintable, BlueprintType)
class SKALD_API ASkaldGameState : public AGameStateBase
{
    GENERATED_BODY()

public:
    ASkaldGameState();
    UPROPERTY(Replicated)
    int32 ArtifactPlanning = 0; // attacker=1, defender=2
    UPROPERTY(Replicated)
    int32 ArtifactReserve = 0;
    UPROPERTY(Replicated)
    int32 ArtifactSpent = 0;
    UPROPERTY(Replicated)
    int32 ArtifactDrops = 0;
    UPROPERTY(Replicated)
    int32 RetreatPointsUsed = 0;
    UPROPERTY(Replicated)
    TArray<FIntPoint> ArtifactCells;
    UPROPERTY(Replicated)
    bool bSuppressArtifacts = false;
    UPROPERTY(Replicated)
    int32 BattleFate = 0;
    UPROPERTY(Replicated)
    FString ArtifactNotice;
    void BeginArtifactPlanning(const FS_BattlePayload& Payload);
    void FinishArtifactPlanning();
    void DropArtifacts(AFighterPawn* Carrier);
    FTimerHandle ArtifactDeadline;

    /** List of players participating in the match. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Players, Category="GameState")
    TArray<ASkaldPlayerState*> Players;

    UPROPERTY(ReplicatedUsing=OnRep_BattlePhase)
    EBattlePhase BattlePhase = EBattlePhase::None;

    /** Broadcast whenever the player list changes. */
    UPROPERTY(BlueprintAssignable, Category="GameState|Events")
    FSkaldPlayersUpdated OnPlayersUpdated;

    /** Broadcast when the active turn index changes (client & server). */
    UPROPERTY(BlueprintAssignable, Category="GameState|Events")
    FSkaldTurnIndexChanged OnTurnIndexChanged;

    /** Replicated roster of all fighters available in the lobby. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_FighterRoster, Category="GameState|Fighters")
    TArray<FFighterDefinition> FighterRoster;

    /** Broadcast whenever FighterRoster replicates/changes. */
    UPROPERTY(BlueprintAssignable, Category="GameState|Events")
    FFighterRosterUpdated OnFighterRosterUpdated;

    /** Broadcast when battle participants replicate/change. */
    UPROPERTY(BlueprintAssignable, Category="GameState|Events")
    FSkaldBattleEntriesUpdated OnBattleEntriesUpdated;

    /** Cached snapshot of the pending battle readiness state. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_PendingBattleReady,
              Category="GameState|Battle")
    FSkaldBattleReadyState PendingBattleReadyState;

    /** Replicated view of the active battle payload. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattlePayload, Category="GameState|Battle")
    FS_BattlePayload ActiveBattlePayload;

    /** Replicated list of participants travelling into the battle. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleParticipants, Category="GameState|Battle")
    TArray<FBattlePlayerEntry> BattleParticipants;

    /** Current grid-battle round number (replicated for clients without a battle manager). */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleRoundState, Category="GameState|Battle")
    int32 CurrentBattleRound = 0;

    /** Winner of the most recent initiative roll. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleRoundState, Category="GameState|Battle")
    ESkaldFaction BattleInitiativeWinner = ESkaldFaction::None;

    /** Remaining attacker activations for the current round. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleRoundState, Category="GameState|Battle")
    int32 RemainingAttackerActivations = 0;

    /** Remaining defender activations for the current round. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleRoundState, Category="GameState|Battle")
    int32 RemainingDefenderActivations = 0;

    /** Whether attackers currently have priority to activate a fighter. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleRoundState, Category="GameState|Battle")
    bool bBattleAttackerTurn = true;

    // ---- Battle Summary (replicated) ----
    /** Winner of the last completed battle. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleSummary, Category="GameState|Battle")
    ESkaldFaction LastBattleWinner = ESkaldFaction::None;

    /** Total attacker casualties (army cost) from the last battle. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleSummary, Category="GameState|Battle")
    int32 LastAttackerCasualties = 0;

    /** Total defender casualties (army cost) from the last battle. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_BattleSummary, Category="GameState|Battle")
    int32 LastDefenderCasualties = 0;

    /** Notifies clients when the summary changes. */
    UPROPERTY(BlueprintAssignable, Category="GameState|Events")
    FSkaldPlayersUpdated OnBattleSummaryUpdated;

    /** Index of the player whose turn is active. */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_CurrentTurnIndex, Category="GameState")
    int32 CurrentTurnIndex;

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    virtual void AddPlayerState(APlayerState* PlayerState) override;
    virtual void RemovePlayerState(APlayerState* PlayerState) override;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState")
    ASkaldPlayerState* GetCurrentPlayer() const;

    /** Retrieve a player state by its turn index using the stable roster. */
    ASkaldPlayerState* GetPlayerAtTurnIndex(int32 Index) const;

    /** Find the turn index for a given stable player identifier. */
    int32 FindTurnIndexForStableId(int32 StableId) const;

    /** Retrieve a player state by its PlayerID. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState")
    ASkaldPlayerState* GetPlayerById(int32 PlayerID) const;

    /**
     * Locate a player state by its stable (persistent across travel) id.
     */
    ASkaldPlayerState* GetPlayerByStableId(int32 StableId) const;

    /** Server API to set/update roster. */
    UFUNCTION(Server, Reliable)
    void ServerSetFighterRoster(const TArray<FFighterDefinition>& InRoster);

    void SetBattlePhase(EBattlePhase NewPhase);

    /** Getter for BP/UI */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Fighters")
    const TArray<FFighterDefinition>& GetFighterRoster() const { return FighterRoster; }

    /**
     * Manual trigger for broadcasting battle summary updates on the server.
     * Calls the OnRep handler so server-side UI can refresh immediately.
     */
    void NotifyBattleSummaryChanged();

    /** Server-only helper to update the replicated pending battle readiness. */
    void SetPendingBattleReady(const FSkaldBattleReadyState& NewState);

    /** Returns true when all human-controlled parties have readied up. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    bool AreAllRequiredPartiesReady() const;

    /** Accessor for replicated pending battle readiness state. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    const FSkaldBattleReadyState& GetPendingBattleReady() const
    {
        return PendingBattleReadyState;
    }

    /** Accessor for the replicated battle payload. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    const FS_BattlePayload& GetActiveBattlePayload() const { return ActiveBattlePayload; }

    /** Replicated participant list for UI binding. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    const TArray<FBattlePlayerEntry>& GetBattleEntries() const { return BattleParticipants; }

    /** Update the replicated battle payload on the server. */
    void SetActiveBattlePayload(const FS_BattlePayload& Payload);

    /** Add/update a participant entry on the server. */
    void UpsertBattleEntry(const FBattlePlayerEntry& Entry);

    /** Clear the replicated battle participants prior to repopulation. */
    void ResetBattleParticipants();

    /** Get a participant entry for a specific player. */
    bool GetBattleEntryForPlayer(int32 PlayerId, FBattlePlayerEntry& OutEntry) const;

    /** Server-only helper used by the battle manager to update round data. */
    void SetBattleRoundState(int32 RoundNumber, ESkaldFaction InitiativeWinner, int32 AttackerActivations,
                             int32 DefenderActivations, bool bIsAttackerTurn);

    /** Access the current replicated grid-battle round number. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    int32 GetReplicatedBattleRound() const { return CurrentBattleRound; }

    /** Returns the faction that won the most recent initiative roll. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    ESkaldFaction GetBattleInitiativeWinner() const { return BattleInitiativeWinner; }

    /** True when the attackers currently have the next activation. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    bool IsBattleAttackerTurn() const { return bBattleAttackerTurn; }

    /** Number of remaining activations for the requested side. */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="GameState|Battle")
    int32 GetRemainingActivations(bool bForAttackers) const;

    /** Request a short-lived global slowdown for cinematic feedback. */
    void RequestTransientSlowdown(float TargetDilation, float DurationSeconds);

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
    UFUNCTION()
    void OnRep_Players();

    /**
     * When the replicated player roster changes, prompt every controller to
     * rebuild HUD/turn ownership locally so clients don't rely on host-driven
     * turn-start RPCs.
     */
    void RefreshControllersFromPlayers();

    UFUNCTION()
    void OnRep_BattlePhase();

    UFUNCTION()
    void OnRep_BattlePayload();

    UFUNCTION()
    void OnRep_BattleParticipants();

    UFUNCTION()
    void OnRep_CurrentTurnIndex();

    UFUNCTION()
    void OnRep_FighterRoster();

    UFUNCTION()
    void OnRep_BattleSummary();

    UFUNCTION()
    void OnRep_PendingBattleReady();

    UFUNCTION()
    void OnRep_BattleRoundState();

    /** Keep CurrentTurnIndex in bounds after roster changes. */
    void ClampTurnIndex();

    /** Update ActivePlayerId to mirror the replicated turn owner. */
    void SyncActivePlayerFromIndex();

    /** Keep Players unique & stably ordered by PlayerId. */
    void SortAndDedupPlayers();

    void HandleTimeDilationReset();

    FTimerHandle TimeDilationResetHandle;
    float OriginalTimeDilation = 1.f;
    float ActiveTimeDilation = 1.f;
    bool bTimeDilationRequestActive = false;

public:
    /** Broadcast whenever the replicated battle round state changes. */
    UPROPERTY(BlueprintAssignable, Category="GameState|Events")
    FSkaldBattleRoundUpdated OnBattleRoundUpdated;

    /** PlayerId for the controller that currently owns the turn (replicated). */
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_ActivePlayerId, Category="GameState|Turn")
    int32 ActivePlayerId = INDEX_NONE;

    /** Server initiative order, independent of PlayerArray join order. */
    UPROPERTY(Replicated, BlueprintReadOnly, Category="GameState|Turn")
    TArray<int32> OverviewTurnOrder;

    /** The authoritative strategic turn counter, independent of seat index. */
    UPROPERTY(Replicated, BlueprintReadOnly, Category="GameState|Turn")
    int32 OverviewTurnNumber = 1;

    UFUNCTION(NetMulticast, Reliable)
    void MulticastOverviewMove(const FString &FromName, const FString &ToName, int32 Units);

    UPROPERTY(BlueprintReadOnly, Replicated, Category="GameState|Match")
    int32 MatchWinnerId = INDEX_NONE;

    // INDEX_NONE is unresolved, zero is a draw, and positive IDs identify winners.
    bool HasTerminalMatchResult() const { return MatchWinnerId >= 0; }


    /** Broadcast whenever ActivePlayerId changes (server + clients). */
    UPROPERTY(BlueprintAssignable, Category="GameState|Events")
    FSkaldActivePlayerChanged OnActivePlayerChanged;

    /** RepNotify for ActivePlayerId. */
    UFUNCTION()
    void OnRep_ActivePlayerId();

    /** Update ActivePlayerId and broadcast to listeners. */
    void SetActivePlayerId(int32 NewActivePlayerId);
};

