#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DiceRollConfig.h"
#include "TimerManager.h"
#include "SkaldDiceManager.generated.h"

class ADiceRollArena;
class ASkaldDiceD6;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDiceRollStarted, const FGuid&, RollId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDiceInterimUpdate, const FGuid&, RollId, float, Elapsed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDiceRollCompleted, const FGuid&, RollId, const TArray<int32>&, Results);

UCLASS()
class SKALDDICE_API USkaldDiceManager : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    bool HasActiveRolls() const { return !ActiveRolls.IsEmpty(); }

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    void ResetMatchRolls();

    UPROPERTY(BlueprintAssignable, Category = "Dice")
    FOnDiceRollStarted OnDiceRollStarted;

    UPROPERTY(BlueprintAssignable, Category = "Dice")
    FOnDiceInterimUpdate OnDiceInterimUpdate;

    UPROPERTY(BlueprintAssignable, Category = "Dice")
    FOnDiceRollCompleted OnDiceRollCompleted;

    UFUNCTION(BlueprintCallable, Category = "Dice")
    FGuid RollDice_D6(int32 NumPlayerDice, int32 NumEnemyDice, bool bForInitiative,
        FLinearColor PlayerColor = FLinearColor::Transparent,
        FLinearColor EnemyColor = FLinearColor::Transparent,
        FGuid OverrideRollId = FGuid());

    using FSendRollSnapshot = TFunction<void(const TArray<FTransform>&, const TArray<int32>&)>;
    FGuid StartAuthoritativeRoll(int32 PlayerDice, int32 EnemyDice, bool bForInitiative,
        FLinearColor PlayerColor, FLinearColor EnemyColor, const FGuid& RollId,
        FSendRollSnapshot SendSnapshot);
    bool GetRollPoses(const FGuid& RollId, TArray<FTransform>& Poses) const;
    void StartRemoteRoll(const FGuid& RollId, int32 PlayerDice, int32 EnemyDice,
        bool bForInitiative, FLinearColor PlayerColor, FLinearColor EnemyColor,
        const TArray<FTransform>& InitialPoses);
    void UpdateRemoteRoll(const FGuid& RollId, const TArray<FTransform>& Poses);
    void FinishRemoteRoll(const FGuid& RollId, const TArray<FTransform>& Poses,
        const TArray<int32>& Results);

    /** Returns whether a given roll is still tracked by the dice manager. */
    bool IsRollActive(const FGuid& RollId) const;

    /** Returns whether a given roll spawned physical dice actors. */
    bool DidRollUsePhysicalDice(const FGuid& RollId) const;

    /** Read-only handles to the current simulation for local HUD capture. */
    bool GetRollScene(const FGuid& Id, TArray<AActor*>& Actors, FVector& Extent,
                      bool& bInitiative) const;

    /**
     * Schedule authoritative roll callbacks for results rendered elsewhere.
     * This intentionally does not spawn an arena or dice actors.
     */
    FGuid PlayScriptedRollWithoutPresentation(const TArray<int32>& PlayerResults,
        const TArray<int32>& EnemyResults, bool bForInitiative,
        float DurationOverride = -1.f, const FGuid& ForcedRollId = FGuid());

    UFUNCTION(BlueprintCallable, Category = "Dice")
    void SetConfig(UDiceRollConfig* InConfig);

    UFUNCTION(BlueprintCallable, Category = "Dice")
    TArray<int32> RollDiceBlocking_D6(int32 NumDice);

    /**
     * Hold initiative dice on screen until an explicit release call arrives.
     * While active, subsequent initiative rolls reuse the same arena so the
     * presentation stays continuous across multiple participants.
     */
    void SetHoldInitiativeDice(bool bHold);

    /** Release any initiative dice that are currently being held. */
    void ReleaseHeldInitiativeDice();

    /**
     * Schedule a dice roll presentation using precomputed results.
     *
     * @param PlayerResults Results that should be tinted for the local player.
     * @param EnemyResults Results that should be tinted for the opposing side.
     * @param bForInitiative Whether this scripted roll represents an initiative comparison.
     * @param DurationOverride Optional fixed duration for the presentation. Negative values use config timing.
     * @param ForcedRollId Optional roll identifier to reuse (e.g., from server authoritative flow).
     */
    UFUNCTION(BlueprintCallable, Category = "Dice")
    FGuid PlayScriptedRoll(const TArray<int32>& PlayerResults, const TArray<int32>& EnemyResults,
        bool bForInitiative, float DurationOverride = -1.f,
        FLinearColor PlayerColor = FLinearColor::Transparent,
        FLinearColor EnemyColor = FLinearColor::Transparent,
        const FGuid& ForcedRollId = FGuid());

    /** Returns the duration before arena and dice are fully cleaned up. */
    float GetCleanupDelay() const;

