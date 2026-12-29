#include "SkaldDiceManager.h"

#include "DiceRollArena.h"
#include "SkaldDiceD6.h"
#include "SkaldDiceModule.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

void USkaldDiceManager::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    ActiveRolls.Empty();
    LaunchStream.GenerateNewSeed();
    FWorldDelegates::OnWorldCleanup.AddUObject(this, &USkaldDiceManager::OnWorldCleanup);
}

void USkaldDiceManager::Deinitialize()
{
    FWorldDelegates::OnWorldCleanup.RemoveAll(this);
    ResetMatchRolls();
    Super::Deinitialize();
}

void USkaldDiceManager::ResetMatchRolls()
{
    if (bDeterministic) DeterministicStream.Reset();
    for (TPair<FGuid, FActiveRoll>& Entry : ActiveRolls)
    {
        if (UWorld* World = Entry.Value.World.Get())
        {
            if (Entry.Value.CompletionTimerHandle.IsValid())
            {
                World->GetTimerManager().ClearTimer(Entry.Value.CompletionTimerHandle);
            }
            if (Entry.Value.UpdateTimerHandle.IsValid())
            {
                World->GetTimerManager().ClearTimer(Entry.Value.UpdateTimerHandle);
            }
        }
        CleanupRollActors(Entry.Value);
    }
    ActiveRolls.Empty();
    ExpiredRemoteRollDiceCounts.Empty();
    FinalizeDeferredInitiativeCleanup();
    DeferredInitiativeCleanups.Empty();
    SharedInitiativeArena.Reset();
    bHoldInitiativeDiceUntilRelease = false;
}

void USkaldDiceManager::OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
    if (!World || World->GetGameInstance() != GetGameInstance())
    {
        return;
    }
    ExpiredRemoteRollDiceCounts.Empty();
    for (auto It = ActiveRolls.CreateIterator(); It; ++It)
    {
        if (It.Value().World.Get() == World)
        {
            World->GetTimerManager().ClearTimer(It.Value().CompletionTimerHandle);
            World->GetTimerManager().ClearTimer(It.Value().UpdateTimerHandle);
            It.RemoveCurrent();
        }
    }
    for (auto It = DeferredInitiativeCleanups.CreateIterator(); It; ++It)
    {
        ADiceRollArena* Arena = It.Value().Arena.Get();
        if (!Arena || Arena->GetWorld() == World)
        {
            It.RemoveCurrent();
        }
    }
    if (SharedInitiativeArena.IsValid() && SharedInitiativeArena->GetWorld() == World)
    {
        SharedInitiativeArena.Reset();
    }
}

namespace
{
constexpr float SnapshotInterval = 0.1f;

bool IsValidFace(int32 Value)
{
    return Value >= 1 && Value <= 6;
}
}

FGuid USkaldDiceManager::RollDice_D6(int32 NumPlayerDice, int32 NumEnemyDice,
    bool bForInitiative, FLinearColor PlayerColor, FLinearColor EnemyColor,
    FGuid OverrideRollId)
{
    return StartAuthoritativeRoll(NumPlayerDice, NumEnemyDice, bForInitiative,
        PlayerColor, EnemyColor, OverrideRollId, {});
}

FGuid USkaldDiceManager::StartAuthoritativeRoll(int32 PlayerDice, int32 EnemyDice,
    bool bForInitiative, FLinearColor PlayerColor, FLinearColor EnemyColor,
    const FGuid& RequestedId, FSendRollSnapshot SendSnapshot)
{
    UWorld* World = GetWorld();
    if (!World || World->bIsTearingDown || World->GetNetMode() == NM_Client ||
        PlayerDice < 0 || EnemyDice < 0 || (PlayerDice == 0 && EnemyDice == 0))
    {
        return {};
    }

    const FGuid RollId = RequestedId.IsValid() ? RequestedId : FGuid::NewGuid();
    if (HasTrackedRoll(RollId))
    {
        return IsRollActive(RollId) ? RollId : FGuid();
    }

    FActiveRoll& Roll = AddRoll(PlayerDice, EnemyDice, 0.f, RollId,
        bForInitiative, PlayerColor, EnemyColor);
    Roll.ThrowStarted = Roll.StartTime;
    Roll.SendSnapshot = MoveTemp(SendSnapshot);
    Roll.bSpawnedPhysicalDice = SpawnPhysicalRoll(Roll);

    if (!Roll.bSpawnedPhysicalDice)
    {
        // Sprite-only configurations and unavailable physics use the original RNG path.
        const float MinDuration = Config ? Config->RollDurationMin : 0.75f;
        const float MaxDuration = Config ? Config->RollDurationMax : 1.5f;
        Roll.Duration = FMath::Max(FMath::FRandRange(MinDuration, MaxDuration), SnapshotInterval);
        World->GetTimerManager().SetTimer(Roll.CompletionTimerHandle,
            FTimerDelegate::CreateUObject(this, &USkaldDiceManager::CompleteRoll, RollId),
            Roll.Duration, false);
    }

    UE_LOG(LogSkaldDice, Log, TEXT("Dice roll %s started: dice=%d physical=%d initiative=%d"),
        *RollId.ToString(), Roll.TotalDice, Roll.bSpawnedPhysicalDice, bForInitiative);
    World->GetTimerManager().SetTimer(Roll.UpdateTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::BroadcastInterim, RollId),
        SnapshotInterval, true);
    OnDiceRollStarted.Broadcast(RollId);
    return RollId;
}

