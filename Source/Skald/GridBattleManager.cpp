#include "GridBattleManager.h"
#include "FourArmies.h"
#include "CampaignWithdrawal.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "FighterPawn.h"
#include "GridOverlayComponent.h"
#include "SkaldLogging.h"
#include "SkaldDiceManager.h"
#include "Skald_GameInstance.h"
#include "Skald_GameState.h"
#include "TacticalArtifacts.h"
#include "Skald_PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "UObject/UnrealType.h"
#include "Skald_PlayerController.h"
#include "UI/BattleHUDWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
bool ShouldSpawnPhysicalInitiativeDice(UWorld* World)
{
    if (!World)
    {
        return false;
    }

    // Allow the server (listen or dedicated) to drive the physical dice so the
    // authoritative results always originate from a single source. Pure
    // clients follow the replicated outcome and do not request their own dice
    // rolls from the battle manager.
    const ENetMode NetMode = World->GetNetMode();
    return NetMode != NM_Client;
}

constexpr float BattleConclusionBroadcastDelaySeconds = 1.5f;
// Delay used when automatically triggering a manual attack roll for AI controlled
// fighters so their flow aligns with the player camera presentation cadence.
constexpr float AutoManualAttackRollDelaySeconds = 0.65f;

FString DescribeFighter(const AFighterPawn* Fighter)
{
    if (!Fighter)
    {
        return TEXT("<None>");
    }

    const FString DisplayName = Fighter->GetHumanReadableName();
    return FString::Printf(TEXT("%s (%s | Attacker=%s | Activated=%s | Alive=%s)"),
        *GetNameSafe(Fighter),
        DisplayName.IsEmpty() ? TEXT("Unnamed") : *DisplayName,
        Fighter->bIsAttacker ? TEXT("true") : TEXT("false"),
        Fighter->HasActivatedThisRound() ? TEXT("true") : TEXT("false"),
        Fighter->IsAlive() ? TEXT("true") : TEXT("false"));
}

void GatherOwningPlayerControllers(UWorld* World, AFighterPawn* Fighter,
                                   TArray<ASkaldPlayerController*>& OutControllers,
                                   bool bIncludeOpposing /*= false*/)
{
    if (!World)
    {
        return;
    }

    if (Fighter)
    {
        if (ASkaldPlayerController* DirectController = Cast<ASkaldPlayerController>(Fighter->GetController()))
        {
            const ASkaldPlayerState* PlayerState = DirectController->GetPlayerState<ASkaldPlayerState>();
            if (!PlayerState || !PlayerState->bIsAI)
            {
                OutControllers.AddUnique(DirectController);
            }
        }
    }

    const bool bHasFaction = Fighter && Fighter->Faction != ESkaldFaction::None;
    const ESkaldFaction FighterFaction = bHasFaction ? Fighter->Faction : ESkaldFaction::None;

    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
    {
        ASkaldPlayerController* Candidate = Cast<ASkaldPlayerController>(*It);
        if (!Candidate || OutControllers.Contains(Candidate))
        {
            continue;
        }

        const ASkaldPlayerState* PlayerState = Candidate->GetPlayerState<ASkaldPlayerState>();
        if (!PlayerState || PlayerState->bIsAI)
        {
            continue;
        }

        const bool bFactionMatches = !bHasFaction || PlayerState->Faction == FighterFaction;
        const bool bIncludeThisOpponent = bIncludeOpposing && bHasFaction && PlayerState->Faction != FighterFaction;

        if (bFactionMatches || bIncludeThisOpponent)
        {
            OutControllers.AddUnique(Candidate);
        }
    }
}

int32 CountFighters(const TArray<AFighterPawn*>& Fighters, bool bAttackerOnly)
{
    int32 Count = 0;
    for (const AFighterPawn* Fighter : Fighters)
    {
        if (!Fighter)
        {
            continue;
        }

        if (!Fighter->IsAlive())
        {
            continue;
        }

        if (Fighter->bIsAttacker != bAttackerOnly)
        {
            continue;
        }

        ++Count;
    }
    return Count;
}

bool TeamHasLivingFaction(const TArray<FFighter>& Fighters, ESkaldFaction Faction)
{
    if (Faction == ESkaldFaction::None)
    {
        return false;
    }

    for (const FFighter& Fighter : Fighters)
    {
        if (Fighter.Faction == Faction && Fighter.Stats.Health > 0)
        {
            return true;
        }
    }

    return false;
}
} // namespace

UGridBattleManager::UGridBattleManager()
{
    // FighterDefinitions is provided via editor (EditDefaultsOnly)
}

void UGridBattleManager::BeginDestroy()
{
    if (USkaldDiceManager* Manager = DiceManager.Get())
    {
        Manager->OnDiceRollCompleted.RemoveDynamic(this, &UGridBattleManager::HandleDiceRollCompleted);
    }
    DiceManager.Reset();

    if (UWorld* World = GetWorld())
    {
        for (TPair<TWeakObjectPtr<AFighterPawn>, FTimerHandle>& Pair : PendingAutoManualAttackRolls)
        {
            World->GetTimerManager().ClearTimer(Pair.Value);
        }
    }
    PendingAutoManualAttackRolls.Empty();

    Super::BeginDestroy();
}

void UGridBattleManager::SetRandomSeed(int32 Seed)
{
    Rng.Initialize(Seed);
}

void UGridBattleManager::InitBattle(const TArray<FFighter>& Attackers, const TArray<FFighter>& Defenders)
{
    ChampionBattle={};
    CreditedVictims.Reset();
    DefenceReport.Reset();
    AttackerTeam = Attackers;
    DefenderTeam = Defenders;
    CurrentRound = 0;
    InitiativeOrder.Empty();
    ActiveFighter = nullptr;
    CurrentTurn = 0;
    InitiativeWinnerFaction = ESkaldFaction::None;
    bIsAttackerTurn = true;
    AttackerInitialArmyCost = 0;
    for (const FFighter& Fighter : AttackerTeam)
    {
        if (Fighter.Stats.Health > 0)
        {
            AttackerInitialArmyCost += Fighter.Stats.ArmyCost;
        }
    }

    DefenderInitialArmyCost = 0;
    for (const FFighter& Fighter : DefenderTeam)
    {
        if (Fighter.Stats.Health > 0)
        {
            DefenderInitialArmyCost += Fighter.Stats.ArmyCost;
        }
    }

    AttackerSurvivorUnitCount = 0;
    DefenderSurvivorUnitCount = 0;
    Withdrawals = FSkaldWithdrawals{};
    AttackerSurvivorArmyCost = 0;
    DefenderSurvivorArmyCost = 0;
    bTeamsAssigned = false;
    bBattleConcluded = false;
    bBattleConclusionBroadcasted = false;
    ResetInitiativeTimers();

    LastInitiativeRollAttacker = 0;
    LastInitiativeRollDefender = 0;

    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Initialised battle: Attackers=%d, Defenders=%d"), AttackerTeam.Num(), DefenderTeam.Num());

    PendingAttackPresentationCount = 0;
    DeferredPresentationFinishes.Reset();
    bRoundStartDeferred = false;
    bRoundPresentationPending = false;
}

FDiceRollResult UGridBattleManager::ResolveAttackDice(const FFighterStats& AttackerStats, const FFighterStats& DefenderStats, FRandomStream& RandomStream, const TArray<int32>& OverrideRolls)
{
    FDiceRollResult Result;
    Result.StartingHealth = DefenderStats.Health;
    Result.EndingHealth = DefenderStats.Health;

    if (AttackerStats.AttackDice <= 0 || Result.StartingHealth <= 0)
    {
        return Result;
    }

    const int32 DiceToRoll = FMath::Max(0, AttackerStats.AttackDice);
    if (DiceToRoll <= 0)
    {
        return Result;
    }

    TArray<int32> RollValues;
    RollValues.Reserve(DiceToRoll);

    if (OverrideRolls.Num() > 0)
    {
        RollValues = OverrideRolls;
        for (int32& Value : RollValues)
        {
            Value = FMath::Clamp(Value, 1, 6);
        }

        if (RollValues.Num() > DiceToRoll)
        {
            RollValues.SetNum(DiceToRoll);
        }
        else if (RollValues.Num() < DiceToRoll)
        {
            const int32 MissingCount = DiceToRoll - RollValues.Num();
            for (int32 Index = 0; Index < MissingCount; ++Index)
            {
                RollValues.Add(RandomStream.RandRange(1, 6));
            }
        }
    }
    else
    {
        for (int32 DieIndex = 0; DieIndex < DiceToRoll; ++DieIndex)
        {
            RollValues.Add(RandomStream.RandRange(1, 6));
        }
    }

    Result.DiceOutcomes.Reset();
    Result.DiceOutcomes.SetNum(DiceToRoll);

    AFighterPawn::ApplyPhysicalRollResults(Result, RollValues, AttackerStats, DefenderStats);
    return Result;
}

bool UGridBattleManager::ResolveAttack(FFighter& Attacker, FFighter& Defender, int32& OutDamage, FRandomStream& RandomStream, FDiceRollResult& OutResult)
{
    const int32 StartingHealth = Defender.Stats.Health;

    FDiceRollResult Result = ResolveAttackDice(Attacker.Stats, Defender.Stats, RandomStream);
    Defender.Stats.Health = FMath::Max(0, Result.EndingHealth);

    OutDamage = FMath::Clamp(Result.TotalDamage, 0, StartingHealth);
    if (Result.bHighStakesCritical)
    {
        Result.HighStakesFaction = Attacker.Faction;
    }
    OutResult = Result;

    return Result.EndingHealth > 0;
}

int32 UGridBattleManager::GetAttackerSurvivors()
{
    AttackerSurvivorUnitCount = 0;
    for (const FFighter& Fighter : AttackerTeam)
    {
        if (Fighter.Stats.Health > 0)
        {
            ++AttackerSurvivorUnitCount;
        }
    }
    return AttackerSurvivorUnitCount;
}

int32 UGridBattleManager::GetDefenderSurvivors()
{
    DefenderSurvivorUnitCount = 0;
    for (const FFighter& Fighter : DefenderTeam)
    {
        if (Fighter.Stats.Health > 0)
        {
            ++DefenderSurvivorUnitCount;
        }
    }
    return DefenderSurvivorUnitCount;
}

int32 UGridBattleManager::GetAttackerSurvivorCost() const
{
    return AttackerSurvivorArmyCost;
}

int32 UGridBattleManager::GetDefenderSurvivorCost() const
{
    return DefenderSurvivorArmyCost;
}

bool UGridBattleManager::IsSideControlledByAI(bool bForAttackers) const
{
    return IsSideAIControlled(bForAttackers);
}

AFighterPawn* UGridBattleManager::GetActiveFighter() const
{
    return ActiveFighter;
}

