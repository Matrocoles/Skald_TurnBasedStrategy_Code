#include "Skald_GameState.h"
#include "UI/SkaldMainHUDWidget.h"
#include "Skald_PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "HAL/PlatformTime.h"
#include "Skald_PlayerController.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "SkaldLogging.h"
#include "Skald_GameInstance.h"
#include "Skald_AIController.h"

namespace
{
bool ShouldProcessLocalBattleUIController(const ASkaldPlayerController* PC)
{
    if (!PC)
    {
        return false;
    }

    const bool bIsAIController = PC->IsA<ASkaldAIController>();
    const bool bCanCreateUI = PC->CanCreateLocalUIWidget();
    const bool bShouldProcess = !bIsAIController && bCanCreateUI;

    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("ShouldProcessLocalBattleUIController: Controller=%s Class=%s IsAI=%d CanCreateLocalUI=%d Result=%d"),
           *PC->GetName(), *GetNameSafe(PC->GetClass()), bIsAIController ? 1 : 0,
           bCanCreateUI ? 1 : 0, bShouldProcess ? 1 : 0);

    return bShouldProcess;
}
}

ASkaldGameState::ASkaldGameState()
    : CurrentTurnIndex(0)
{
}

void ASkaldGameState::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(ASkaldGameState, Players);
    DOREPLIFETIME(ASkaldGameState, CurrentTurnIndex);
    DOREPLIFETIME(ASkaldGameState, FighterRoster); // NEW
    DOREPLIFETIME(ASkaldGameState, LastBattleWinner);
    DOREPLIFETIME(ASkaldGameState, LastAttackerCasualties);
    DOREPLIFETIME(ASkaldGameState, LastDefenderCasualties);
    DOREPLIFETIME(ASkaldGameState, BattlePhase);
    DOREPLIFETIME(ASkaldGameState, ArtifactPlanning);
    DOREPLIFETIME(ASkaldGameState, ArtifactReserve);
    DOREPLIFETIME(ASkaldGameState, ArtifactSpent);
    DOREPLIFETIME(ASkaldGameState, ArtifactDrops);
    DOREPLIFETIME(ASkaldGameState, RetreatPointsUsed);
    DOREPLIFETIME(ASkaldGameState, ArtifactCells);
    DOREPLIFETIME(ASkaldGameState, bSuppressArtifacts);
    DOREPLIFETIME(ASkaldGameState, BattleFate);
    DOREPLIFETIME(ASkaldGameState, ArtifactNotice);
    DOREPLIFETIME(ASkaldGameState, PendingBattleReadyState);
    DOREPLIFETIME(ASkaldGameState, ActiveBattlePayload);
    DOREPLIFETIME(ASkaldGameState, BattleParticipants);
    DOREPLIFETIME(ASkaldGameState, CurrentBattleRound);
    DOREPLIFETIME(ASkaldGameState, BattleInitiativeWinner);
    DOREPLIFETIME(ASkaldGameState, RemainingAttackerActivations);
    DOREPLIFETIME(ASkaldGameState, RemainingDefenderActivations);
    DOREPLIFETIME(ASkaldGameState, bBattleAttackerTurn);
    DOREPLIFETIME(ASkaldGameState, ActivePlayerId);
    DOREPLIFETIME(ASkaldGameState, OverviewTurnOrder);
    DOREPLIFETIME(ASkaldGameState, OverviewTurnNumber);
    DOREPLIFETIME(ASkaldGameState, MatchWinnerId);
}

void ASkaldGameState::AddPlayerState(APlayerState* PlayerState)
{
    Super::AddPlayerState(PlayerState);

    if (ASkaldPlayerState* SkaldPlayer = Cast<ASkaldPlayerState>(PlayerState))
    {
        // Avoid duplicates
        if (!Players.Contains(SkaldPlayer))
        {
            Players.Add(SkaldPlayer);
            SortAndDedupPlayers();
            ClampTurnIndex();
            SyncActivePlayerFromIndex();
            OnPlayersUpdated.Broadcast();
            RefreshControllersFromPlayers();
        }
    }
}