bool USkaldDiceManager::HasTrackedRoll(const FGuid& RollId) const
{
    return ActiveRolls.Contains(RollId) || RecentlyCompletedRolls.Contains(RollId);
}

bool USkaldDiceManager::GetRollPoses(const FGuid& RollId, TArray<FTransform>& Poses) const
{
    Poses.Reset();
    const FActiveRoll* Roll = ActiveRolls.Find(RollId);
    const ADiceRollArena* Arena = Roll ? Roll->Arena.Get() : nullptr;
    if (!Arena)
    {
        return false;
    }

    for (const FActiveRoll::FDieState& Die : Roll->Dice)
    {
        if (!Die.Actor.IsValid() || Die.Actor->GetActorTransform().ContainsNaN())
        {
            Poses.Reset();
            return false;
        }
        FTransform Pose = Die.Actor->GetActorTransform().GetRelativeTransform(Arena->GetActorTransform());
        Pose.SetScale3D(FVector::OneVector);
        Poses.Add(Pose);
    }
    return !Poses.IsEmpty();
}

void USkaldDiceManager::StartRemoteRoll(const FGuid& RollId, int32 PlayerDice, int32 EnemyDice,
    bool bForInitiative, FLinearColor PlayerColor, FLinearColor EnemyColor,
    const TArray<FTransform>& InitialPoses)
{
    UWorld* World = GetWorld();
    if (!World || World->GetNetMode() != NM_Client || !RollId.IsValid() || HasTrackedRoll(RollId))
    {
        return;
    }

    FActiveRoll& Roll = AddRoll(PlayerDice, EnemyDice, 0.f, RollId,
        bForInitiative, PlayerColor, EnemyColor);
    Roll.bRemotePresentation = true;
    if (!InitialPoses.IsEmpty() && SpawnPhysicalRoll(Roll))
    {
        Roll.bSpawnedPhysicalDice = true;
        ApplyRemotePoses(Roll, InitialPoses, true);
    }
    // Expire abandoned presentations without generating a client-side outcome.
    const float ThrowTimeout = Config ? FMath::Max(Config->PhysicalThrowTimeout, 1.f) : 5.f;
    const int32 ThrowCount = Config ? FMath::Clamp(Config->MaxPhysicalRetries, 0, 4) + 1 : 3;
    World->GetTimerManager().SetTimer(Roll.CompletionTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::CompleteRoll, RollId),
        ThrowTimeout * ThrowCount + 10.f, false);
    World->GetTimerManager().SetTimer(Roll.UpdateTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::BroadcastInterim, RollId),
        SnapshotInterval, true);
    OnDiceRollStarted.Broadcast(RollId);
}

void USkaldDiceManager::ApplyRemotePoses(FActiveRoll& Roll, const TArray<FTransform>& Poses, bool bImmediate)
{
    const ADiceRollArena* Arena = Roll.Arena.Get();
    if (!Arena || Poses.Num() != Roll.Dice.Num())
    {
        return;
    }
    for (int32 Index = 0; Index < Poses.Num(); ++Index)
    {
        if (ASkaldDiceD6* Die = Roll.Dice[Index].Actor.Get())
        {
            Die->SetPresentationPose(Poses[Index] * Arena->GetActorTransform(), bImmediate);
        }
    }
}

void USkaldDiceManager::UpdateRemoteRoll(const FGuid& RollId, const TArray<FTransform>& Poses)
{
    if (FActiveRoll* Roll = ActiveRolls.Find(RollId);
        Roll && Roll->bRemotePresentation && !Roll->bFinalReceived)
    {
        ApplyRemotePoses(*Roll, Poses, false);
    }
}

void USkaldDiceManager::FinishRemoteRoll(const FGuid& RollId, const TArray<FTransform>& Poses,
    const TArray<int32>& Results)
{
    FActiveRoll* Roll = ActiveRolls.Find(RollId);
    UWorld* World = GetWorld();
    const int32 ExpectedCount = Roll ? Roll->TotalDice : ExpiredRemoteRollDiceCounts.FindRef(RollId);
    if (!World || ExpectedCount <= 0 || Results.Num() != ExpectedCount ||
        Results.ContainsByPredicate([](int32 Value) { return !IsValidFace(Value); }))
    {
        return;
    }

    if (!Roll)
    {
        // Presentation expiry removes the actors. A reliable server result may still arrive.
        ExpiredRemoteRollDiceCounts.Remove(RollId);
        OnDiceRollCompleted.Broadcast(RollId, Results);
        return;
    }
    if (!Roll->bRemotePresentation || Roll->bFinalReceived)
    {
        return;
    }

    Roll->bFinalReceived = true;
    Roll->ScriptedResults = Results;
    if (Poses.IsEmpty())
    {
        for (const FActiveRoll::FDieState& Die : Roll->Dice)
        {
            if (Die.Actor.IsValid())
            {
                Die.Actor->SetActorHiddenInGame(true);
            }
        }
    }
    else
    {
        ApplyRemotePoses(*Roll, Poses, false);
    }
    World->GetTimerManager().SetTimer(Roll->CompletionTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::CompleteRoll, RollId),
        SnapshotInterval, false);
}