void UGridBattleManager::RegisterFighter(AFighterPawn* Fighter, bool bAsAttacker)
{
    if (!Fighter)
    {
        return;
    }

    Fighter->bIsAttacker = bAsAttacker;
    Fighter->ResetActivationState();

    if (!InitiativeOrder.Contains(Fighter))
    {
        if (SkaldChampions::Enabled() && Fighter->HasAuthority())
        {
            Fighter->ChampionState={};
            Fighter->ChampionAwards=0;
            Fighter->RefreshRuneRound(true);
            Fighter->LionTravel=0;
        }
        InitiativeOrder.Add(Fighter);
    }
}

void UGridBattleManager::RecordPersonalKill(AFighterPawn* Killer, AFighterPawn* Victim, SkaldLegend::Cause Source)
{
    if (bBattleConcluded || !IsValid(Killer) || !IsValid(Victim) || !Killer->HasAuthority() ||
        Victim->IsAlive() || Killer->bIsAttacker==Victim->bIsAttacker ||
        !InitiativeOrder.Contains(Killer) || !InitiativeOrder.Contains(Victim) ||
        !SkaldLegend::Personal(Source)) return;
    const TWeakObjectPtr<AFighterPawn> Key(Victim);
    if (CreditedVictims.Contains(Key)) return;
    auto& Rows=Killer->bIsAttacker ? CompanyReport : DefenceReport;
    const int32 Index=Killer->bIsAttacker ? Killer->CampaignIndex : Killer->DefenceIndex;
    if (!Rows.IsValidIndex(Index)) return;
    const auto& Victims=Victim->bIsAttacker ? CompanyReport : DefenceReport;
    const int32 EnemyIndex=Victim->bIsAttacker ? Victim->CampaignIndex : Victim->DefenceIndex;
    const bool Named=Victims.IsValidIndex(EnemyIndex) && Victims[EnemyIndex].Marker>0;
    const FName Profile=Victim->GetFighterId();
    // The current FighterTable carries legacy display IDs for these two
    // creatures. The Hydra and Crystal Beast are different profiles.
    const bool Beast=Profile==TEXT("KIN-09") || Profile==TEXT("IRN-09") ||
        Profile==TEXT("RUN-09") || Profile==TEXT("OME-09") ||
        (Victim->Faction==ESkaldFaction::Human && Profile==TEXT("Armored Griffon")) ||
        (Victim->Faction==ESkaldFaction::Elf && Profile==TEXT("AncientEnt"));
    CreditedVictims.Add(Key);
    SkaldLegend::Credit(Rows[Index],Source,true,Beast,Named,Victim->CarriedKit);
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
    UE_LOG(LogSkaldBattle, Display,
        TEXT("[LegendDeed] Fighter=%s Profile=%s Victim=%s Cause=%d Kills=%d Reactions=%d Beast=%d"),
        *Rows[Index].Identity.ToString(), *Rows[Index].Profile.ToString(), *Profile.ToString(),
        static_cast<int32>(Source), Rows[Index].PersonalKills, Rows[Index].ReactionKills, Beast);
#endif
}

bool UGridBattleManager::TryWithdraw(AFighterPawn* Fighter)
{
    if (bBattleConcluded || bAwaitingInitiativeRoll || bRoundPresentationPending ||
        !IsValid(Fighter) || !Fighter->HasAuthority() || Fighter != ActiveFighter ||
        !InitiativeOrder.Contains(Fighter) || !Fighter->IsAlive() || Fighter->IsMoving() ||
        Fighter->IsResolvingQueuedAttack() || IsAwaitingAttackPresentation()) return false;
    auto* Instance = GetWorld() ? GetWorld()->GetGameInstance<USkaldGameInstance>() : nullptr;
    if (!Instance) return false;
    const auto& Payload = Instance->PendingBattle;
    const bool Attacking = Fighter->bIsAttacker;
    const int32 Cost = Fighter->Stats.ArmyCost;
    int32& Used = Attacking ? Withdrawals.Attack : Withdrawals.Defence;
    const int32 Limit = Attacking ? Payload.ArmyCountSent : Payload.Refuge.Capacity;
    if (!SkaldExit::Allowed(Attacking,Payload.bRevolt,Payload.IsCapitalAttack,
        Fighter->bCapitalGarrison,Payload.bNeutralDefence,Fighter->AtBattleEdge(),
        !Fighter->CanBreakAway(),!Fighter->ActorHasTag(TEXT("KnockedDown")),Fighter->GetActionsRemaining()) ||
        !SkaldExit::Fits(Cost,Used,Limit)) return false;
    if (Attacking && (!CompanyReport.IsValidIndex(Fighter->CampaignIndex) ||
        CompanyReport[Fighter->CampaignIndex].Cost != Cost)) return false;
    if (!Attacking && Payload.Refuge.Site <= 0) return false;
    if (!Fighter->ConsumeAction()) return false;

    Used += Cost;
    if (Attacking) {
        auto& Row = CompanyReport[Fighter->CampaignIndex];
        Row.bWithdrew = true;
        Row.bHurt = Fighter->bCampaignDamage || Fighter->Stats.Health < Row.HP;
        Row.HP = FMath::Clamp(int32(Fighter->Stats.Health),1,Row.Maximum);
        Row.Kit = Fighter->CarriedKit;
        Withdrawals.AttackKit |= Row.Kit;
    } else {
        if (DefenceReport.IsValidIndex(Fighter->DefenceIndex)) {
            auto& Exit=DefenceReport[Fighter->DefenceIndex];
            Exit.bWithdrew=true;
            Exit.HP=Fighter->Stats.Health;
            Exit.Kit=Fighter->CarriedKit;
        }
        Withdrawals.DefenceKit |= Fighter->CarriedKit;
        if (auto* PublicState=GetWorld()->GetGameState<ASkaldGameState>()) {
            PublicState->RetreatPointsUsed=Used;
            PublicState->ForceNetUpdate();
        }
    }
    UE_LOG(LogSkaldBattle,Display,TEXT("[Withdrawal] Attack=%d Cost=%d Total=%d Capacity=%d Site=%d"),
        Attacking,Cost,Used,Limit,Attacking ? Payload.FromTerritoryID : Payload.Refuge.Site);
    Fighter->CarriedKit = 0;
    // Remove alive so the casualty path cannot drop evacuated artifacts.
    UnregisterFighter(Fighter);
    Fighter->Destroy();
    return true;
}

void UGridBattleManager::UnregisterFighter(AFighterPawn* Fighter)
{
    if (!Fighter)
    {
        return;
    }

    const bool bWasAttacker = Fighter->bIsAttacker;
    const bool bWasActive = ActiveFighter == Fighter;
    if (InitiativeOrder.Remove(Fighter) == 0)
    {
        return;
    }
    if (!Fighter->IsAlive() && Fighter->CarriedKit && GetWorld())
        if (auto* State = GetWorld()->GetGameState<ASkaldGameState>())
            State->DropArtifacts(Fighter);
    if (bWasActive)
    {
        ActiveFighter = nullptr;
        OnActiveFighterChanged.Broadcast(nullptr);
    }
    if (bBattleConcluded)
    {
        return;
    }

    // Removing a casualty is not an activation completion. The surviving
    // active fighter retains its remaining actions and the current side.
    if (!bWasActive && IsValid(ActiveFighter) && ActiveFighter->IsAlive() &&
        HasLivingFighters(true) && HasLivingFighters(false))
    {
        UpdateGameStateRoundData();
        return;
    }

    // With no active fighter, preserve the side currently selecting if it
    // still has an eligible fighter. A removed active fighter ends its turn.
    EvaluateRoundProgress(bWasActive ? bWasAttacker : !bIsAttackerTurn);
}

TArray<AFighterPawn*> UGridBattleManager::GetInitiativeOrderSnapshot() const
{
    TArray<AFighterPawn*> Snapshot;
    Snapshot.Reserve(InitiativeOrder.Num());

    for (AFighterPawn* Fighter : InitiativeOrder)
    {
        if (IsValid(Fighter))
        {
            Snapshot.Add(Fighter);
        }
    }

    return Snapshot;
}

TArray<FFighterDefinition> UGridBattleManager::GetFightersForFaction(ESkaldFaction Faction) const
{
    if (SkaldArmies::Enabled()) return SkaldArmies::Build(Faction);
    TArray<FFighterDefinition> Out;
    if (!FighterDefinitions) return Out;

    FighterDefinitions->ForeachRow<FFighterDefinition>(
        TEXT("GetFightersForFaction"),
        [&](const FName, const FFighterDefinition& Row)
        {
            if (Row.Faction == Faction)
            {
                FFighterDefinition Definition = Row;
                Definition.PassiveAbility = GetFactionPassive(Faction);
                Definition.ActiveAbility = GetFactionActiveAbility(Faction, Row.Stats.ArmyCost);
                Out.Add(MoveTemp(Definition));
            }
        });
    return Out;
}