void ASkaldGameState::RemovePlayerState(APlayerState* PlayerState)
{
    Super::RemovePlayerState(PlayerState);

    if (ASkaldPlayerState* SkaldPlayer = Cast<ASkaldPlayerState>(PlayerState))
    {
        const int32 RemovedIndex = Players.IndexOfByKey(SkaldPlayer);
        if (RemovedIndex != INDEX_NONE)
        {
            Players.RemoveAt(RemovedIndex);
            ClampTurnIndex();
            SyncActivePlayerFromIndex();
            OnPlayersUpdated.Broadcast();
            // Also notify turn change if index moved
            OnTurnIndexChanged.Broadcast(CurrentTurnIndex);
            RefreshControllersFromPlayers();
        }
    }
}

ASkaldPlayerState* ASkaldGameState::GetCurrentPlayer() const
{
    return GetPlayerAtTurnIndex(CurrentTurnIndex);
}

ASkaldPlayerState* ASkaldGameState::GetPlayerAtTurnIndex(int32 Index) const
{
    if (!Players.IsValidIndex(Index))
    {
        return nullptr;
    }

    return Players[Index];
}

int32 ASkaldGameState::FindTurnIndexForStableId(int32 StableId) const
{
    if (StableId == INDEX_NONE)
    {
        return INDEX_NONE;
    }

    for (int32 Index = 0; Index < Players.Num(); ++Index)
    {
        if (const ASkaldPlayerState* PS = Players[Index])
        {
            if (PS->GetStablePlayerId() == StableId)
            {
                return Index;
            }
        }
    }

    return INDEX_NONE;
}

ASkaldPlayerState* ASkaldGameState::GetPlayerById(int32 PlayerID) const
{
    for (ASkaldPlayerState* PS : Players)
    {
        if (PS && PS->GetPlayerId() == PlayerID)
        {
            return PS;
        }
    }
    return nullptr;
}

ASkaldPlayerState* ASkaldGameState::GetPlayerByStableId(int32 StableId) const
{
    if (StableId == INDEX_NONE)
    {
        return nullptr;
    }

    for (ASkaldPlayerState* PS : Players)
    {
        if (PS && PS->GetStablePlayerId() == StableId)
        {
            return PS;
        }
    }

    return nullptr;
}

void ASkaldGameState::OnRep_Players()
{
    SortAndDedupPlayers();
    ClampTurnIndex();
    SyncActivePlayerFromIndex();
    OnPlayersUpdated.Broadcast();

    // Ensure each controller refreshes HUD IDs and local turn ownership when
    // the player roster changes (e.g., a reconnecting client), instead of
    // waiting for the next phase broadcast from the host.
    RefreshControllersFromPlayers();
}

namespace {
bool ShouldProcessUIController(const ASkaldPlayerController* PC) {
    if (!ShouldProcessLocalBattleUIController(PC)) {
      return false;
    }

    const FString ClassName = PC->GetClass() ? PC->GetClass()->GetName() : FString();
    const FString InstanceName = PC->GetName();
    if (ClassName.Contains(TEXT("AiController"), ESearchCase::IgnoreCase) ||
        ClassName.Contains(TEXT("AIController"), ESearchCase::IgnoreCase) ||
        InstanceName.Contains(TEXT("AiController"), ESearchCase::IgnoreCase) ||
        InstanceName.Contains(TEXT("AIController"), ESearchCase::IgnoreCase)) {
        return false;
    }

    return true;
}
}

void ASkaldGameState::RefreshControllersFromPlayers()
{
    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                PC->RefreshTurnDataFromState();
                PC->HandleReplicatedTurnOwnership();
            }
        }
    }
}

void ASkaldGameState::SyncActivePlayerFromIndex()
{
    ASkaldPlayerState* CurrentPS = GetCurrentPlayer();
    const int32 NewActiveId = CurrentPS ? CurrentPS->GetStablePlayerId() : INDEX_NONE;
    SetActivePlayerId(NewActiveId);
}

void ASkaldGameState::OnRep_CurrentTurnIndex()
{
    ClampTurnIndex();
    SyncActivePlayerFromIndex();
    OnTurnIndexChanged.Broadcast(CurrentTurnIndex);

    // Ensure all controllers immediately reevaluate HUD and turn ownership from
    // replicated state so clients don't rely on host-driven broadcasts for
    // turn start/phase button enablement.
    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                PC->RefreshTurnDataFromState();
                PC->HandleReplicatedTurnOwnership();
            }
        }
    }
}