void USkaldDiceManager::SetConfig(UDiceRollConfig* InConfig)
{
    Config = InConfig;
    bDeterministic = Config && Config->bDeterministicSeed;
    if (bDeterministic)
    {
        DeterministicStream.Initialize(Config->Seed);
        LaunchStream.Initialize(Config->Seed ^ 0x4d3c2b1a);
    }
}

void USkaldDiceManager::SetHoldInitiativeDice(bool bHold)
{
    if (bHoldInitiativeDiceUntilRelease == bHold)
    {
        return;
    }

    bHoldInitiativeDiceUntilRelease = bHold;

    if (bHold)
    {
        SharedInitiativeArena.Reset();
    }
    else
    {
        ReleaseHeldInitiativeDice();
    }
}

void USkaldDiceManager::ReleaseHeldInitiativeDice()
{
    FinalizeDeferredInitiativeCleanup();
    DeferredInitiativeCleanups.Empty();
    SharedInitiativeArena.Reset();
}

TArray<int32> USkaldDiceManager::RollDiceBlocking_D6(int32 NumDice)
{
    return GenerateResults(FMath::Max(0, NumDice));
}

bool USkaldDiceManager::IsRollActive(const FGuid& RollId) const
{
    return RollId.IsValid() && ActiveRolls.Contains(RollId);
}

bool USkaldDiceManager::GetRollScene(const FGuid& Id, TArray<AActor*>& Actors,
                                     FVector& Extent, bool& bInitiative) const
{
    Actors.Reset();
    const auto* Roll = ActiveRolls.Find(Id);
    if (!Roll) return false;
    bInitiative = Roll->bIsInitiative;
    if (!Roll->bSpawnedPhysicalDice || !Roll->Arena.IsValid() || !Config) return false;
    Extent = Config->ArenaBounds.GetExtent();
    Actors.Add(Roll->Arena.Get());
    for (const auto& Die : Roll->Dice)
    {
        if (Die.Actor.IsValid()) Actors.Add(Die.Actor.Get());
    }
    return Actors.Num() > 1;
}

bool USkaldDiceManager::DidRollUsePhysicalDice(const FGuid& RollId) const
{
    if (const FActiveRoll* Roll = ActiveRolls.Find(RollId))
    {
        return Roll->bSpawnedPhysicalDice;
    }

    return false;
}

FGuid USkaldDiceManager::PlayScriptedRollWithoutPresentation(const TArray<int32>& PlayerResults,
    const TArray<int32>& EnemyResults, bool bForInitiative, float DurationOverride,
    const FGuid& ForcedRollId)
{
    const int32 PlayerDice = PlayerResults.Num();
    const int32 EnemyDice = EnemyResults.Num();
    const int32 TotalDice = PlayerDice + EnemyDice;
    if (TotalDice <= 0)
    {
        UE_LOG(LogSkaldDice, Warning, TEXT("PlayScriptedRollWithoutPresentation called with no results."));
        return FGuid();
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        UE_LOG(LogSkaldDice, Error, TEXT("SkaldDiceManager has no world context."));
        return FGuid();
    }

    const FGuid RollId = ForcedRollId.IsValid() ? ForcedRollId : FGuid::NewGuid();
    if (HasTrackedRoll(RollId))
    {
        return IsRollActive(RollId) ? RollId : FGuid();
    }

    const float MinDuration = Config ? Config->RollDurationMin : 0.75f;
    const float MaxDuration = Config ? Config->RollDurationMax : 1.5f;
    const float Duration = DurationOverride > 0.f
        ? DurationOverride
        : FMath::Clamp(FMath::FRandRange(MinDuration, MaxDuration), MinDuration, MaxDuration);

    FActiveRoll& Roll = AddRoll(PlayerDice, EnemyDice, Duration, RollId,
        bForInitiative, FLinearColor::Transparent, FLinearColor::Transparent);
    Roll.RollId = RollId;
    Roll.ScriptedResults.Reset(TotalDice);
    Roll.ScriptedResults.Append(PlayerResults);
    Roll.ScriptedResults.Append(EnemyResults);

    World->GetTimerManager().SetTimer(Roll.CompletionTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::CompleteRoll, RollId),
        Duration, false);
    World->GetTimerManager().SetTimer(Roll.UpdateTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::BroadcastInterim, RollId),
        0.1f, true);

    OnDiceRollStarted.Broadcast(RollId);

    return RollId;
}

FGuid USkaldDiceManager::PlayScriptedRoll(const TArray<int32>& PlayerResults,
    const TArray<int32>& EnemyResults, bool bForInitiative, float DurationOverride,
    FLinearColor PlayerColor, FLinearColor EnemyColor, const FGuid& ForcedRollId)
{
    // These values already exist (e.g. HUD replays). Present them through the result UI.
    return PlayScriptedRollWithoutPresentation(PlayerResults, EnemyResults, bForInitiative,
        DurationOverride, ForcedRollId);
}

float USkaldDiceManager::GetCleanupDelay() const
{
    if (!Config)
    {
        return 0.f;
    }

    return FMath::Max(Config->ArenaCleanupDelay, Config->DiceCleanupDelay);
}