bool UGridBattleManager::RollInitiative()
{
    if (bBattleConcluded)
    {
        return true;
    }

    if (bInitiativeTieRerollPending || bInitiativeRollAwaitingResults) return false;

    if (!bAttackerInitiativeRollRequested || !bDefenderInitiativeRollRequested)
    {
        if (bAwaitingInitiativeRoll)
        {
            return false;
        }

        bAttackerInitiativeRollRequested = true;
        bDefenderInitiativeRollRequested = true;
    }

    if (!bInitiativeRollAwaitingResults)
    {
        bInitiativeRollUsingPhysicalDice = false;
    }

    LastInitiativeRollAttacker = 0;
    LastInitiativeRollDefender = 0;

    const bool bAttackersPresent = HasLivingFighters(true);
    const bool bDefendersPresent = HasLivingFighters(false);

    if (!bAttackersPresent && !bDefendersPresent)
    {
        InitiativeWinnerFaction = ESkaldFaction::None;
        bIsAttackerTurn = true;
        CompleteInitiativeRoll(0, 0);
        return true;
    }

    if (!bAttackersPresent)
    {
        InitiativeWinnerFaction = DefenderTeam.Num() > 0 ? DefenderTeam[0].Faction : ESkaldFaction::None;
        bIsAttackerTurn = false;
        CompleteInitiativeRoll(0, 0);
        return true;
    }

    if (!bDefendersPresent)
    {
        InitiativeWinnerFaction = AttackerTeam.Num() > 0 ? AttackerTeam[0].Faction : ESkaldFaction::None;
        bIsAttackerTurn = true;
        CompleteInitiativeRoll(0, 0);
        return true;
    }

    int32 AttackerRoll = PendingInitiativeRollAttacker.IsSet() ? FMath::Clamp(PendingInitiativeRollAttacker.GetValue(), 1, InitiativeDiceSides) : 0;
    int32 DefenderRoll = PendingInitiativeRollDefender.IsSet() ? FMath::Clamp(PendingInitiativeRollDefender.GetValue(), 1, InitiativeDiceSides) : 0;

    const bool bAttackerRollProvided = PendingInitiativeRollAttacker.IsSet();
    const bool bDefenderRollProvided = PendingInitiativeRollDefender.IsSet();
    const bool bNeedsAttackerRoll = !bAttackerRollProvided && AttackerRoll <= 0;
    const bool bNeedsDefenderRoll = !bDefenderRollProvided && DefenderRoll <= 0;

    if ((bNeedsAttackerRoll || bNeedsDefenderRoll))
    {
        if (bInitiativeRollAwaitingResults)
        {
            return false;
        }

        const bool bShouldUsePhysicalDice = ShouldSpawnPhysicalInitiativeDice(GetWorld());
        if (bShouldUsePhysicalDice)
        {
            if (USkaldDiceManager* Manager = ResolveDiceManager())
            {
                PendingInitiativePlayerDice = bNeedsAttackerRoll ? 1 : 0;
                PendingInitiativeEnemyDice = bNeedsDefenderRoll ? 1 : 0;

                if (PendingInitiativePlayerDice > 0 || PendingInitiativeEnemyDice > 0)
                {
                    FLinearColor PlayerColor = FLinearColor::Transparent;
                    FLinearColor EnemyColor = FLinearColor::Transparent;
                    if (UWorld* World = GetWorld())
                    {
                        if (USkaldGameInstance* GameInstance = Cast<USkaldGameInstance>(World->GetGameInstance()))
                        {
                            if (AttackerTeam.Num() > 0)
                            {
                                PlayerColor = GameInstance->GetFactionColor(AttackerTeam[0].Faction);
                            }
                            if (DefenderTeam.Num() > 0)
                            {
                                EnemyColor = GameInstance->GetFactionColor(DefenderTeam[0].Faction);
                            }
                        }
                    }

                    const int32 PlayerDiceCount = PendingInitiativePlayerDice;
                    const int32 EnemyDiceCount = PendingInitiativeEnemyDice;
                    const FGuid RollId = FGuid::NewGuid();
                    if (ASkaldPlayerController::BroadcastPhysicalDiceRoll(
                            GetWorld(), RollId, PlayerDiceCount, EnemyDiceCount,
                            true, PlayerColor, EnemyColor))
                    {
                        ActiveInitiativeRollId = RollId;
                        bInitiativeRollAwaitingResults = true;
                        bInitiativeRollUsingPhysicalDice = Manager->DidRollUsePhysicalDice(RollId);
                        return false;
                    }

                    PendingInitiativePlayerDice = 0;
                    PendingInitiativeEnemyDice = 0;
                }
            }
        }

        if (bNeedsAttackerRoll)
        {
            AttackerRoll = Rng.RandRange(1, InitiativeDiceSides);
        }

        if (bNeedsDefenderRoll)
        {
            DefenderRoll = Rng.RandRange(1, InitiativeDiceSides);
        }
    }

    const bool bAttackerHasEmpireDiscipline = TeamHasLivingFaction(AttackerTeam, ESkaldFaction::Empire);
    const bool bDefenderHasEmpireDiscipline = TeamHasLivingFaction(DefenderTeam, ESkaldFaction::Empire);
    ApplyInitiativeAdjustments(AttackerRoll, DefenderRoll, bAttackerRollProvided, bDefenderRollProvided, bAttackerHasEmpireDiscipline, bDefenderHasEmpireDiscipline);

    if (BeginInitiativeTieReroll(AttackerRoll, DefenderRoll)) return !bInitiativeTieRerollPending;

    CompleteInitiativeRoll(AttackerRoll, DefenderRoll);
    return true;
}

void UGridBattleManager::ApplyInitiativeAdjustments(int32& AttackerRoll, int32& DefenderRoll, bool bAttackerRollProvided, bool bDefenderRollProvided, bool bAttackerHasEmpireDiscipline, bool bDefenderHasEmpireDiscipline)
{
    if (bAttackerHasEmpireDiscipline && !bAttackerRollProvided)
    {
        const int32 Reroll = Rng.RandRange(1, InitiativeDiceSides);
        AttackerRoll = FMath::Max(AttackerRoll, Reroll);
    }

    if (bDefenderHasEmpireDiscipline && !bDefenderRollProvided)
    {
        const int32 Reroll = Rng.RandRange(1, InitiativeDiceSides);
        DefenderRoll = FMath::Max(DefenderRoll, Reroll);
    }

}

void UGridBattleManager::ResetInitiativeTimers()
{
    bInitiativeTieRerollPending = bAwaitingInitiativeRoll = false;
    bInitiativeRollAwaitingResults = bInitiativeRollUsingPhysicalDice = false;
    ActiveInitiativeRollId.Invalidate();
    if (UWorld* World = GetWorld())
    {
        auto& Timers = World->GetTimerManager();
        Timers.ClearTimer(InitiativeWinnerAnnouncementTimer);
        Timers.ClearTimer(InitiativePresentationTimer);
        Timers.ClearTimer(InitiativeAIRollTimer);
    }
}

bool UGridBattleManager::BeginInitiativeTieReroll(int32 AttackerRoll, int32 DefenderRoll)
{
    if (AttackerRoll != DefenderRoll || bBattleConcluded) return false;
    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Round %d initiative draw: %d / %d; rerolling both sides"), CurrentRound, AttackerRoll, DefenderRoll);
    ResetInitiativeTimers();
    PendingInitiativeRollAttacker.Reset();
    PendingInitiativeRollDefender.Reset();
    bAttackerInitiativeRollRequested = bDefenderInitiativeRollRequested = false;
    PendingInitiativePlayerDice = PendingInitiativeEnemyDice = 0;
    bAwaitingInitiativeRoll = bInitiativeTieRerollPending = true;

    if (UWorld* World = GetWorld())
    {
        auto& Timers = World->GetTimerManager();
        // Do not add a new roll inside the dice manager's completion broadcast.
        Timers.SetTimer(InitiativeAIRollTimer, this, &UGridBattleManager::RetryDraw, .95f, false);
        if (World->GetNetMode() != NM_Client)
        {
            for (auto It = World->GetPlayerControllerIterator(); It; ++It)
                if (auto* PC = Cast<ASkaldPlayerController>(*It)) PC->ClientInitiativeDraw(AttackerRoll);
        }
    }
    else
    {
        // Headless simulations have no timer or physical arena.
        bAwaitingInitiativeRoll = bInitiativeTieRerollPending = false;
        do {
            AttackerRoll = Rng.RandRange(1, InitiativeDiceSides);
            DefenderRoll = Rng.RandRange(1, InitiativeDiceSides);
            ApplyInitiativeAdjustments(AttackerRoll, DefenderRoll, false, false,
                TeamHasLivingFaction(AttackerTeam, ESkaldFaction::Empire),
                TeamHasLivingFaction(DefenderTeam, ESkaldFaction::Empire));
        } while (AttackerRoll == DefenderRoll);
        CompleteInitiativeRoll(AttackerRoll, DefenderRoll);
    }
    return true;
}

void UGridBattleManager::RetryDraw()
{
    if (!bInitiativeTieRerollPending || bBattleConcluded || !bAwaitingInitiativeRoll) return;
    bInitiativeTieRerollPending = false;
    bAttackerInitiativeRollRequested = bDefenderInitiativeRollRequested = true;
    ResolveInitiativeRollInternal();
}

void UGridBattleManager::CompleteInitiativeRoll(int32 AttackerRoll, int32 DefenderRoll)
{
    bInitiativeRollUsingPhysicalDice = false;

    PendingInitiativeRollAttacker.Reset();
    PendingInitiativeRollDefender.Reset();
    bAttackerInitiativeRollRequested = false;
    bDefenderInitiativeRollRequested = false;

    LastInitiativeRollAttacker = AttackerRoll;
    LastInitiativeRollDefender = DefenderRoll;

    if (AttackerRoll > DefenderRoll || (AttackerRoll == 0 && DefenderRoll == 0 && bIsAttackerTurn))
    {
        bIsAttackerTurn = true;
        InitiativeWinnerFaction = AttackerTeam.Num() > 0 ? AttackerTeam[0].Faction : ESkaldFaction::None;
    }
    else
    {
        bIsAttackerTurn = false;
        InitiativeWinnerFaction = DefenderTeam.Num() > 0 ? DefenderTeam[0].Faction : ESkaldFaction::None;
    }

    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Round %d initiative winner: %s (Attacker=%d Defender=%d)"), CurrentRound,
        *UEnum::GetValueAsString(InitiativeWinnerFaction), LastInitiativeRollAttacker, LastInitiativeRollDefender);

    bRoundPresentationPending = true;
    const bool bHasPresentationListeners = OnInitiativeRollCompleted.IsBound();
    if (bHasPresentationListeners)
    {
        OnInitiativeRollCompleted.Broadcast(CurrentRound, LastInitiativeRollAttacker, LastInitiativeRollDefender, InitiativeWinnerFaction);
    }

    UpdateGameStateRoundData();

    ScheduleRoundStart(bHasPresentationListeners);
}

USkaldDiceManager* UGridBattleManager::ResolveDiceManager()
{
    if (USkaldDiceManager* Manager = DiceManager.Get())
    {
        return Manager;
    }

    if (UWorld* World = GetWorld())
    {
        if (USkaldGameInstance* GameInstance = Cast<USkaldGameInstance>(World->GetGameInstance()))
        {
            if (USkaldDiceManager* Manager = GameInstance->GetSubsystem<USkaldDiceManager>())
            {
                if (!Manager->OnDiceRollCompleted.IsAlreadyBound(this, &UGridBattleManager::HandleDiceRollCompleted))
                {
                    Manager->OnDiceRollCompleted.AddDynamic(this, &UGridBattleManager::HandleDiceRollCompleted);
                }
                DiceManager = Manager;
                return Manager;
            }
        }
    }

    return nullptr;
}