void ASkaldGameState::OnRep_ActivePlayerId()
{
    UE_LOG(LogSkald, Log, TEXT("[TurnState] ActivePlayerId replicated: %d"), ActivePlayerId);
    OnActivePlayerChanged.Broadcast(ActivePlayerId);

    // Ensure all controllers (including late joiners) immediately refresh their
    // local turn ownership and HUD state from the replicated data rather than
    // relying on the host to drive UI changes.
    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                PC->RefreshTurnDataFromState();
                PC->HandleReplicatedTurnOwnership();
                PC->HandleReplicatedTurnStart();
            }
        }
    }
}

void ASkaldGameState::SetActivePlayerId(int32 NewActivePlayerId)
{
    if (ActivePlayerId == NewActivePlayerId)
    {
        return;
    }

    ActivePlayerId = NewActivePlayerId;
    UE_LOG(LogSkald, Log, TEXT("[TurnState] Active player set to %d"), ActivePlayerId);
    FString TurnRoster;
    for (APlayerState* PSBase : PlayerArray)
    {
        const ASkaldPlayerState* PS = Cast<ASkaldPlayerState>(PSBase);
        if (!PS)
        {
            continue;
        }
        TurnRoster += FString::Printf(TEXT("[Name=%s PlayerId=%d StableId=%d AI=%d] "),
                                      *PS->GetResolvedPlayerName(TEXT("SetActivePlayerId_Log")),
                                      PS->GetPlayerId(),
                                      PS->GetStablePlayerId(),
                                      PS->bIsAI ? 1 : 0);
    }
    UE_LOG(LogSkald, Log, TEXT("[StartupAudit] ActivePlayerChange ActiveId=%d Roster=%s"),
           ActivePlayerId, *TurnRoster);
    OnActivePlayerChanged.Broadcast(ActivePlayerId);

    // Listen servers won't receive OnRep callbacks, so proactively refresh
    // controller HUD/turn ownership here whenever authority updates the active
    // player. Clients will still run their replicated handler.
    if (HasAuthority())
    {
        if (UWorld* World = GetWorld())
        {
            for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
            {
                if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
                {
                    PC->RefreshTurnDataFromState();
                    PC->HandleReplicatedTurnOwnership();
                    PC->HandleReplicatedTurnStart();
                }
            }
        }
    }
}

void ASkaldGameState::OnRep_FighterRoster()
{
    OnFighterRosterUpdated.Broadcast();
}

void ASkaldGameState::NotifyBattleSummaryChanged()
{
    OnRep_BattleSummary();
}

void ASkaldGameState::SetPendingBattleReady(const FSkaldBattleReadyState& NewState)
{
    if (!HasAuthority())
    {
        UE_LOG(LogSkaldBattle, Warning,
               TEXT("SetPendingBattleReady called without authority."));
        return;
    }

    PendingBattleReadyState = NewState;

    if (UWorld* World = GetWorld())
    {
        PendingBattleReadyState.LastUpdatedTimeSeconds = World->GetTimeSeconds();
    }
    else
    {
        PendingBattleReadyState.LastUpdatedTimeSeconds = FPlatformTime::Seconds();
    }

    OnRep_PendingBattleReady();
}

void ASkaldGameState::SetBattleRoundState(int32 RoundNumber, ESkaldFaction InitiativeWinner, int32 AttackerActivations,
                                          int32 DefenderActivations, bool bIsAttackerTurn)
{
    if (!HasAuthority())
    {
        return;
    }

    bool bChanged = false;

    if (CurrentBattleRound != RoundNumber)
    {
        CurrentBattleRound = RoundNumber;
        bChanged = true;
    }

    if (BattleInitiativeWinner != InitiativeWinner)
    {
        BattleInitiativeWinner = InitiativeWinner;
        bChanged = true;
    }

    if (RemainingAttackerActivations != AttackerActivations)
    {
        RemainingAttackerActivations = AttackerActivations;
        bChanged = true;
    }

    if (RemainingDefenderActivations != DefenderActivations)
    {
        RemainingDefenderActivations = DefenderActivations;
        bChanged = true;
    }

    if (bBattleAttackerTurn != bIsAttackerTurn)
    {
        bBattleAttackerTurn = bIsAttackerTurn;
        bChanged = true;
    }

    if (bChanged)
    {
        OnRep_BattleRoundState();
    }
}