USkaldDiceManager::FActiveRoll& USkaldDiceManager::AddRoll(int32 PlayerDice, int32 EnemyDice,
    float Duration, const FGuid& RollId, bool bForInitiative,
    FLinearColor PlayerColor, FLinearColor EnemyColor)
{
    FActiveRoll& Entry = ActiveRolls.FindOrAdd(RollId);
    Entry.RollId = RollId;
    Entry.PlayerDice = FMath::Max(PlayerDice, 0);
    Entry.EnemyDice = FMath::Max(EnemyDice, 0);
    Entry.TotalDice = Entry.PlayerDice + Entry.EnemyDice;
    Entry.Duration = Duration;
    Entry.World = GetWorld();
    Entry.StartTime = GetWorld()->GetTimeSeconds();
    Entry.bIsInitiative = bForInitiative;
    Entry.ScriptedResults.Reset();
    Entry.Dice.Reset();
    Entry.Arena.Reset();
    Entry.PlayerColor = PlayerColor;
    Entry.EnemyColor = EnemyColor;
    return Entry;
}

void USkaldDiceManager::CompleteRoll(FGuid RollId)
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    FActiveRoll* Roll = ActiveRolls.Find(RollId);
    if (!Roll)
    {
        return;
    }

    if (Roll->UpdateTimerHandle.IsValid())
    {
        World->GetTimerManager().ClearTimer(Roll->UpdateTimerHandle);
    }

    TArray<int32> FinalResults = MoveTemp(Roll->ScriptedResults);
    if (FinalResults.IsEmpty() && !Roll->bRemotePresentation)
    {
        FinalResults.Reserve(Roll->TotalDice);
        bool bAllPhysical = Roll->bSpawnedPhysicalDice;
        for (FActiveRoll::FDieState& Die : Roll->Dice)
        {
            const bool bValid = IsValidFace(Die.ResolvedValue);
            bAllPhysical &= bValid;
            FinalResults.Add(bValid ? Die.ResolvedValue : GenerateResults(1)[0]);
        }
        if (FinalResults.IsEmpty())
        {
            FinalResults = GenerateResults(Roll->TotalDice);
        }

        TArray<FTransform> FinalPoses;
        if (bAllPhysical)
        {
            GetRollPoses(RollId, FinalPoses);
        }
        else if (Roll->bSpawnedPhysicalDice)
        {
            // An exhausted recovery uses numeric presentation for the whole set.
            for (const FActiveRoll::FDieState& Die : Roll->Dice)
            {
                if (Die.Actor.IsValid())
                {
                    Die.Actor->SetActorHiddenInGame(true);
                    Die.Actor->SetActorEnableCollision(false);
                }
            }
        }
        if (Roll->SendSnapshot)
        {
            Roll->SendSnapshot(FinalPoses, FinalResults);
        }
        UE_LOG(LogSkaldDice, Log, TEXT("Dice roll %s submitted: dice=%d allPhysical=%d retries=%d"),
            *RollId.ToString(), FinalResults.Num(), bAllPhysical, Roll->PhysicalRetries);
#if !UE_BUILD_SHIPPING
        if (FParse::Param(FCommandLine::Get(), TEXT("SkaldDiceFairness")))
        {
            const FString Faces = FString::JoinBy(FinalResults, TEXT(","), [](int32 Face)
            {
                return FString::FromInt(Face);
            });
            UE_LOG(LogSkaldDice, Display,
                TEXT("[DiceFairness] Id=%s Mode=%s Config=%s Initiative=%d Faces=%s Retries=%d Elapsed=%.3f FaceDot=%.3f"),
                *RollId.ToString(),
                bAllPhysical ? TEXT("Physical") : (Roll->bSpawnedPhysicalDice ? TEXT("Recovery") : TEXT("Numeric")),
                *GetNameSafe(Config), Roll->bIsInitiative, *Faces, Roll->PhysicalRetries,
                World->GetTimeSeconds() - Roll->StartTime, Config ? Config->MinimumFaceUpDot : 0.f);
        }
#endif
    }

    if (Roll->CompletionTimerHandle.IsValid())
    {
        World->GetTimerManager().ClearTimer(Roll->CompletionTimerHandle);
    }

    if (Roll->bIsInitiative && bHoldInitiativeDiceUntilRelease)
    {
        QueueDeferredInitiativeCleanup(*Roll);
    }
    else
    {
        CleanupRollActors(*Roll);
    }
    if (Roll->bRemotePresentation && !Roll->bFinalReceived)
    {
        ExpiredRemoteRollDiceCounts.Add(RollId, Roll->TotalDice);
    }
    ActiveRolls.Remove(RollId);
    RecentlyCompletedRolls.Add(RollId);
    if (RecentlyCompletedRolls.Num() > 256)
    {
        ExpiredRemoteRollDiceCounts.Remove(RecentlyCompletedRolls[0]);
        RecentlyCompletedRolls.RemoveAt(0);
    }
    if (!FinalResults.IsEmpty())
    {
        OnDiceRollCompleted.Broadcast(RollId, FinalResults);
    }
}

void USkaldDiceManager::BroadcastInterim(FGuid RollId)
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    FActiveRoll* Roll = ActiveRolls.Find(RollId);
    if (!Roll)
    {
        return;
    }

    const float Elapsed = World->GetTimeSeconds() - Roll->StartTime;
    OnDiceInterimUpdate.Broadcast(RollId, Elapsed);

    Roll = ActiveRolls.Find(RollId);
    if (!Roll)
    {
        return;
    }
    if (Roll->bSpawnedPhysicalDice && !Roll->bRemotePresentation)
    {
        PollPhysicalRoll(RollId, *Roll, World->GetTimeSeconds());
    }
    else if (Roll->Duration > 0.f && Elapsed >= Roll->Duration)
    {
        CompleteRoll(RollId);
    }
}