void UGridBattleManager::HandleDiceRollCompleted(const FGuid& RollId, const TArray<int32>& Results)
{
    if (!bInitiativeRollAwaitingResults || RollId != ActiveInitiativeRollId)
    {
        return;
    }

    ActiveInitiativeRollId.Invalidate();
    bInitiativeRollAwaitingResults = false;

    const bool bAttackerRollProvided = PendingInitiativeRollAttacker.IsSet();
    const bool bDefenderRollProvided = PendingInitiativeRollDefender.IsSet();

    const bool bResolvedFromPhysicalDice = bInitiativeRollUsingPhysicalDice;
    bInitiativeRollUsingPhysicalDice = false;

    int32 AttackerRoll = bAttackerRollProvided ? FMath::Clamp(PendingInitiativeRollAttacker.GetValue(), 1, InitiativeDiceSides) : 0;
    int32 DefenderRoll = bDefenderRollProvided ? FMath::Clamp(PendingInitiativeRollDefender.GetValue(), 1, InitiativeDiceSides) : 0;

    int32 ResultIndex = 0;
    if (!bAttackerRollProvided && PendingInitiativePlayerDice > 0 && Results.IsValidIndex(ResultIndex))
    {
        AttackerRoll = FMath::Clamp(Results[ResultIndex++], 1, InitiativeDiceSides);
    }

    if (!bDefenderRollProvided && PendingInitiativeEnemyDice > 0 && Results.IsValidIndex(ResultIndex))
    {
        DefenderRoll = FMath::Clamp(Results[ResultIndex++], 1, InitiativeDiceSides);
    }

    PendingInitiativePlayerDice = 0;
    PendingInitiativeEnemyDice = 0;

    if (bResolvedFromPhysicalDice)
    {
        if (!bAttackerRollProvided && AttackerRoll <= 0)
        {
            UE_LOG(LogSkaldBattle, Warning,
                TEXT("[Battle] Initiative roll %s missing attacker dice result; defaulting to minimum value."), *RollId.ToString());
        }

        if (!bDefenderRollProvided && DefenderRoll <= 0)
        {
            UE_LOG(LogSkaldBattle, Warning,
                TEXT("[Battle] Initiative roll %s missing defender dice result; defaulting to minimum value."), *RollId.ToString());
        }

        AttackerRoll = FMath::Clamp(AttackerRoll <= 0 ? 1 : AttackerRoll, 1, InitiativeDiceSides);
        DefenderRoll = FMath::Clamp(DefenderRoll <= 0 ? 1 : DefenderRoll, 1, InitiativeDiceSides);

        UE_LOG(LogSkaldBattle, Log,
            TEXT("[Battle] Using physical dice arena results for initiative: Attacker=%d Defender=%d"), AttackerRoll, DefenderRoll);

        if (AttackerRoll == DefenderRoll && BeginInitiativeTieReroll(AttackerRoll, DefenderRoll))
        {
            return;
        }
    }
    else
    {
        if (AttackerRoll <= 0)
        {
            AttackerRoll = Rng.RandRange(1, InitiativeDiceSides);
        }

        if (DefenderRoll <= 0)
        {
            DefenderRoll = Rng.RandRange(1, InitiativeDiceSides);
        }

        const bool bAttackerHasEmpireDiscipline = TeamHasLivingFaction(AttackerTeam, ESkaldFaction::Empire);
        const bool bDefenderHasEmpireDiscipline = TeamHasLivingFaction(DefenderTeam, ESkaldFaction::Empire);

        ApplyInitiativeAdjustments(AttackerRoll, DefenderRoll, bAttackerRollProvided, bDefenderRollProvided,
            bAttackerHasEmpireDiscipline, bDefenderHasEmpireDiscipline);

        if (BeginInitiativeTieReroll(AttackerRoll, DefenderRoll)) return;
    }

    float CleanupDelay = 0.f;
    if (USkaldDiceManager* Manager = ResolveDiceManager())
    {
        CleanupDelay = FMath::Min(.22f, Manager->GetCleanupDelay());
    }

    if (UWorld* World = GetWorld())
    {
        FTimerManager& TimerManager = World->GetTimerManager();
        TimerManager.ClearTimer(InitiativeWinnerAnnouncementTimer);

        if (CleanupDelay > 0.f)
        {
            TimerManager.SetTimer(InitiativeWinnerAnnouncementTimer, FTimerDelegate::CreateUObject(this, &UGridBattleManager::CompleteInitiativeRoll, AttackerRoll, DefenderRoll), CleanupDelay, false);
            return;
        }
    }

    CompleteInitiativeRoll(AttackerRoll, DefenderRoll);
}

void UGridBattleManager::StartRound()
{
    if (bRoundPresentationPending)
    {
        return;
    }

    if (bBattleConcluded)
    {
        return;
    }

    if (IsAwaitingAttackPresentation())
    {
        bRoundStartDeferred = true;
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] StartRound deferred while attack presentation is active."));
        return;
    }

    bRoundStartDeferred = false;

    bTeamsAssigned = true;

    ClearInactiveFighters();

    if (!HasLivingFighters(true) || !HasLivingFighters(false))
    {
        EndBattle();
        return;
    }

    ++CurrentRound;
    if (SkaldChampions::Enabled())
        for (AFighterPawn* Pawn : InitiativeOrder)
            if (IsValid(Pawn) && Pawn->HasAuthority())
                {
                    Pawn->ChampionState.Refresh(SkaldChampions::Window::Round);
                    Pawn->RefreshRuneRound(false);
                    Pawn->LionTravel=0;
                }
    if (auto* State = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr)
        State->ArtifactSpent = SkaldKit::Refresh(State->ArtifactSpent);
    InitiativeWinnerFaction = ESkaldFaction::None;
    UpdateGameStateRoundData();

    const int32 LivingAttackers = CountFighters(InitiativeOrder, true);
    const int32 LivingDefenders = CountFighters(InitiativeOrder, false);
    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Starting round %d (Attackers=%d, Defenders=%d)"), CurrentRound, LivingAttackers, LivingDefenders);

    ResetInitiativeTimers();
    ActiveFighter = nullptr;
    CurrentTurn = 0;

    bAttackerInitiativeRollRequested = false;
    bDefenderInitiativeRollRequested = false;
    PendingInitiativeRollAttacker.Reset();
    PendingInitiativeRollDefender.Reset();
    bAwaitingInitiativeRoll = false;

    if (ShouldPauseForInitiativePrompt())
    {
        bAwaitingInitiativeRoll = true;
        OnActiveFighterChanged.Broadcast(nullptr);
        OnInitiativePhaseStarted.Broadcast(CurrentRound);
        return;
    }

    bAttackerInitiativeRollRequested = true;
    bDefenderInitiativeRollRequested = true;
    ResolveInitiativeRollInternal();
}

void UGridBattleManager::ConfirmInitiativeRoll(int32 AttackerRoll, int32 DefenderRoll)
{
    if (!bAwaitingInitiativeRoll || bBattleConcluded || bInitiativeTieRerollPending)
    {
        return;
    }

    if (AttackerRoll >= 0)
    {
        bAttackerInitiativeRollRequested = true;
        if (AttackerRoll > 0)
        {
            PendingInitiativeRollAttacker = AttackerRoll;
        }
    }

    if (DefenderRoll >= 0)
    {
        bDefenderInitiativeRollRequested = true;
        if (DefenderRoll > 0)
        {
            PendingInitiativeRollDefender = DefenderRoll;
        }
    }

    if (bAttackerInitiativeRollRequested && bDefenderInitiativeRollRequested)
    {
        ResolveInitiativeRollInternal();
        return;
    }

    ScheduleAIRollIfNeeded();
}

void UGridBattleManager::ResolveInitiativeRollInternal()
{
    if (!bAttackerInitiativeRollRequested || !bDefenderInitiativeRollRequested)
    {
        return;
    }

    bAwaitingInitiativeRoll = false;

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(InitiativeAIRollTimer);
        World->GetTimerManager().ClearTimer(InitiativeWinnerAnnouncementTimer);
    }

    if (!RollInitiative())
    {
        // Awaiting physical dice results; finalization occurs in HandleDiceRollCompleted.
        return;
    }
}

void UGridBattleManager::ScheduleAIRollIfNeeded()
{
    if (bBattleConcluded || !bAwaitingInitiativeRoll)
    {
        return;
    }

    const bool bNeedsAttackerRoll = !bAttackerInitiativeRollRequested && IsSideAIControlled(true);
    const bool bNeedsDefenderRoll = !bDefenderInitiativeRollRequested && IsSideAIControlled(false);

    if (!bNeedsAttackerRoll && !bNeedsDefenderRoll)
    {
        return;
    }

    if (UWorld* World = GetWorld())
    {
        FTimerManager& TimerManager = World->GetTimerManager();
        TimerManager.ClearTimer(InitiativeAIRollTimer);

        if (InitiativeAIRollDelay > 0.f)
        {
            TimerManager.SetTimer(InitiativeAIRollTimer, this, &UGridBattleManager::PerformAIRoll, InitiativeAIRollDelay, false);
            return;
        }
    }

    PerformAIRoll();
}

void UGridBattleManager::PerformAIRoll()
{
    if (bBattleConcluded || !bAwaitingInitiativeRoll)
    {
        return;
    }

    bool bRolledValue = false;

    if (!bAttackerInitiativeRollRequested && IsSideAIControlled(true))
    {
        bAttackerInitiativeRollRequested = true;
        bRolledValue = true;
    }

    if (!bDefenderInitiativeRollRequested && IsSideAIControlled(false))
    {
        bDefenderInitiativeRollRequested = true;
        bRolledValue = true;
    }

    if (bAttackerInitiativeRollRequested && bDefenderInitiativeRollRequested)
    {
        ResolveInitiativeRollInternal();
        return;
    }

    if (!bRolledValue)
    {
        if (UWorld* World = GetWorld())
        {
            World->GetTimerManager().ClearTimer(InitiativeAIRollTimer);
        }
    }
}

void UGridBattleManager::ScheduleRoundStart(bool bDelayForPresentation)
{
    if (UWorld* World = GetWorld())
    {
        FTimerManager& TimerManager = World->GetTimerManager();
        TimerManager.ClearTimer(InitiativePresentationTimer);

        if (bDelayForPresentation && InitiativePresentationDelay > 0.f)
        {
            TimerManager.SetTimer(InitiativePresentationTimer, this, &UGridBattleManager::FinalizeRoundStart,
                InitiativePresentationDelay, false);
            return;
        }
    }

    FinalizeRoundStart();
}

void UGridBattleManager::FinalizeRoundStart()
{
    if (bBattleConcluded)
    {
        return;
    }

    for (AFighterPawn* Fighter : InitiativeOrder)
    {
        if (Fighter && Fighter->IsAlive())
        {
            Fighter->ResetActivationState();
        }
    }

    UpdateGameStateRoundData();

    bRoundPresentationPending = false;
    OnRoundStarted.Broadcast(CurrentRound, InitiativeWinnerFaction);
    OnActiveFighterChanged.Broadcast(nullptr);
}

bool UGridBattleManager::ShouldPauseForInitiativePrompt() const
{
    const bool bAttackersHuman = !IsSideAIControlled(true);
    const bool bDefendersHuman = !IsSideAIControlled(false);
    return bAttackersHuman || bDefendersHuman;
}

void UGridBattleManager::AdvanceTurn()
{
    if (bRoundPresentationPending)
    {
        return;
    }

    UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] AdvanceTurn called. Active fighter: %s"), *DescribeFighter(ActiveFighter));

    if (IsAwaitingAttackPresentation())
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] AdvanceTurn deferred while attack presentation is active."));
        return;
    }

    if (ActiveFighter)
    {
        FinishActivation(ActiveFighter, EGridActivationFinishReason::Auto);
        return;
    }

    if (bAwaitingInitiativeRoll || InitiativeWinnerFaction == ESkaldFaction::None)
    {
        UE_LOG(LogSkaldBattle, Verbose,
            TEXT("[Battle] AdvanceTurn ignored while waiting for initiative resolution (Round=%d, Awaiting=%s, Winner=%s)."),
            CurrentRound, bAwaitingInitiativeRoll ? TEXT("true") : TEXT("false"),
            *UEnum::GetValueAsString(InitiativeWinnerFaction));
        return;
    }

    const bool bPreviousWasAttacker = bIsAttackerTurn;
    EvaluateRoundProgress(bPreviousWasAttacker);
    OnActiveFighterChanged.Broadcast(nullptr);
}