bool ASkaldGameState::AreAllRequiredPartiesReady() const
{
    const bool bAttackerReady =
        PendingBattleReadyState.AttackerPlayerID == INDEX_NONE ||
        PendingBattleReadyState.bAttackerReady;

    const bool bDefenderReady =
        PendingBattleReadyState.DefenderPlayerID == INDEX_NONE ||
        PendingBattleReadyState.bDefenderReady;

    return bAttackerReady && bDefenderReady;
}

int32 ASkaldGameState::GetRemainingActivations(bool bForAttackers) const
{
    return bForAttackers ? RemainingAttackerActivations : RemainingDefenderActivations;
}

void ASkaldGameState::OnRep_BattleSummary()
{
    OnBattleSummaryUpdated.Broadcast();
}

void ASkaldGameState::OnRep_BattlePayload()
{
    if (USkaldGameInstance* GI = GetGameInstance<USkaldGameInstance>())
    {
        GI->PendingBattle = ActiveBattlePayload;

        // Late-joining clients rebuild travel metadata from replicated payloads
        // so battle ownership and budgets are available even when the multicast
        // travel RPC was missed.
        FSkaldTravelState TravelState = GI->GetTravelState();
        bool bUpdatedTravel = false;

        if (ActiveBattlePayload.AttackerPlayerID > 0 &&
            TravelState.AttackerPlayerId != ActiveBattlePayload.AttackerPlayerID)
        {
            TravelState.AttackerPlayerId = ActiveBattlePayload.AttackerPlayerID;
            bUpdatedTravel = true;
        }

        if (ActiveBattlePayload.DefenderPlayerID > 0 &&
            TravelState.DefenderPlayerId != ActiveBattlePayload.DefenderPlayerID)
        {
            TravelState.DefenderPlayerId = ActiveBattlePayload.DefenderPlayerID;
            bUpdatedTravel = true;
        }

        if (ActiveBattlePayload.FromTerritoryID > 0 &&
            TravelState.AttackerTerritory != ActiveBattlePayload.FromTerritoryID)
        {
            TravelState.AttackerTerritory = ActiveBattlePayload.FromTerritoryID;
            bUpdatedTravel = true;
        }

        if (ActiveBattlePayload.TargetTerritoryID > 0 &&
            TravelState.DefenderTerritory != ActiveBattlePayload.TargetTerritoryID)
        {
            TravelState.DefenderTerritory = ActiveBattlePayload.TargetTerritoryID;
            bUpdatedTravel = true;
        }

        if (ActiveBattlePayload.ArmyCountSent > 0 &&
            TravelState.AttackerArmyBudget != ActiveBattlePayload.ArmyCountSent)
        {
            TravelState.AttackerArmyBudget = ActiveBattlePayload.ArmyCountSent;
            bUpdatedTravel = true;
        }

        const int32 ReplicatedDefenderBudget =
            ActiveBattlePayload.DefenderArmyCount > 0
                ? ActiveBattlePayload.DefenderArmyCount
                : ActiveBattlePayload.ArmyCountSent;
        if (ReplicatedDefenderBudget > 0 &&
            TravelState.DefenderArmyBudget != ReplicatedDefenderBudget)
        {
            TravelState.DefenderArmyBudget = ReplicatedDefenderBudget;
            bUpdatedTravel = true;
        }

        if (TravelState.ExpectedControllers <= 0)
        {
            TravelState.ExpectedControllers = 1;
            bUpdatedTravel = true;
        }

        if (bUpdatedTravel)
        {
            GI->SetTravelState(TravelState);
        }
    }

    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                // Ensure late-joining controllers rebuild all dependent state from
                // replicated payloads instead of assuming the original RPC timing
                // path. This covers both the battle HUD and fighter selection UI.
                PC->HandleReplicatedBattlePayload();
            }
        }
    }
}