bool USkaldDiceManager::SpawnPhysicalRoll(FActiveRoll& Roll)
{
    if (!Config || (!Roll.bRemotePresentation && !GetWorld()->GetPhysicsScene()))
    {
        UE_LOG(LogSkaldDice, Verbose, TEXT("SpawnPhysicalRoll aborted: no dice config or physics scene."));
        return false;
    }

    if (Config->bUseSpriteOnly)
    {
        UE_LOG(LogSkaldDice, Verbose, TEXT("SpawnPhysicalRoll aborted: active config '%s' is set to sprite-only."), *GetNameSafe(Config));
        return false;
    }

    if (!Config->ArenaClass || (!Config->PlayerDiceClass && !Config->EnemyDiceClass))
    {
        UE_LOG(LogSkaldDice, Warning, TEXT("SpawnPhysicalRoll aborted: config '%s' is missing an arena class or dice class."), *GetNameSafe(Config));
        return false;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        UE_LOG(LogSkaldDice, Error, TEXT("SpawnPhysicalRoll aborted: subsystem has no valid world."));
        return false;
    }

    // Use separate elevated stages for overlapping throws. The world camera
    // never enters these stages. Keep the shared initiative arena until release.
    const double Spacing = FMath::Max(5000.0, double(Config->ArenaBounds.GetExtent().GetMax()) * 6.0);
    FVector ArenaLocation(0, 0, 50000);
    PresentationArenas.RemoveAll([World](const TWeakObjectPtr<ADiceRollArena>& Item) {
        return !Item.IsValid() || Item->GetWorld() != World;
    });
    for (int32 Lane = 0; Lane <= PresentationArenas.Num(); ++Lane)
    {
        ArenaLocation.X = Lane * Spacing;
        if (!PresentationArenas.ContainsByPredicate([&](const TWeakObjectPtr<ADiceRollArena>& Item) {
            return FVector::DistSquared(Item->GetActorLocation(), ArenaLocation) < Spacing * Spacing * .5;
        })) break;
    }
    const FRotator ArenaRotation = FRotator::ZeroRotator;
    ADiceRollArena* Arena = ResolveInitiativeArenaForRoll(Roll);
    if (!Arena)
    {
        const FTransform ArenaTransform(ArenaRotation, ArenaLocation);

        FActorSpawnParameters ArenaParams;
        ArenaParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ArenaParams.ObjectFlags |= RF_Transient;

        Arena = World->SpawnActorDeferred<ADiceRollArena>(Config->ArenaClass, ArenaTransform);
        if (!Arena)
        {
            UE_LOG(LogSkaldDice, Warning, TEXT("SpawnPhysicalRoll aborted: failed to spawn arena of class %s."), *GetNameSafe(*Config->ArenaClass));
            return false;
        }

        Arena->FinishSpawning(ArenaTransform);
        Arena->SetActorLocationAndRotation(ArenaLocation, ArenaRotation);
        Arena->ConfigureArena(Config);
        PresentationArenas.Add(Arena);
        Roll.Arena = Arena;

        if (Roll.bIsInitiative && bHoldInitiativeDiceUntilRelease)
        {
            SharedInitiativeArena = Arena;
        }
    }
    const FVector ArenaCenter = Arena->GetActorLocation();
    const FVector Extent = Config->ArenaBounds.GetExtent();
    const float SpawnSpread = FMath::Max(Config->SpawnSpread, 10.f);
    const float HeightOffset = FMath::Max(Config->SpawnHeightOffset, 30.f);
    const float FloorZ = ArenaCenter.Z - Extent.Z;
    const float CeilingZ = ArenaCenter.Z + Extent.Z;
    const float MinSpawnZ = FloorZ + 10.f;
    float MaxSpawnZ = CeilingZ - 10.f;
    if (MaxSpawnZ <= MinSpawnZ)
    {
        MaxSpawnZ = MinSpawnZ + 1.f;
    }

    Roll.Dice.Reset();

    auto ResolveTint = [&](bool bPlayerSide) {
        const FLinearColor Requested = bPlayerSide ? Roll.PlayerColor : Roll.EnemyColor;
        if (Requested != FLinearColor::Transparent)
        {
            return Requested;
        }

        if (Config)
        {
            return bPlayerSide ? Config->PlayerTint : Config->EnemyTint;
        }

        return FLinearColor::White;
    };

    const FLinearColor PlayerTint = ResolveTint(true);
    const FLinearColor EnemyTint = ResolveTint(false);

    auto SpawnDiceForSide = [&](bool bPlayerSide, int32 Count)
    {
        if (Count <= 0)
        {
            return;
        }

        for (int32 Index = 0; Index < Count; ++Index)
        {
            TSubclassOf<ASkaldDiceD6> DiceClass = bPlayerSide ? Config->PlayerDiceClass : Config->EnemyDiceClass;
            if (!DiceClass)
            {
                DiceClass = Config->PlayerDiceClass ? Config->PlayerDiceClass : Config->EnemyDiceClass;
            }

            if (!DiceClass)
            {
                continue;
            }

            const FTransform SpawnTransform(Arena->GetActorLocation());

            FActorSpawnParameters DiceParams;
            DiceParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            DiceParams.ObjectFlags |= RF_Transient;

            ASkaldDiceD6* Dice = World->SpawnActorDeferred<ASkaldDiceD6>(DiceClass, SpawnTransform);
            if (!Dice)
            {
                UE_LOG(LogSkaldDice, Warning, TEXT("SpawnPhysicalRoll: failed to spawn dice of class %s."), *GetNameSafe(*DiceClass));
                continue;
            }

            Dice->InitialiseFromConfig(Config);
            Dice->SetOwningRollId(Roll.RollId);

            Dice->SetReplicates(false);
            const FLinearColor AppliedTint = bPlayerSide ? PlayerTint : EnemyTint;
            Dice->ApplyTint(AppliedTint, Config->DiceTintParameter);
            Dice->FinishSpawning(SpawnTransform);
            if (Roll.bRemotePresentation)
            {
                Dice->PreparePresentation();
            }
            else
            {
                if (!Dice->HasValidFaceMappings())
                {
                    UE_LOG(LogSkaldDice, Warning, TEXT("Dice roll %s: invalid D6 face mapping on %s"),
                        *Roll.RollId.ToString(), *GetNameSafe(DiceClass.Get()));
                    Dice->Destroy();
                    continue;
                }
                LaunchDie(*Dice, *Arena);
            }
            Roll.Dice.AddDefaulted_GetRef().Actor = Dice;
        }
    };

    SpawnDiceForSide(true, Roll.PlayerDice);
    SpawnDiceForSide(false, Roll.EnemyDice);

    const bool bSpawnedAll = Roll.Dice.Num() == Roll.TotalDice;
    if (!bSpawnedAll)
    {
        UE_LOG(LogSkaldDice, Warning, TEXT("SpawnPhysicalRoll aborted: spawned %d of %d dice, cleaning up."), Roll.Dice.Num(), Roll.TotalDice);
        for (FActiveRoll::FDieState& DieState : Roll.Dice)
        {
            if (ASkaldDiceD6* Dice = DieState.Actor.Get())
            {
                Dice->Destroy();
            }
        }

        if (ADiceRollArena* ArenaInstance = Roll.Arena.Get())
        {
            ArenaInstance->Destroy();
        }

        Roll.Dice.Reset();
        Roll.Arena.Reset();
    }

    return bSpawnedAll;
}