void UGridBattleManager::ReportAttackResolution(AFighterPawn* Attacker, AFighterPawn* Defender, const FDiceRollResult& Result)
{
    // A headless authority has no local combat presentation to acknowledge.
    // The result and its delegates still run before releasing the normal gate.
    bool bHasLocalPresentation = true;
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
    bHasLocalPresentation = FApp::CanEverRender() ||
        !FParse::Param(FCommandLine::Get(), TEXT("SkaldHeadlessPresentation"));
#endif
    ++PendingAttackPresentationCount;

    const int32 DiceRolled = Result.DiceOutcomes.Num();
    UE_LOG(LogSkaldBattle, Log,
        TEXT("[Battle] Attack resolved: %s -> %s | Dice=%d Hits=%d Crits=%d Misses=%d Damage=%d RemainingHP=%d"),
        *DescribeFighter(Attacker), *DescribeFighter(Defender), DiceRolled, Result.HitCount, Result.CriticalHitCount,
        Result.MissCount, Result.TotalDamage, Result.EndingHealth);

    if (bHasLocalPresentation && Result.bHighStakesCritical)
    {
        if (UWorld* World = GetWorld())
        {
            if (ASkaldGameState* GameState = World->GetGameState<ASkaldGameState>())
            {
                GameState->RequestTransientSlowdown(0.2f, 0.25f);
            }
        }
    }

    if (UWorld* World = GetWorld())
    {
        if (bHasLocalPresentation)
        {
            const float Timeout = FMath::Max(15.f, 5.f + 2.f * DiceRolled);
            World->GetTimerManager().SetTimer(AttackPresentationTimeout, this,
                &UGridBattleManager::ExpireAttackPresentation, Timeout, false);
        }
        else
        {
            World->GetTimerManager().SetTimerForNextTick(
                this, &UGridBattleManager::NotifyAttackPresentationComplete);
        }
    }
    // The authority's local delegate is not replicated. Send the completed
    // interpretation to remote battle participants as a passive recap only.
    if (UWorld* World = GetWorld(); World && World->GetNetMode() != NM_Client)
    {
        const auto* Game = World->GetGameInstance<USkaldGameInstance>();
        const auto* State = World->GetGameState<ASkaldGameState>();
        if (Game && State && Game->bIsInBattleMap && !Game->GetTravelSessionToken().IsEmpty())
        {
            const auto& Payload = State->GetActiveBattlePayload();
            for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
            {
                auto* PC = Cast<ASkaldPlayerController>(*It);
                const auto* Seat = PC ? PC->GetPlayerState<ASkaldPlayerState>() : nullptr;
                if (!Seat || PC->IsLocalController() || Seat->bIsAI) continue;
                const int32 Id = Seat->GetStablePlayerId();
                if (Id != Payload.AttackerPlayerID && Id != Payload.DefenderPlayerID) continue;
                PC->ClientAttackRecap(Game->GetTravelSessionToken(),
                    IsValid(Defender) ? SkaldArmies::Name(Defender->GetFighterId()).ToString() : FString(), Result);
            }
        }
    }
    OnAttackResolved.Broadcast(Attacker, Defender, Result);
}

// ============================================================
// Manual Dice Roll: apply a player-submitted attack roll to the battle
// ============================================================
void UGridBattleManager::ApplyManualRollFromPlayer(ASkaldPlayerController* Player, AFighterPawn* Attacker, int32 RollValue)
{
    if (!Player || !Attacker)
    {
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    if (World->GetNetMode() == NM_Client)
    {
        UE_LOG(LogSkaldBattle, Warning, TEXT("[ManualRoll] Ignored non-authority submission from %s for %s"),
            *GetNameSafe(Player),
            *GetNameSafe(Attacker));
        return;
    }

    if (!Attacker->IsAwaitingPhysicalAttackRoll())
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[ManualRoll] Ignored stale roll from %s for %s (not awaiting roll)"),
            *GetNameSafe(Player),
            *GetNameSafe(Attacker));
        return;
    }

    ASkaldPlayerState* PlayerState = Player->GetPlayerState<ASkaldPlayerState>();
    ASkaldPlayerController* AttackerController = Cast<ASkaldPlayerController>(Attacker->GetController());
    if (AttackerController && AttackerController != Player)
    {
        UE_LOG(LogSkaldBattle, Warning, TEXT("[ManualRoll] Rejected roll from %s: attacker %s is owned by %s"),
            *GetNameSafe(Player),
            *GetNameSafe(Attacker),
            *GetNameSafe(AttackerController));
        return;
    }

    if (!AttackerController && PlayerState && PlayerState->Faction != ESkaldFaction::None && PlayerState->Faction != Attacker->Faction)
    {
        UE_LOG(LogSkaldBattle, Warning, TEXT("[ManualRoll] Rejected roll from %s: faction mismatch (Player=%d, Attacker=%d)"),
            *GetNameSafe(Player),
            static_cast<int32>(PlayerState->Faction),
            static_cast<int32>(Attacker->Faction));
        return;
    }

    const int32 ClampedValue = FMath::Clamp(RollValue, 1, 6);

    UE_LOG(LogSkaldBattle, Log, TEXT("[ManualRoll] Accepted %s roll %d for %s"),
        *GetNameSafe(Player),
        ClampedValue,
        *GetNameSafe(Attacker));

    // Note: physical dice values are authoritatively consumed by AFighterPawn::ProcessPhysicalDiceRollResults.
    // This endpoint is currently used as a server-side validation gate and telemetry hook.
}

void UGridBattleManager::ReportSimulatedAttackResolution(const FDiceRollResult& Result)
{
    ReportAttackResolution(nullptr, nullptr, Result);
}

void UGridBattleManager::ReportAttackRejected(AFighterPawn* Attacker, AFighterPawn* Defender, const FText& Reason)
{
    if (!Attacker)
    {
        return;
    }

    const FString ReasonString = Reason.ToString();
    UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] Attack rejected: %s -> %s | %s"),
        *DescribeFighter(Attacker), *DescribeFighter(Defender), ReasonString.IsEmpty() ? TEXT("<No Reason>") : *ReasonString);

    OnAttackRejected.Broadcast(Attacker, Defender, Reason);
}

bool UGridBattleManager::RegisterPendingFighterDeath(AFighterPawn* Fighter)
{
    if (!Fighter)
    {
        return false;
    }

    PendingFighterDeaths.AddUnique(Fighter);
    if (!Fighter->IsAlive() && Fighter->CarriedKit && GetWorld())
        if (auto* State = GetWorld()->GetGameState<ASkaldGameState>())
            State->DropArtifacts(Fighter);

    if (!IsAwaitingAttackPresentation())
    {
        ProcessPendingFighterDeaths();
    }

    return true;
}

bool UGridBattleManager::CanActivateFighter(AFighterPawn* Fighter) const
{
    if (bRoundPresentationPending)
    {
        return false;
    }

    if (bBattleConcluded || !Fighter)
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (BattleConcluded=%s, Fighter=%s)"),
            bBattleConcluded ? TEXT("true") : TEXT("false"), *DescribeFighter(Fighter));
        return false;
    }

    if (CurrentRound <= 0 || InitiativeWinnerFaction == ESkaldFaction::None)
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (Initiative not resolved. Round=%d Winner=%s) -> %s"),
            CurrentRound, *UEnum::GetValueAsString(InitiativeWinnerFaction), *DescribeFighter(Fighter));
        return false;
    }

    if (!Fighter->IsAlive() || !InitiativeOrder.Contains(Fighter))
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (Alive=%s, InOrder=%s) -> %s"),
            Fighter->IsAlive() ? TEXT("true") : TEXT("false"),
            InitiativeOrder.Contains(Fighter) ? TEXT("true") : TEXT("false"), *DescribeFighter(Fighter));
        return false;
    }

    if (ActiveFighter)
    {
        if (ActiveFighter == Fighter)
        {
            UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (Fighter already active) -> %s"),
                *DescribeFighter(Fighter));
            return false;
        }

        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (Another active fighter %s)"),
            *DescribeFighter(ActiveFighter));
        return false;
    }

    if (bAwaitingInitiativeRoll)
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (Awaiting initiative roll) -> %s"),
            *DescribeFighter(Fighter));
        return false;
    }

    if (IsAwaitingAttackPresentation())
    {
        UE_LOG(LogSkaldBattle, Verbose,
            TEXT("[Battle] CanActivateFighter rejected (Awaiting attack presentation) -> %s"),
            *DescribeFighter(Fighter));
        return false;
    }

    if (Fighter->HasActivatedThisRound())
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (Already activated this round) -> %s"),
            *DescribeFighter(Fighter));
        return false;
    }

    if (Fighter->bIsAttacker != bIsAttackerTurn)
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] CanActivateFighter rejected (Wrong side. bIsAttackerTurn=%s) -> %s"),
            bIsAttackerTurn ? TEXT("true") : TEXT("false"), *DescribeFighter(Fighter));
        return false;
    }

    return true;
}

bool UGridBattleManager::ActivateFighter(AFighterPawn* Fighter)
{
    if (!CanActivateFighter(Fighter))
    {
        UE_LOG(LogSkaldBattle, Warning, TEXT("[Battle] ActivateFighter failed for %s"), *DescribeFighter(Fighter));
        return false;
    }

    ActiveFighter = Fighter;
    CurrentTurn = InitiativeOrder.IndexOfByKey(Fighter);
    AFighterPawn* const ActivatedFighter = ActiveFighter;
    if (ActivatedFighter)
    {
        ActivatedFighter->BeginActivation();
        ActivatedFighter->OnKitActivation(IsSideAIControlled(ActivatedFighter->bIsAttacker));
    }
    OnActiveFighterChanged.Broadcast(ActiveFighter);
    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Fighter activated: %s (Round=%d, TurnIndex=%d, AttackerTurn=%s)"),
        *DescribeFighter(ActivatedFighter), CurrentRound, CurrentTurn, bIsAttackerTurn ? TEXT("true") : TEXT("false"));
    return ActivatedFighter != nullptr;
}