void ASkaldGameState::OnRep_BattleParticipants()
{
    UE_LOG(LogSkaldBattle, Log,
           TEXT("GameState BattleParticipants replicated (%d participants)"),
           BattleParticipants.Num());

    if (APlayerController* LocalPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
    {
        if (ASkaldPlayerState* LocalPS = LocalPC->GetPlayerState<ASkaldPlayerState>())
        {
            const int32 LocalStableId = LocalPS->GetStablePlayerId();
            const FBattlePlayerEntry* Found = BattleParticipants.FindByPredicate(
                [LocalStableId](const FBattlePlayerEntry& Entry)
                {
                    return Entry.PlayerId == LocalStableId;
                });

            if (Found && !LocalPS->bIsActiveBattlePlayer)
            {
                UE_LOG(LogSkaldBattle, Log,
                       TEXT("OnRep_BattleParticipants: Marking local player %s (StableId=%d) as active battle participant"),
                       *LocalPS->GetResolvedPlayerName(TEXT("OnRep_BattleParticipants")), LocalStableId);
                LocalPS->bIsActiveBattlePlayer = true;
            }
        }
    }

    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                PC->RequestBattleStateIfNeeded();

                // Ensure each owning client rebuilds their local HUD, camera, and
                // turn ownership from replicated data when participant lists
                // change, so they don't rely on host-driven travel timing.
                PC->InitializeBattleHUD();
                PC->DetermineControlledBattleSide();
                PC->UpdateBattleCameraMode();
                PC->RefreshTurnDataFromState();
                PC->HandleReplicatedTurnOwnership();
                PC->HandleReplicatedTurnStart();

                if (BattlePhase == EBattlePhase::FighterSelection)
                {
                    PC->InitializeFighterSelectionIfNeeded();
                }
            }
        }
    }
    OnBattleEntriesUpdated.Broadcast();
}

void ASkaldGameState::OnRep_PendingBattleReady()
{
    UE_LOG(LogSkaldBattle, Verbose,
           TEXT("GameState pending battle ready state updated: Attacker=%d Ready=%s AI=%s, Defender=%d Ready=%s AI=%s (t=%.3f)"),
           PendingBattleReadyState.AttackerPlayerID,
           PendingBattleReadyState.bAttackerReady ? TEXT("true") : TEXT("false"),
           PendingBattleReadyState.bAttackerIsAI ? TEXT("true") : TEXT("false"),
           PendingBattleReadyState.DefenderPlayerID,
           PendingBattleReadyState.bDefenderReady ? TEXT("true") : TEXT("false"),
           PendingBattleReadyState.bDefenderIsAI ? TEXT("true") : TEXT("false"),
           PendingBattleReadyState.LastUpdatedTimeSeconds);

    // Ensure clients that (re)connect mid-battle can rebuild their local
    // selection state and UI when readiness changes arrive after the battle
    // phase was initially replicated. This keeps fighter selection and payload
    // handoff resilient to late joins and seamless travel timing.
    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                PC->RequestBattleStateIfNeeded();
                PC->InitializeBattleHUD();
                PC->DetermineControlledBattleSide();
                PC->UpdateBattleCameraMode();
                PC->RefreshTurnDataFromState();
                PC->HandleReplicatedTurnOwnership();
                PC->HandleReplicatedTurnStart();
                PC->InitializeFighterSelectionIfNeeded();
            }
        }
    }
}

void ASkaldGameState::OnRep_BattleRoundState()
{
    OnBattleRoundUpdated.Broadcast(CurrentBattleRound, BattleInitiativeWinner, RemainingAttackerActivations,
                                   RemainingDefenderActivations, bBattleAttackerTurn);

    // Ensure every controller (including clients that travel late or miss the
    // original battle-start RPC) rebuilds its local HUD, camera, and turn
    // ownership when round data replicates. This keeps battle controls in sync
    // for both the host and remote players based purely on replicated state.
    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                PC->RequestBattleStateIfNeeded();
                PC->InitializeBattleHUD();
                PC->DetermineControlledBattleSide();
                PC->UpdateBattleCameraMode();
                PC->RefreshTurnDataFromState();
                PC->HandleReplicatedTurnOwnership();
                PC->HandleReplicatedTurnStart();
            }
        }
    }
}