void USkaldDiceManager::CleanupRollActors(FActiveRoll& Roll)
{
    const float DiceDelay = Config ? FMath::Max(Config->DiceCleanupDelay, 0.f) : 0.5f;
    const float ArenaDelay = Config ? FMath::Max(Config->ArenaCleanupDelay, DiceDelay) : DiceDelay;

    for (FActiveRoll::FDieState& DieState : Roll.Dice)
    {
        if (ASkaldDiceD6* Dice = DieState.Actor.Get())
        {
            Dice->SetLifeSpan(DiceDelay);
        }
    }

    if (ADiceRollArena* Arena = Roll.Arena.Get())
    {
        Arena->SetLifeSpan(ArenaDelay);
    }

    Roll.Dice.Reset();
    Roll.Arena.Reset();
}

void USkaldDiceManager::QueueDeferredInitiativeCleanup(FActiveRoll& Roll)
{
    FDeferredInitiativeCleanup& Cleanup = DeferredInitiativeCleanups.FindOrAdd(Roll.RollId);
    Cleanup.Dice.Reset();
    Cleanup.Arena.Reset();
    Cleanup.DiceLifeSpan = Config ? FMath::Max(Config->DiceCleanupDelay, 0.f) : 0.5f;
    Cleanup.ArenaLifeSpan = Config ? FMath::Max(Config->ArenaCleanupDelay, Cleanup.DiceLifeSpan) : Cleanup.DiceLifeSpan;

    for (FActiveRoll::FDieState& DieState : Roll.Dice)
    {
        if (ASkaldDiceD6* Dice = DieState.Actor.Get())
        {
            Cleanup.Dice.Add(Dice);
        }
    }

    if (ADiceRollArena* Arena = Roll.Arena.Get())
    {
        Cleanup.Arena = Arena;
    }

    Roll.Dice.Reset();
    Roll.Arena.Reset();
}

void USkaldDiceManager::FinalizeDeferredInitiativeCleanup()
{
    for (TPair<FGuid, FDeferredInitiativeCleanup>& Entry : DeferredInitiativeCleanups)
    {
        FDeferredInitiativeCleanup& Cleanup = Entry.Value;

        for (TWeakObjectPtr<ASkaldDiceD6>& DiePtr : Cleanup.Dice)
        {
            if (ASkaldDiceD6* Dice = DiePtr.Get())
            {
                Dice->SetLifeSpan(Cleanup.DiceLifeSpan);
            }
        }

        if (ADiceRollArena* Arena = Cleanup.Arena.Get())
        {
            Arena->SetLifeSpan(Cleanup.ArenaLifeSpan);
        }
    }
}

bool USkaldDiceManager::ShouldReuseInitiativeArena() const
{
    return bHoldInitiativeDiceUntilRelease && SharedInitiativeArena.IsValid();
}