void UGridBattleManager::FinishActivation(AFighterPawn* Fighter, EGridActivationFinishReason Reason)
{
    if (bBattleConcluded)
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] FinishActivation ignored because battle concluded"));
        return;
    }

    AFighterPawn* FighterToFinish = Fighter ? Fighter : ActiveFighter;
    if (!FighterToFinish)
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] FinishActivation aborted (No fighter)"));
        return;
    }

    if (FighterToFinish->IsResolvingQueuedAttack())
    {
        TWeakObjectPtr<AFighterPawn> FighterPtr = FighterToFinish;
        FDeferredActivationFinish& DeferredRequest = DeferredActivationFinishes.FindOrAdd(FighterPtr);
        DeferredRequest.Reason = Reason;
        DeferredRequest.bWasAttacker = FighterToFinish->bIsAttacker;

        if (!DeferredFinishDelegateHandles.Contains(FighterPtr))
        {
            FDelegateHandle Handle = FighterToFinish->OnQueuedAttackFinalized.AddLambda(
                [this, FighterPtr]()
                {
                    HandleDeferredActivationFinalized(FighterPtr);
                });
            DeferredFinishDelegateHandles.Add(FighterPtr, Handle);
        }

        UE_LOG(LogSkaldBattle, Verbose,
            TEXT("[Battle] Deferring FinishActivation for %s until queued attack completes"),
            *DescribeFighter(FighterToFinish));
        return;
    }

    const bool bWasAttacker = FighterToFinish->bIsAttacker;

    if (Reason == EGridActivationFinishReason::Auto && !IsSideAIControlled(bWasAttacker))
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] Ignoring automatic FinishActivation for human-controlled %s"),
            bWasAttacker ? TEXT("attackers") : TEXT("defenders"));
        return;
    }

    if (IsAwaitingAttackPresentation())
    {
        EnqueueDeferredPresentationFinish(FighterToFinish, Reason);
        UE_LOG(LogSkaldBattle, Verbose,
            TEXT("[Battle] Deferring FinishActivation for %s until attack presentation completes"),
            *DescribeFighter(FighterToFinish));
        return;
    }

    const bool bWasActiveFighter = ActiveFighter == FighterToFinish;

    if (bWasActiveFighter)
    {
        ActiveFighter->FinishActivation();
        ActiveFighter = nullptr;
        UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Fighter finished activation: %s"), *DescribeFighter(FighterToFinish));
    }
    else if (InitiativeOrder.Contains(FighterToFinish))
    {
        FighterToFinish->FinishActivation();
        UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Manually finished activation for non-active fighter: %s"), *DescribeFighter(FighterToFinish));
    }

    EvaluateRoundProgress(bWasAttacker);

    if (bWasActiveFighter)
    {
        OnActiveFighterChanged.Broadcast(nullptr);
    }
}

void UGridBattleManager::HandleDeferredActivationFinalized(TWeakObjectPtr<AFighterPawn> FighterPtr)
{
    FDeferredActivationFinish Request;
    if (!DeferredActivationFinishes.RemoveAndCopyValue(FighterPtr, Request))
    {
        ClearDeferredActivationTracking(FighterPtr);
        return;
    }

    AFighterPawn* Fighter = FighterPtr.Get();
    ClearDeferredActivationTracking(FighterPtr);

    if (!Fighter)
    {
        UE_LOG(LogSkaldBattle, Verbose, TEXT("[Battle] Deferred activation target no longer valid; advancing state"));
        ActiveFighter = nullptr;
        EvaluateRoundProgress(Request.bWasAttacker);
        OnActiveFighterChanged.Broadcast(nullptr);
        return;
    }

    FinishActivation(Fighter, Request.Reason);
}

void UGridBattleManager::EnqueueDeferredPresentationFinish(AFighterPawn* Fighter, EGridActivationFinishReason Reason)
{
    if (!Fighter)
    {
        // Treat null entries as the active fighter at resolution time.
        Fighter = ActiveFighter;
    }

    if (!DeferredPresentationFinishes.IsEmpty())
    {
        for (FDeferredPresentationFinish& Existing : DeferredPresentationFinishes)
        {
            if (Existing.Fighter == Fighter)
            {
                Existing.Reason = Reason;
                return;
            }
        }
    }

    FDeferredPresentationFinish& Entry = DeferredPresentationFinishes.AddDefaulted_GetRef();
    Entry.Fighter = Fighter;
    Entry.Reason = Reason;
}

void UGridBattleManager::ProcessDeferredPresentationFinishes()
{
    if (IsAwaitingAttackPresentation() || DeferredPresentationFinishes.Num() == 0)
    {
        return;
    }

    TArray<FDeferredPresentationFinish> Requests = MoveTemp(DeferredPresentationFinishes);
    DeferredPresentationFinishes.Reset();

    for (const FDeferredPresentationFinish& Request : Requests)
    {
        AFighterPawn* Fighter = Request.Fighter.Get();
        FinishActivation(Fighter, Request.Reason);
    }
}

void UGridBattleManager::ProcessPendingFighterDeaths()
{
    if (PendingFighterDeaths.Num() == 0)
    {
        return;
    }

    TArray<TWeakObjectPtr<AFighterPawn>> FightersToHandle = MoveTemp(PendingFighterDeaths);
    PendingFighterDeaths.Reset();

    for (const TWeakObjectPtr<AFighterPawn>& FighterPtr : FightersToHandle)
    {
        AFighterPawn* Fighter = FighterPtr.Get();
        if (!Fighter)
        {
            continue;
        }

        if (Fighter->IsActorBeingDestroyed())
        {
            continue;
        }

        if (UWorld* World = Fighter->GetWorld())
        {
            const TWeakObjectPtr<AFighterPawn> LocalPtr = Fighter;
            World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([LocalPtr]()
            {
                if (AFighterPawn* FighterPawn = LocalPtr.Get())
                {
                    if (!FighterPawn->IsActorBeingDestroyed())
                    {
                        FighterPawn->Destroy();
                    }
                }
            }));
            continue;
        }

        Fighter->Destroy();
    }
}

void UGridBattleManager::ExpireAttackPresentation()
{
    if (PendingAttackPresentationCount > 0)
    {
        UE_LOG(LogSkaldBattle, Warning, TEXT("Attack presentation timed out; resuming combat."));
        PendingAttackPresentationCount = 1;
        NotifyAttackPresentationComplete();
    }
}

void UGridBattleManager::NotifyAttackPresentationComplete()
{
    if (PendingAttackPresentationCount <= 0)
    {
        UE_LOG(LogSkaldBattle, Verbose,
            TEXT("[Battle] Received attack presentation completion with no pending presentations."));
        PendingAttackPresentationCount = 0;
        ProcessDeferredPresentationFinishes();
        ProcessPendingFighterDeaths();
        if (bRoundStartDeferred)
        {
            bRoundStartDeferred = false;
            StartRound();
        }
        return;
    }

    --PendingAttackPresentationCount;

    if (PendingAttackPresentationCount > 0)
    {
        return;
    }

    PendingAttackPresentationCount = 0;
    OnPresentationDrained.Broadcast();
    OnPresentationDrained.Clear();
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(AttackPresentationTimeout);
    }

    ProcessDeferredPresentationFinishes();
    ProcessPendingFighterDeaths();

    if (bRoundStartDeferred)
    {
        bRoundStartDeferred = false;
        StartRound();
    }
}

void UGridBattleManager::ClearDeferredActivationTracking(TWeakObjectPtr<AFighterPawn> FighterPtr)
{
    if (AFighterPawn* Fighter = FighterPtr.Get())
    {
        if (FDelegateHandle* Handle = DeferredFinishDelegateHandles.Find(FighterPtr))
        {
            Fighter->OnQueuedAttackFinalized.Remove(*Handle);
        }
    }

    DeferredFinishDelegateHandles.Remove(FighterPtr);
    DeferredActivationFinishes.Remove(FighterPtr);
}

bool UGridBattleManager::HasLivingFighters(bool bForAttackers) const
{
    for (AFighterPawn* Fighter : InitiativeOrder)
    {
        if (Fighter && Fighter->IsAlive() && Fighter->bIsAttacker == bForAttackers)
        {
            return true;
        }
    }
    return false;
}

bool UGridBattleManager::HasAvailableFighters(bool bForAttackers) const
{
    for (AFighterPawn* Fighter : InitiativeOrder)
    {
        if (!Fighter)
        {
            continue;
        }

        if (!Fighter->IsAlive() || Fighter->bIsAttacker != bForAttackers)
        {
            continue;
        }

        if (!Fighter->HasActivatedThisRound())
        {
            return true;
        }
    }
    return false;
}

void UGridBattleManager::EvaluateRoundProgress(bool bPreviousWasAttacker)
{
    if (bRoundPresentationPending)
    {
        return;
    }

    if (bBattleConcluded)
    {
        return;
    }

    if (CurrentRound <= 0)
    {
        ClearInactiveFighters();
        return;
    }

    if (bAwaitingInitiativeRoll || InitiativeWinnerFaction == ESkaldFaction::None)
    {
        UE_LOG(LogSkaldBattle, Verbose,
            TEXT("[Battle] EvaluateRoundProgress paused until initiative resolves (Round=%d, Awaiting=%s, Winner=%s)."),
            CurrentRound, bAwaitingInitiativeRoll ? TEXT("true") : TEXT("false"),
            *UEnum::GetValueAsString(InitiativeWinnerFaction));
        ClearInactiveFighters();
        return;
    }

    ClearInactiveFighters();

    if (!HasLivingFighters(true) || !HasLivingFighters(false))
    {
        EndBattle();
        return;
    }

    const bool bOpponentsRemain = HasAvailableFighters(!bPreviousWasAttacker);
    const bool bCurrentRemain = HasAvailableFighters(bPreviousWasAttacker);

    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] EvaluateRoundProgress: PreviousWasAttacker=%s, CurrentRemain=%s, OpponentsRemain=%s"),
        bPreviousWasAttacker ? TEXT("true") : TEXT("false"),
        bCurrentRemain ? TEXT("true") : TEXT("false"),
        bOpponentsRemain ? TEXT("true") : TEXT("false"));

    if (bOpponentsRemain)
    {
        bIsAttackerTurn = !bPreviousWasAttacker;
        UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Switching turn to %s"), bIsAttackerTurn ? TEXT("Attackers") : TEXT("Defenders"));
        UpdateGameStateRoundData();
        return;
    }

    if (bCurrentRemain)
    {
        bIsAttackerTurn = bPreviousWasAttacker;
        UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Keeping turn with %s"), bIsAttackerTurn ? TEXT("Attackers") : TEXT("Defenders"));
        UpdateGameStateRoundData();
        return;
    }

    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] No fighters remain with actions. Advancing to next round."));
    StartRound();
}

void UGridBattleManager::UpdateGameStateRoundData()
{
    if (UWorld* World = GetWorld())
    {
        if (ASkaldGameState* GameState = World->GetGameState<ASkaldGameState>())
        {
            GameState->SetBattleRoundState(CurrentRound, InitiativeWinnerFaction, CountAvailableActivations(true),
                                           CountAvailableActivations(false), bIsAttackerTurn);
        }
    }
}