void ASkaldGameState::ClampTurnIndex()
{
    const int32 PlayerCount = Players.Num();
    if (PlayerCount == 0)
    {
        CurrentTurnIndex = 0;
        SetActivePlayerId(INDEX_NONE);
        return;
    }

    if (CurrentTurnIndex < 0 || CurrentTurnIndex >= PlayerCount)
    {
        CurrentTurnIndex = FMath::Clamp(CurrentTurnIndex, 0, FMath::Max(0, PlayerCount - 1));
    }

    SyncActivePlayerFromIndex();
}

void ASkaldGameState::SortAndDedupPlayers()
{
    // Remove any null entries that can occur temporarily during level travel
    // while PlayerStates are re-initialising. Attempting to dereference them
    // during the sort would otherwise cause access violations when returning
    // to the world map after a battle.
    Players.RemoveAll([](const ASkaldPlayerState* Player)
    {
        return Player == nullptr;
    });

    // Stable order by persistent StablePlayerId for deterministic turns/HUD
    // lists even across travel. Fall back to engine PlayerId if a stable value
    // has not yet been assigned.
    Players.Sort([](const ASkaldPlayerState& PlayerA, const ASkaldPlayerState& PlayerB)
    {
        if (&PlayerA == &PlayerB)
        {
            return false;
        }

        const int32 StableA = PlayerA.GetStablePlayerId();
        const int32 StableB = PlayerB.GetStablePlayerId();
        if (StableA != StableB)
        {
            if (StableA <= 0)
            {
                return false;
            }
            if (StableB <= 0)
            {
                return true;
            }
            return StableA < StableB;
        }
        return PlayerA.GetPlayerId() < PlayerB.GetPlayerId();
    });

    // Dedup in case the engine calls AddPlayerState twice for the same actor
    // (defensive)
    for (int32 i = Players.Num() - 1; i > 0; --i)
    {
        if (Players[i] == Players[i - 1])
        {
            Players.RemoveAt(i);
        }
    }
}

void ASkaldGameState::ServerSetFighterRoster_Implementation(const TArray<FFighterDefinition>& InRoster)
{
    FighterRoster = InRoster;
    // Fire local notify so server-side UI (if any) also refreshes immediately
    OnRep_FighterRoster();
}

void ASkaldGameState::SetActiveBattlePayload(const FS_BattlePayload& Payload)
{
  if (!HasAuthority())
  {
    return;
  }

  ActiveBattlePayload = Payload;
  OnRep_BattlePayload();
  ForceNetUpdate();
}

void ASkaldGameState::UpsertBattleEntry(const FBattlePlayerEntry& Entry)
{
    if (!HasAuthority())
    {
        return;
    }

    if (Entry.PlayerId <= 0)
    {
        return;
    }

    bool bUpdated = false;
    for (FBattlePlayerEntry& Existing : BattleParticipants)
    {
        if (Existing.PlayerId == Entry.PlayerId)
        {
            Existing = Entry;
            bUpdated = true;
            break;
        }
    }

  if (!bUpdated)
  {
    BattleParticipants.Add(Entry);
  }

  OnRep_BattleParticipants();
  ForceNetUpdate();
}

void ASkaldGameState::ResetBattleParticipants()
{
    if (!HasAuthority())
    {
        return;
    }

    UE_LOG(LogSkaldBattle, Log, TEXT("GameState ResetBattleParticipants"));
    BattleParticipants.Reset();
    OnRep_BattleParticipants();
}

bool ASkaldGameState::GetBattleEntryForPlayer(int32 PlayerId, FBattlePlayerEntry& OutEntry) const
{
    const FBattlePlayerEntry* Found = BattleParticipants.FindByPredicate([PlayerId](const FBattlePlayerEntry& Candidate)
    {
        return Candidate.PlayerId == PlayerId;
    });

    if (Found)
    {
        OutEntry = *Found;
        return true;
    }

    return false;
}

void ASkaldGameState::SetBattlePhase(EBattlePhase NewPhase)
{
    if (HasAuthority() && BattlePhase != NewPhase)
    {
        BattlePhase = NewPhase;
        OnRep_BattlePhase();
    }
}