ADiceRollArena* USkaldDiceManager::ResolveInitiativeArenaForRoll(FActiveRoll& Roll)
{
    if (!Roll.bIsInitiative || !bHoldInitiativeDiceUntilRelease)
    {
        return nullptr;
    }

    if (SharedInitiativeArena.IsValid())
    {
        if (ADiceRollArena* Arena = SharedInitiativeArena.Get())
        {
            Roll.Arena = Arena;
            return Arena;
        }

        SharedInitiativeArena.Reset();
    }

    return nullptr;
}

void USkaldDiceManager::LaunchDie(ASkaldDiceD6& Die, const ADiceRollArena& Arena)
{
    const FVector Extent = Config->ArenaBounds.GetExtent();
    const float SpreadX = FMath::Clamp(Config->SpawnSpread, 0.f, Extent.X * 0.65f);
    const float SpreadY = FMath::Clamp(Config->SpawnSpread, 0.f, Extent.Y * 0.65f);
    const float Height = FMath::Clamp(Config->SpawnHeightOffset, 1.f, Extent.Z * 1.5f);
    const FBox DieBox = Die.GetComponentsBoundingBox(false);
    const double Radius = DieBox.IsValid ? DieBox.GetExtent().Size() + 1.0 : 20.0;
    const FVector Room = (Extent - FVector(Radius)).ComponentMax(FVector::ZeroVector);
    const FVector Origin = Arena.GetActorLocation();
    FVector Center = FVector(LaunchStream.FRandRange(-SpreadX, SpreadX),
        LaunchStream.FRandRange(-SpreadY, SpreadY),
        -Extent.Z + Height * LaunchStream.FRandRange(0.8f, 1.2f)).BoundToBox(-Room, Room);
    TArray<FBox> NearbyDice;
    for (TActorIterator<ASkaldDiceD6> It(GetWorld()); It; ++It)
    {
        if (*It == &Die || FVector::DistSquared(It->GetActorLocation(), Origin) > FMath::Square(Extent.Size() * 2.0)) continue;
        const FBox Box = It->GetComponentsBoundingBox(false);
        if (Box.IsValid) NearbyDice.Add(Box);
    }
    auto Clearance = [&](const FVector& Point) {
        double Best = TNumericLimits<double>::Max();
        for (const FBox& Box : NearbyDice)
            Best = FMath::Min(Best, FVector::Distance(Origin + Point, Box.GetCenter()) - Box.GetExtent().Size() - Radius);
        return Best;
    };
    double Space = Clearance(Center);
    if (Space < 0.0)
    {
        const double StartHeight = Center.Z;
        for (int32 Layer = 0; Layer < 2; ++Layer)
            for (int32 X = -2; X <= 2; ++X)
                for (int32 Y = -2; Y <= 2; ++Y)
                {
                    const FVector Candidate(Room.X * X * .5, Room.Y * Y * .5, Layer ? Room.Z : StartHeight);
                    const double Score = Clearance(Candidate);
                    if (Score > Space) { Space = Score; Center = Candidate; }
                }
    }
    const FVector Position = Origin + Center;
    const FVector LinearDirection = FVector(LaunchStream.FRandRange(-1.f, 1.f),
        LaunchStream.FRandRange(-1.f, 1.f), LaunchStream.FRandRange(0.35f, 1.f)).GetSafeNormal();
    const FVector LinearImpulse = LinearDirection *
        LaunchStream.FRandRange(Config->SpawnImpulseRange.X, Config->SpawnImpulseRange.Y) +
        FVector::UpVector * Config->SpawnPopImpulse;
    const FVector AngularImpulse = LaunchStream.VRand() *
        LaunchStream.FRandRange(Config->AngularImpulseRange.X, Config->AngularImpulseRange.Y);
    const FRotator Rotation = FRotationMatrix::MakeFromZX(LaunchStream.VRand(), LaunchStream.VRand()).Rotator();
    Die.LaunchDie(Position, Rotation, LinearImpulse, AngularImpulse);
    UE_LOG(LogSkaldDice, Verbose, TEXT("Dice roll %s launched %s at %s with velocity impulses %s / %s"),
        *Die.GetOwningRollId().ToString(), *Die.GetName(), *Position.ToString(),
        *LinearImpulse.ToString(), *AngularImpulse.ToString());
}