int32 UGridBattleManager::CountAvailableActivations(bool bForAttackers) const
{
    int32 Remaining = 0;
    for (AFighterPawn* Fighter : InitiativeOrder)
    {
        if (!Fighter || !Fighter->IsAlive() || Fighter->bIsAttacker != bForAttackers)
        {
            continue;
        }

        if (!Fighter->HasActivatedThisRound())
        {
            ++Remaining;
        }
    }

    return Remaining;
}

void UGridBattleManager::ClearInactiveFighters()
{
    const bool bActiveInvalid = ActiveFighter && (!ActiveFighter->IsAlive() || !InitiativeOrder.Contains(ActiveFighter));

    const int32 BeforeCount = InitiativeOrder.Num();
    InitiativeOrder.RemoveAll([](AFighterPawn* Fighter)
    {
        return !Fighter || !Fighter->IsAlive();
    });
    const int32 Removed = BeforeCount - InitiativeOrder.Num();

    if (bActiveInvalid || (ActiveFighter && !InitiativeOrder.Contains(ActiveFighter)))
    {
        ActiveFighter = nullptr;
        OnActiveFighterChanged.Broadcast(nullptr);
    }

    if (Removed > 0)
    {
        UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Cleared %d inactive fighters from initiative order"), Removed);
    }
}

bool UGridBattleManager::IsSideAIControlled(bool bForAttackers) const
{
    const UWorld* World = GetWorld();
    if (!World)
    {
        return false;
    }

    const USkaldGameInstance* GameInstance = World->GetGameInstance<USkaldGameInstance>();
    int32 TargetPlayerId = INDEX_NONE;
    bool bPendingBattleAIFlag = false;
    FString ParticipantDisplayName;
    ESkaldFaction ParticipantFaction = ESkaldFaction::None;

    if (GameInstance)
    {
        FS_BattlePayload Battle = GameInstance->PendingBattle;
        if (const ASkaldGameState* SkaldGameState = World->GetGameState<ASkaldGameState>())
        {
            const FS_BattlePayload& ReplicatedBattle = SkaldGameState->GetActiveBattlePayload();
            if (ReplicatedBattle.AttackerPlayerID > 0 || ReplicatedBattle.DefenderPlayerID > 0 ||
                ReplicatedBattle.AttackerFaction != ESkaldFaction::None || ReplicatedBattle.DefenderFaction != ESkaldFaction::None)
            {
                Battle = ReplicatedBattle;
            }
        }

        TargetPlayerId = bForAttackers ? Battle.AttackerPlayerID : Battle.DefenderPlayerID;
        bPendingBattleAIFlag = bForAttackers ? Battle.bAttackerIsAI : Battle.bDefenderIsAI;
        ParticipantDisplayName = bForAttackers ? Battle.AttackerDisplayName : Battle.DefenderDisplayName;
        ParticipantFaction = bForAttackers ? Battle.AttackerFaction : Battle.DefenderFaction;

        if (bPendingBattleAIFlag)
        {
            return true;
        }

        if (TargetPlayerId <= 0 && ParticipantDisplayName.IsEmpty() && ParticipantFaction == ESkaldFaction::None)
        {
            UE_LOG(LogSkaldBattle, Verbose,
                TEXT("[Battle] Unable to resolve controller identity for %s; assuming player control until payload is populated."),
                bForAttackers ? TEXT("attackers") : TEXT("defenders"));
            return false;
        }
    }

    if (!GameInstance)
    {
        return false;
    }

    bool bMatchedPlayerState = false;
    if (const AGameStateBase* GameState = World->GetGameState())
    {
        auto MatchesDisplayName = [](const ASkaldPlayerState* PlayerState,
                                     const FString& TargetName) {
            if (!PlayerState || TargetName.IsEmpty())
            {
                return false;
            }

            FString CandidateName = PlayerState->PlayerDisplayName;
            if (CandidateName.IsEmpty())
            {
                CandidateName = PlayerState->GetResolvedPlayerName(TEXT("GridBattleManagerAIResolve"));
            }

            return !CandidateName.IsEmpty() && CandidateName.Equals(TargetName, ESearchCase::IgnoreCase);
        };

        auto ResolveFactionMatch = [&](ESkaldFaction Faction) -> const ASkaldPlayerState*
        {
            if (Faction == ESkaldFaction::None)
            {
                return nullptr;
            }

            const ASkaldPlayerState* UniqueMatch = nullptr;
            const ASkaldPlayerState* UniqueAIMatch = nullptr;
            int32 MatchCount = 0;
            int32 AIMatchCount = 0;

            for (APlayerState* PlayerState : GameState->PlayerArray)
            {
                if (const ASkaldPlayerState* SkaldPlayerState = Cast<ASkaldPlayerState>(PlayerState))
                {
                    if (SkaldPlayerState->Faction != Faction)
                    {
                        continue;
                    }

                    ++MatchCount;
                    if (!UniqueMatch)
                    {
                        UniqueMatch = SkaldPlayerState;
                    }

                    if (SkaldPlayerState->bIsAI)
                    {
                        ++AIMatchCount;
                        if (!UniqueAIMatch)
                        {
                            UniqueAIMatch = SkaldPlayerState;
                        }
                    }
                }
            }

            if (MatchCount == 1)
            {
                return UniqueMatch;
            }

            if (MatchCount > 1 && UniqueAIMatch && AIMatchCount == 1)
            {
                return UniqueAIMatch;
            }

            return nullptr;
        };

        for (APlayerState* PlayerState : GameState->PlayerArray)
        {
            if (const ASkaldPlayerState* SkaldPlayerState = Cast<ASkaldPlayerState>(PlayerState))
            {
                const int32 StablePlayerId = SkaldPlayerState->GetStablePlayerId();
                const int32 RuntimePlayerId = SkaldPlayerState->GetPlayerId();
                if (TargetPlayerId > 0 &&
                    (StablePlayerId == TargetPlayerId || RuntimePlayerId == TargetPlayerId))
                {
                    bMatchedPlayerState = true;
                    return SkaldPlayerState->bIsAI;
                }
            }
        }

        if (!bMatchedPlayerState && !ParticipantDisplayName.IsEmpty())
        {
            for (APlayerState* PlayerState : GameState->PlayerArray)
            {
                if (const ASkaldPlayerState* SkaldPlayerState = Cast<ASkaldPlayerState>(PlayerState))
                {
                    if (MatchesDisplayName(SkaldPlayerState, ParticipantDisplayName))
                    {
                        bMatchedPlayerState = true;
                        return SkaldPlayerState->bIsAI;
                    }
                }
            }
        }

        if (!bMatchedPlayerState)
        {
            if (const ASkaldPlayerState* FactionMatch = ResolveFactionMatch(ParticipantFaction))
            {
                bMatchedPlayerState = true;
                return FactionMatch->bIsAI;
            }
        }
    }

    if (!bMatchedPlayerState)
    {
        UE_LOG(LogSkaldBattle, Warning, TEXT("[Battle] Unable to resolve controller for %s; assuming %s control."),
            bForAttackers ? TEXT("attackers") : TEXT("defenders"),
            bPendingBattleAIFlag ? TEXT("AI") : TEXT("player"));
        return bPendingBattleAIFlag;
    }

    return bPendingBattleAIFlag;
}

void UGridBattleManager::EndBattle()
{
    if (bBattleConcluded)
    {
        return;
    }
    bBattleConcluded = true;
    ResetInitiativeTimers();
    if (auto* BoardState = GetWorld() ? GetWorld()->GetGameState<ASkaldGameState>() : nullptr) {
        BoardState->ArtifactDrops = 0;
        BoardState->ArtifactPlanning = 0;
        BoardState->GetWorldTimerManager().ClearTimer(BoardState->ArtifactDeadline);
    }

    AttackerSurvivorUnitCount = 0;
    DefenderSurvivorUnitCount = 0;
    AttackerSurvivorArmyCost = 0;
    DefenderSurvivorArmyCost = 0;
    for (auto& Row : DefenceReport) if (!Row.bWithdrew) { Row.HP=0; Row.Kit=0; }
    int32 GuardSurvivors = 0;
    TArray<int32> EntryHealth;
    for (auto& Row : CompanyReport) {
        EntryHealth.Add(Row.HP);
        if (Row.bWithdrew) continue;
        Row.HP=0;
        Row.Kit=0;
    }

    for (AFighterPawn* Fighter : InitiativeOrder)
    {
        if (Fighter && Fighter->IsAlive())
        {
            if (Fighter->bIsAttacker)
            {
                ++AttackerSurvivorUnitCount;
                AttackerSurvivorArmyCost += Fighter->Stats.ArmyCost;
                if (CompanyReport.IsValidIndex(Fighter->CampaignIndex)) {
                    auto& Row=CompanyReport[Fighter->CampaignIndex];
                    Row.HP=FMath::Clamp(int32(Fighter->Stats.Health),1,Row.Maximum);
                    Row.Kit=Fighter->CarriedKit;
                    Row.bHurt=Fighter->bCampaignDamage || Row.HP<EntryHealth[Fighter->CampaignIndex];
                }
            }
            else
            {
                if (DefenceReport.IsValidIndex(Fighter->DefenceIndex)) {
                    auto& Survivor=DefenceReport[Fighter->DefenceIndex];
                    Survivor.HP=Fighter->Stats.Health;
                    Survivor.Kit=Fighter->CarriedKit;
                }
                ++DefenderSurvivorUnitCount;
                DefenderSurvivorArmyCost += Fighter->Stats.ArmyCost;
                if (Fighter->bCapitalGarrison) GuardSurvivors += Fighter->Stats.ArmyCost;
            }
        }
    }

    if (const auto* Campaign = GetWorld() ? GetWorld()->GetGameInstance<USkaldGameInstance>() : nullptr)
    {
        const auto& Uprising = Campaign->PendingBattle;
        const bool Siege=Uprising.IsCapitalAttack && !Uprising.bRevolt;
        for (auto& Row : CompanyReport)
            Row.Deeds=SkaldLegend::Earned(Row,!Uprising.bRevolt,true,
                AttackerSurvivorUnitCount>0 && DefenderSurvivorUnitCount==0,Siege,
                AttackerInitialArmyCost,DefenderInitialArmyCost);
        for (auto& Row : DefenceReport)
            Row.Deeds=SkaldLegend::Earned(Row,!Uprising.bNeutralDefence,true,
                DefenderSurvivorUnitCount>0 && AttackerSurvivorUnitCount==0,Siege,
                DefenderInitialArmyCost,AttackerInitialArmyCost);
        if (Uprising.bRevolt && Uprising.RevoltGarrison > 0)
        {
            // The overview derives the refilled garrison from the combined survivors.
            const int32 GuardLost = Uprising.RevoltGarrison - GuardSurvivors;
            const int32 RegularLeft = DefenderSurvivorArmyCost - GuardSurvivors;
            UE_LOG(LogTemp, Display, TEXT("[RevoltPools] GuardLost=%d RegularLost=%d GuardLeft=%d RegularLeft=%d"),
                GuardLost, Uprising.DefenderArmyCount - Uprising.RevoltGarrison - RegularLeft,
                GuardSurvivors, RegularLeft);
        }
    }

    ESkaldFaction Winner = ESkaldFaction::None;
    if (AttackerSurvivorUnitCount > 0 && DefenderSurvivorUnitCount <= 0)
    {
        Winner = AttackerTeam.Num() > 0 ? AttackerTeam[0].Faction : ESkaldFaction::None;
    }
    else if (DefenderSurvivorUnitCount > 0 && AttackerSurvivorUnitCount <= 0)
    {
        Winner = DefenderTeam.Num() > 0 ? DefenderTeam[0].Faction : ESkaldFaction::None;
    }

    const int32 AttackerCasualties = AttackerInitialArmyCost - AttackerSurvivorArmyCost - Withdrawals.Attack;
    const int32 DefenderCasualties = DefenderInitialArmyCost - DefenderSurvivorArmyCost - Withdrawals.Defence;

    BattleConclusionWinner = Winner;
    BattleConclusionAttackerCasualties = AttackerCasualties;
    BattleConclusionDefenderCasualties = DefenderCasualties;

    ActiveFighter = nullptr;
    OnActiveFighterChanged.Broadcast(nullptr);

    UWorld* World = GetWorld();
    if (World && BattleConclusionBroadcastDelaySeconds > 0.f)
    {
        World->GetTimerManager().SetTimer(BattleConclusionTimerHandle, this, &UGridBattleManager::BroadcastBattleConcluded,
            BattleConclusionBroadcastDelaySeconds, false);
    }
    else
    {
        BroadcastBattleConcluded();
    }
}