void ASkaldGameState::OnRep_BattlePhase()
{
    const ENetMode NetMode = GetNetMode();
    UE_LOG(LogSkaldBattle, Log,
           TEXT("GameState BattlePhase -> %d (NetMode=%d)"),
           static_cast<int32>(BattlePhase), static_cast<int32>(NetMode));

    if (BattlePhase == EBattlePhase::FighterSelection)
    {
        UE_LOG(LogSkaldBattle, Log, TEXT("Broadcasting fighter selection phase to controllers"));
    }

    if (UWorld* World = GetWorld())
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            if (ASkaldPlayerController* PC = Cast<ASkaldPlayerController>(It->Get()))
            {
                if (!ShouldProcessLocalBattleUIController(PC))
                {
                    continue;
                }
                // Rebuild local battle context from replicated state so every
                // client (including listen servers) initializes their own HUD,
                // camera, and turn ownership without relying on host-driven
                // RPC ordering.
                PC->RequestBattleStateIfNeeded();
                PC->InitializeBattleHUD();
                PC->DetermineControlledBattleSide();
                PC->UpdateBattleCameraMode();
                PC->RefreshTurnDataFromState();
                PC->HandleReplicatedTurnOwnership();
                PC->HandleReplicatedTurnStart();
                PC->InitializeFighterSelectionIfNeeded();
                PC->HandleBattlePhaseChanged();
            }
        }
    }
}

void ASkaldGameState::RequestTransientSlowdown(float TargetDilation, float DurationSeconds)
{
    if (TargetDilation <= 0.f || DurationSeconds <= 0.f)
    {
        return;
    }

    UWorld* World = GetWorld();
    if (!World || World->IsPaused())
    {
        return;
    }

    if (AWorldSettings* WorldSettings = World->GetWorldSettings())
    {
        const float ClampedTarget = FMath::Clamp(TargetDilation, 0.01f, 1.f);
        const float CurrentDilation = WorldSettings->GetEffectiveTimeDilation();

        if (!bTimeDilationRequestActive)
        {
            OriginalTimeDilation = CurrentDilation > 0.f ? CurrentDilation : 1.f;
            ActiveTimeDilation = OriginalTimeDilation;
            bTimeDilationRequestActive = true;
        }

        const float DesiredDilation = FMath::Min(ActiveTimeDilation, ClampedTarget);
        ActiveTimeDilation = DesiredDilation;

        if (CurrentDilation - DesiredDilation > KINDA_SMALL_NUMBER)
        {
            WorldSettings->SetTimeDilation(DesiredDilation);
        }

        FTimerManager& TimerManager = World->GetTimerManager();
        TimerManager.ClearTimer(TimeDilationResetHandle);
        TimerManager.SetTimer(TimeDilationResetHandle, this, &ASkaldGameState::HandleTimeDilationReset, DurationSeconds, false);
    }
}

void ASkaldGameState::HandleTimeDilationReset()
{
    if (!bTimeDilationRequestActive)
    {
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        bTimeDilationRequestActive = false;
        ActiveTimeDilation = 1.f;
        OriginalTimeDilation = 1.f;
        return;
    }

    AWorldSettings* WorldSettings = World->GetWorldSettings();
    if (WorldSettings)
    {
        const float CurrentDilation = WorldSettings->GetEffectiveTimeDilation();
        if (FMath::IsNearlyEqual(CurrentDilation, ActiveTimeDilation, KINDA_SMALL_NUMBER))
        {
            const float RestoreValue = OriginalTimeDilation > 0.f ? OriginalTimeDilation : 1.f;
            WorldSettings->SetTimeDilation(RestoreValue);
        }
    }

    World->GetTimerManager().ClearTimer(TimeDilationResetHandle);
    bTimeDilationRequestActive = false;
    ActiveTimeDilation = 1.f;
    OriginalTimeDilation = 1.f;
}

void ASkaldGameState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    HandleTimeDilationReset();
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(TimeDilationResetHandle);
    }

    Super::EndPlay(EndPlayReason);
}

void ASkaldGameState::MulticastOverviewMove_Implementation(
    const FString &FromName, const FString &ToName, int32 Units)
{
    if (!GetWorld() || GetNetMode() == NM_DedicatedServer) return;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto *PC = Cast<ASkaldPlayerController>(It->Get());
        if (PC && PC->IsLocalController() && PC->GetHUDWidget())
        {
            PC->GetHUDWidget()->ReportOverviewMove(FromName, ToName, Units);
        }
    }
}