void USkaldDiceManager::PollPhysicalRoll(FGuid RollId, FActiveRoll& Roll, float Now)
{
    const ADiceRollArena* Arena = Roll.Arena.Get();
    if (!Config)
    {
        CompleteRoll(RollId);
        return;
    }
    const FVector Extent = Config->ArenaBounds.GetExtent();
    const bool bTimedOut = Now - Roll.ThrowStarted >= FMath::Max(Config->PhysicalThrowTimeout, 1.f);
    bool bAllSettled = true;
    TArray<ASkaldDiceD6*, TInlineAllocator<12>> ToRethrow;
    for (FActiveRoll::FDieState& Entry : Roll.Dice)
    {
        ASkaldDiceD6* Die = Entry.Actor.Get();
        const FVector Position = Arena && Die ?
            Arena->GetActorTransform().InverseTransformPosition(Die->GetActorLocation()) : FVector(BIG_NUMBER);
        const bool bEscaped = Position.ContainsNaN() || FMath::Abs(Position.X) > Extent.X ||
            FMath::Abs(Position.Y) > Extent.Y || Position.Z < -Extent.Z - 5.f;
        const bool bAtRest = Die && Die->HasSettled() && !bEscaped;
        Entry.ResolvedValue = bAtRest ? Die->SampleFaceValue() : INDEX_NONE;
        if (!IsValidFace(Entry.ResolvedValue))
        {
            bAllSettled = false;
            if (Arena && Die && (bEscaped || bAtRest || bTimedOut))
            {
                UE_LOG(LogSkaldDice, Verbose, TEXT("Dice roll %s: die=%s at=%s settled=%d escaped=%d"),
                    *RollId.ToString(), *Die->GetName(), *Position.ToString(), bAtRest, bEscaped);
                ToRethrow.Add(Die);
            }
        }
    }

    if (bAllSettled)
    {
        for (const FActiveRoll::FDieState& Entry : Roll.Dice)
        {
            UE_LOG(LogSkaldDice, Verbose, TEXT("Dice roll %s settled %s face=%d"),
                *RollId.ToString(), *GetNameSafe(Entry.Actor.Get()), Entry.ResolvedValue);
            Entry.Actor->FinalizePhysicalFace(Entry.ResolvedValue);
        }
        CompleteRoll(RollId);
        return;
    }

    // Capture unresolved bodies only at a decision boundary, before a relaunch
    // changes their poses. Do not resample faces or consume the launch stream.
    const auto TraceDecision = [&](bool bRetry)
    {
#if !UE_BUILD_SHIPPING
        const UWorld* World = Roll.World.Get();
        for (int32 Index = 0; Index < Roll.Dice.Num(); ++Index)
        {
            const auto& Entry = Roll.Dice[Index];
            if (IsValidFace(Entry.ResolvedValue)) continue;
            ASkaldDiceD6* Die = Entry.Actor.Get();
            // Other unresolved dice may still be rolling when a cocked die is retried.
            if (bRetry && !ToRethrow.Contains(Die)) continue;
            UPrimitiveComponent* Body = Die ? Cast<UPrimitiveComponent>(Die->GetRootComponent()) : nullptr;
            const FVector Local = Arena && Die ?
                Arena->GetActorTransform().InverseTransformPosition(Die->GetActorLocation()) : FVector::ZeroVector;
            const bool bOutside = Local.ContainsNaN() || FMath::Abs(Local.X) > Extent.X ||
                FMath::Abs(Local.Y) > Extent.Y || Local.Z < -Extent.Z - 5.f;
            const TCHAR* Reason = !Arena ? TEXT("MissingArena") : !Die ? TEXT("MissingDie") :
                bOutside ? TEXT("Escaped") : Die->HasSettled() ? TEXT("InvalidFace") : TEXT("Unsettled");
            UE_LOG(LogSkaldDice, Log,
                TEXT("[DiceDecision] Id=%s Attempt=%d Index=%d Action=%s Reason=%s Timeout=%d Age=%.3f FrameMs=%.2f Sim=%d Awake=%d Speed=%.3f SpinDeg=%.3f Local=(%s) Rotation=(%s)"),
                *RollId.ToString(), Roll.PhysicalRetries + 1, Index, bRetry ? TEXT("Retry") : TEXT("Fallback"), Reason, bTimedOut,
                Now - Roll.ThrowStarted, World ? World->GetDeltaSeconds() * 1000.f : -1.f,
                Body && Body->IsSimulatingPhysics(), Body && Body->IsAnyRigidBodyAwake(),
                Body ? Body->GetPhysicsLinearVelocity().Size() : -1.0,
                Body ? Body->GetPhysicsAngularVelocityInDegrees().Size() : -1.0,
                *Local.ToString(), Die ? *Die->GetActorRotation().ToString() : TEXT("missing"));
        }
#endif
    };

    if (!ToRethrow.IsEmpty() && Roll.PhysicalRetries < FMath::Clamp(Config->MaxPhysicalRetries, 0, 4))
    {
        TraceDecision(true);
        ++Roll.PhysicalRetries;
        Roll.ThrowStarted = Now;
        UE_LOG(LogSkaldDice, Warning, TEXT("Dice roll %s rethrowing %d dice (timeout=%d retry=%d)"),
            *RollId.ToString(), ToRethrow.Num(), bTimedOut, Roll.PhysicalRetries);
        for (ASkaldDiceD6* Die : ToRethrow)
        {
            LaunchDie(*Die, *Arena);
        }
    }
    else if (bTimedOut || !Arena)
    {
        TraceDecision(false);
        UE_LOG(LogSkaldDice, Warning, TEXT("Dice roll %s exhausted physical recovery; unresolved dice use RNG"),
            *RollId.ToString());
        CompleteRoll(RollId);
        return;
    }

    if (Roll.SendSnapshot)
    {
        TArray<FTransform> Poses;
        if (GetRollPoses(RollId, Poses))
        {
            Roll.SendSnapshot(Poses, {});
        }
    }
}

TArray<int32> USkaldDiceManager::GenerateResults(int32 TotalDice)
{
    TArray<int32> Results;
    Results.Reserve(TotalDice);

    auto GenerateFace = [this]()
    {
        if (bDeterministic)
        {
            return DeterministicStream.RandRange(1, 6);
        }
        return FMath::RandRange(1, 6);
    };

    for (int32 Index = 0; Index < TotalDice; ++Index)
    {
        Results.Add(GenerateFace());
    }

    return Results;
}