void UGridBattleManager::BroadcastBattleConcluded()
{
    if (!bBattleConcluded || bBattleConclusionBroadcasted)
    {
        return;
    }
    bBattleConclusionBroadcasted = true;

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(BattleConclusionTimerHandle);
    }

    UE_LOG(LogSkaldBattle, Log, TEXT("[Battle] Battle ended. Winner=%s, AttackerCasualties=%d, DefenderCasualties=%d"),
        *UEnum::GetValueAsString(BattleConclusionWinner), BattleConclusionAttackerCasualties, BattleConclusionDefenderCasualties);
    OnBattleEnded.Broadcast(BattleConclusionWinner, BattleConclusionAttackerCasualties, BattleConclusionDefenderCasualties);
} // ends BroadcastBattleConcluded()

// ============================================================
// Manual Dice Roll UI Integration (Player HUD control)
// ============================================================

void UGridBattleManager::ShowAttackRollButtonForPlayer(AFighterPawn* Attacker)
{
    if (!Attacker)
    {
        UE_LOG(LogTemp, Warning, TEXT("GridBattleManager::ShowAttackRollButtonForPlayer called with null Attacker"));
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        UE_LOG(LogTemp, Warning, TEXT("GridBattleManager::ShowAttackRollButtonForPlayer: No valid world"));
        return;
    }

    if (World->GetNetMode() == NM_Client)
    {
        UE_LOG(LogTemp, Warning, TEXT("GridBattleManager::ShowAttackRollButtonForPlayer called on client; ignoring."));
        return;
    }

    const bool bIsAIControlled = Attacker->IsAIControlledParticipant();

    TArray<ASkaldPlayerController*> TargetControllers;
    // AI initiated attacks should still be presented to any human opponents so
    // their clients can drive the camera pan and arena spawn before the dice roll
    // resolves. Extend the gather call to include opposing controllers in that
    // case.
    GatherOwningPlayerControllers(World, Attacker, TargetControllers, bIsAIControlled);

    const bool bHasHumanPresenter = TargetControllers.Num() > 0;

    if (bIsAIControlled)
    {
        const bool bHasDicePresenter = Attacker->GetDiceManager() != nullptr;
        Attacker->SetAIManualRollHasPresenter(bHasHumanPresenter && bHasDicePresenter);

        if (!bHasDicePresenter)
        {
            UE_LOG(LogTemp, Warning, TEXT("GridBattleManager::ShowAttackRollButtonForPlayer: %s cannot locate a dice manager; scheduling fallback."),
                *GetNameSafe(Attacker));
            ScheduleAutoManualAttackRoll(Attacker);
            Attacker->RequestAIAutoManualAttackRoll();
            return;
        }

        ClearAutoManualAttackRoll(Attacker);
        Attacker->CancelAIDiceRollDelay();

        if (!bHasHumanPresenter)
        {
            UE_LOG(LogTemp, Verbose,
                TEXT("GridBattleManager::ShowAttackRollButtonForPlayer: No human presenters for AI attacker %s; triggering automatic roll."),
                *GetNameSafe(Attacker));
            Attacker->RequestAIAutoManualAttackRoll();
            return;
        }

        for (ASkaldPlayerController* PC : TargetControllers)
        {
            if (!PC)
            {
                continue;
            }

            UE_LOG(LogTemp, Warning, TEXT("[ManualDice] GridBattleManager calling ClientShowAttackRollButton for AI attacker %s (Controller=%s)"),
                *GetNameSafe(Attacker), *GetNameSafe(PC));

            PC->ClientShowAttackRollButton(Attacker, /*bAutoTriggerRoll*/ true);
        }

        Attacker->RequestAIAutoManualAttackRoll();
        return;
    }

    Attacker->SetAIManualRollHasPresenter(bHasHumanPresenter);

    if (TargetControllers.Num() == 0)
    {
        UE_LOG(LogTemp, Log,
            TEXT("GridBattleManager::ShowAttackRollButtonForPlayer: No eligible player controller for %s (Faction=%s). Scheduling auto roll."),
            *GetNameSafe(Attacker), *UEnum::GetValueAsString(Attacker->Faction));

        ScheduleAutoManualAttackRoll(Attacker);
        return;
    }

    ClearAutoManualAttackRoll(Attacker);

    for (ASkaldPlayerController* PC : TargetControllers)
    {
        if (!PC)
        {
            continue;
        }

        UE_LOG(LogTemp, Warning, TEXT("[ManualDice] GridBattleManager calling ClientShowAttackRollButton for %s (Controller=%s)"),
            *GetNameSafe(Attacker), *GetNameSafe(PC));

        PC->ClientShowAttackRollButton(Attacker, /*bAutoTriggerRoll*/ false);
    }
}

void UGridBattleManager::HideAttackRollButton()
{
    HideAttackRollButtonForFighter(nullptr);
}

void UGridBattleManager::HideAttackRollButtonForFighter(AFighterPawn* Attacker)
{
    UWorld* World = GetWorld();
    if (!World)
    {
        UE_LOG(LogTemp, Warning, TEXT("GridBattleManager::HideAttackRollButton: No valid world"));
        return;
    }

    if (World->GetNetMode() == NM_Client)
    {
        ASkaldPlayerController* LocalController = Cast<ASkaldPlayerController>(UGameplayStatics::GetPlayerController(World, 0));
        if (!LocalController)
        {
            UE_LOG(LogTemp, Warning, TEXT("GridBattleManager::HideAttackRollButton (client): No valid local controller"));
            return;
        }

        if (UBattleHUDWidget* HUD = LocalController->GetBattleHUD())
        {
            UE_LOG(LogTemp, Warning, TEXT("[ManualDice] GridBattleManager::HideAttackRollButton (client) - Hiding roll button"));
            HUD->SetAttackRollButtonVisibility(false);
        }
        return;
    }

    TArray<ASkaldPlayerController*> TargetControllers;
    const bool bIncludeOpposing = Attacker && Attacker->IsAIControlledParticipant();
    GatherOwningPlayerControllers(World, Attacker, TargetControllers, bIncludeOpposing);

    if (TargetControllers.Num() == 0)
    {
        UE_LOG(LogTemp, Verbose,
            TEXT("GridBattleManager::HideAttackRollButton: No player controllers to notify for %s (Faction=%s)"),
            *GetNameSafe(Attacker), Attacker ? *UEnum::GetValueAsString(Attacker->Faction) : TEXT("<None>"));
        return;
    }

    for (ASkaldPlayerController* PC : TargetControllers)
    {
        if (!PC)
        {
            continue;
        }

        UE_LOG(LogTemp, Warning, TEXT("[ManualDice] GridBattleManager::HideAttackRollButton - Hiding roll button for %s"),
            *GetNameSafe(PC));
        PC->ClientHideAttackRollButton();
    }
}

void UGridBattleManager::ScheduleAutoManualAttackRoll(AFighterPawn* Attacker)
{
    if (!Attacker)
    {
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    if (!Attacker->IsAwaitingPhysicalAttackRoll())
    {
        return;
    }

    const TWeakObjectPtr<AFighterPawn> AttackerPtr(Attacker);
    FTimerHandle& TimerHandle = PendingAutoManualAttackRolls.FindOrAdd(AttackerPtr);
    World->GetTimerManager().ClearTimer(TimerHandle);

    FTimerDelegate Delegate = FTimerDelegate::CreateUObject(
        this, &UGridBattleManager::HandleAutoManualAttackRoll, AttackerPtr);
    World->GetTimerManager().SetTimer(
        TimerHandle, Delegate, AutoManualAttackRollDelaySeconds, /*bLoop*/ false);
}

void UGridBattleManager::ClearAutoManualAttackRoll(AFighterPawn* Attacker)
{
    if (!Attacker)
    {
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    const TWeakObjectPtr<AFighterPawn> AttackerPtr(Attacker);
    if (FTimerHandle* TimerHandle = PendingAutoManualAttackRolls.Find(AttackerPtr))
    {
        World->GetTimerManager().ClearTimer(*TimerHandle);
        PendingAutoManualAttackRolls.Remove(AttackerPtr);
    }
}

void UGridBattleManager::HandleAutoManualAttackRoll(TWeakObjectPtr<AFighterPawn> AttackerPtr)
{
    UWorld* World = GetWorld();
    if (World)
    {
        if (FTimerHandle* TimerHandle = PendingAutoManualAttackRolls.Find(AttackerPtr))
        {
            World->GetTimerManager().ClearTimer(*TimerHandle);
            PendingAutoManualAttackRolls.Remove(AttackerPtr);
        }
    }

    AFighterPawn* Attacker = AttackerPtr.Get();
    if (!Attacker || !Attacker->IsAwaitingPhysicalAttackRoll())
    {
        return;
    }

    // Let the fighter coordinate its AI manual roll timing. When the arena is
    // not yet ready this call simply marks the roll as pending and waits for
    // AFighterPawn::NotifyAIAttackPresentationReady to fire once the camera/dice
    // presentation has finished spawning. This mirrors the player flow and
    // prevents the dice manager from falling back to procedural results before
    // the physical arena is available (which previously produced duplicate
    // ApplyPhysicalRollResults logs for a single attack).
    Attacker->RequestAIAutoManualAttackRoll();
}