protected:
    UPROPERTY(Transient)
    TObjectPtr<UDiceRollConfig> Config;

private:
    friend class FSkaldLateRemoteDiceTest;

    struct FActiveRoll
    {
        FGuid RollId;
        TWeakObjectPtr<UWorld> World;
        int32 TotalDice = 0;
        int32 PlayerDice = 0;
        int32 EnemyDice = 0;
        float StartTime = 0.f;
        float Duration = 0.f;
        FTimerHandle CompletionTimerHandle;
        FTimerHandle UpdateTimerHandle;
        bool bRemotePresentation = false;
        bool bFinalReceived = false;
        int32 PhysicalRetries = 0;
        float ThrowStarted = 0.f;
        FSendRollSnapshot SendSnapshot;
        bool bIsInitiative = false;
        bool bSpawnedPhysicalDice = false;
        TArray<int32> ScriptedResults;
        TWeakObjectPtr<ADiceRollArena> Arena;
        FLinearColor PlayerColor = FLinearColor::Transparent;
        FLinearColor EnemyColor = FLinearColor::Transparent;

        struct FDieState
        {
            TWeakObjectPtr<ASkaldDiceD6> Actor;
            int32 ResolvedValue = INDEX_NONE;
        };

        TArray<FDieState> Dice;
    };

    FRandomStream DeterministicStream;
    FRandomStream LaunchStream;
    bool bDeterministic = false;

    FActiveRoll& AddRoll(int32 PlayerDice, int32 EnemyDice, float Duration, const FGuid& RollId,
        bool bForInitiative, FLinearColor PlayerColor, FLinearColor EnemyColor);
    void CompleteRoll(FGuid RollId);
    void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
    void BroadcastInterim(FGuid RollId);
    bool SpawnPhysicalRoll(FActiveRoll& Roll);
    void LaunchDie(ASkaldDiceD6& Die, const ADiceRollArena& Arena);
    void PollPhysicalRoll(FGuid RollId, FActiveRoll& Roll, float Now);
    void ApplyRemotePoses(FActiveRoll& Roll, const TArray<FTransform>& Poses, bool bImmediate);
    bool HasTrackedRoll(const FGuid& RollId) const;
    void CleanupRollActors(FActiveRoll& Roll);
    void QueueDeferredInitiativeCleanup(FActiveRoll& Roll);
    void FinalizeDeferredInitiativeCleanup();
    bool ShouldReuseInitiativeArena() const;
    ADiceRollArena* ResolveInitiativeArenaForRoll(FActiveRoll& Roll);

    TMap<FGuid, FActiveRoll> ActiveRolls;
    TArray<FGuid> RecentlyCompletedRolls;
    TMap<FGuid, int32> ExpiredRemoteRollDiceCounts;
    // A completed roll may still have a physical arena during its cleanup delay.
    TArray<TWeakObjectPtr<ADiceRollArena>> PresentationArenas;

    struct FDeferredInitiativeCleanup
    {
        TArray<TWeakObjectPtr<ASkaldDiceD6>> Dice;
        TWeakObjectPtr<ADiceRollArena> Arena;
        float DiceLifeSpan = 0.f;
        float ArenaLifeSpan = 0.f;
    };

    bool bHoldInitiativeDiceUntilRelease = false;
    TWeakObjectPtr<ADiceRollArena> SharedInitiativeArena;
    TMap<FGuid, FDeferredInitiativeCleanup> DeferredInitiativeCleanups;

    TArray<int32> GenerateResults(int32 TotalDice);
};
