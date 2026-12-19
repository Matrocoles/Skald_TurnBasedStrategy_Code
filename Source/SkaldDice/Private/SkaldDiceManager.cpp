#include "SkaldDiceManager.h"

#include "DiceRollArena.h"
#include "SkaldDiceD6.h"
#include "SkaldDiceModule.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

void USkaldDiceManager::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    ActiveRolls.Empty();
}

void USkaldDiceManager::Deinitialize()
{
    ResetMatchRolls();
    Super::Deinitialize();
}

void USkaldDiceManager::ResetMatchRolls()
{
    if (bDeterministic) DeterministicStream.Reset();
    if (UWorld* World = GetWorld())
    {
        for (TPair<FGuid, FActiveRoll>& Entry : ActiveRolls)
        {
            if (Entry.Value.CompletionTimerHandle.IsValid())
            {
                World->GetTimerManager().ClearTimer(Entry.Value.CompletionTimerHandle);
            }
            if (Entry.Value.UpdateTimerHandle.IsValid())
            {
                World->GetTimerManager().ClearTimer(Entry.Value.UpdateTimerHandle);
            }
            CleanupRollActors(Entry.Value);
        }
    }
    ActiveRolls.Empty();
    FinalizeDeferredInitiativeCleanup();
    DeferredInitiativeCleanups.Empty();
    SharedInitiativeArena.Reset();
    bHoldInitiativeDiceUntilRelease = false;
}

namespace
{
bool ShouldSpawnPhysicalDice(const UWorld* World, bool bForInitiative)
{
    if (!World)
    {
        return false;
    }

    if (!bForInitiative)
    {
        return true;
    }

    // Strategic initiative rolls now share a single, networked presentation, so
    // always spawn the arena regardless of net mode. Dedicated servers still
    // need the physical dice for authoritative results while clients render
    // their own presentation via the replicated RollId.
    return true;
}
}

FGuid USkaldDiceManager::RollDice_D6(int32 NumPlayerDice, int32 NumEnemyDice,
    bool bForInitiative, FLinearColor PlayerColor, FLinearColor EnemyColor,
    FGuid OverrideRollId)
{
    const int32 TotalDice = FMath::Max(NumPlayerDice, 0) + FMath::Max(NumEnemyDice, 0);
    if (TotalDice <= 0)
    {
        UE_LOG(LogSkaldDice, Warning, TEXT("RollDice_D6 called with no dice to roll."));
        return FGuid();
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        UE_LOG(LogSkaldDice, Error, TEXT("SkaldDiceManager has no world context."));
        return FGuid();
    }

    const float MinDuration = Config ? Config->RollDurationMin : 0.75f;
    const float MaxDuration = Config ? Config->RollDurationMax : 1.5f;
    const float Duration = FMath::Clamp(FMath::FRandRange(MinDuration, MaxDuration), MinDuration, MaxDuration);

    const FGuid RollId = OverrideRollId.IsValid() ? OverrideRollId : FGuid::NewGuid();
    FActiveRoll& Roll = AddRoll(NumPlayerDice, NumEnemyDice, Duration, RollId,
        bForInitiative, PlayerColor, EnemyColor);
    Roll.RollId = RollId;
    Roll.StartTime = World->GetTimeSeconds();
    Roll.Duration = Duration;
    Roll.bUseScriptedResults = false;
    Roll.ScriptedResults.Reset();

    const bool bSpawnedPhysical = ShouldSpawnPhysicalDice(World, bForInitiative) ? SpawnPhysicalRoll(Roll) : false;
    Roll.bSpawnedPhysicalDice = bSpawnedPhysical;

    OnDiceRollStarted.Broadcast(RollId);

    World->GetTimerManager().SetTimer(Roll.CompletionTimerHandle, FTimerDelegate::CreateUObject(this, &USkaldDiceManager::CompleteRoll, RollId), Duration, false);
    World->GetTimerManager().SetTimer(Roll.UpdateTimerHandle, FTimerDelegate::CreateUObject(this, &USkaldDiceManager::BroadcastInterim, RollId), 0.1f, true);

    if (!bSpawnedPhysical)
    {
        UE_LOG(LogSkaldDice, Verbose, TEXT("Falling back to procedural dice results for roll %s."), *RollId.ToString());
    }

    return RollId;
}

void USkaldDiceManager::SetConfig(UDiceRollConfig* InConfig)
{
    Config = InConfig;
    bDeterministic = Config && Config->bDeterministicSeed;
    if (bDeterministic)
    {
        DeterministicStream.Initialize(Config->Seed);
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
    if (!Roll || !Roll->bSpawnedPhysicalDice || !Roll->Arena.IsValid() || !Config) return false;
    bInitiative = Roll->bIsInitiative;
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
    if (ActiveRolls.Contains(RollId))
    {
        return RollId;
    }

    const float MinDuration = Config ? Config->RollDurationMin : 0.75f;
    const float MaxDuration = Config ? Config->RollDurationMax : 1.5f;
    const float Duration = DurationOverride > 0.f
        ? DurationOverride
        : FMath::Clamp(FMath::FRandRange(MinDuration, MaxDuration), MinDuration, MaxDuration);

    FActiveRoll& Roll = AddRoll(PlayerDice, EnemyDice, Duration, RollId,
        bForInitiative, FLinearColor::Transparent, FLinearColor::Transparent);
    Roll.RollId = RollId;
    Roll.StartTime = World->GetTimeSeconds();
    Roll.Duration = Duration;
    Roll.bUseScriptedResults = true;
    Roll.bSpawnedPhysicalDice = false;
    Roll.ScriptedResults.Reset(TotalDice);
    Roll.ScriptedResults.Append(PlayerResults);
    Roll.ScriptedResults.Append(EnemyResults);

    OnDiceRollStarted.Broadcast(RollId);

    World->GetTimerManager().SetTimer(Roll.CompletionTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::CompleteRoll, RollId),
        Duration, false);
    World->GetTimerManager().SetTimer(Roll.UpdateTimerHandle,
        FTimerDelegate::CreateUObject(this, &USkaldDiceManager::BroadcastInterim, RollId),
        0.1f, true);

    return RollId;
}

FGuid USkaldDiceManager::PlayScriptedRoll(const TArray<int32>& PlayerResults,
    const TArray<int32>& EnemyResults, bool bForInitiative, float DurationOverride,
    FLinearColor PlayerColor, FLinearColor EnemyColor, const FGuid& ForcedRollId)
{
    const int32 PlayerDice = PlayerResults.Num();
    const int32 EnemyDice = EnemyResults.Num();
    const int32 TotalDice = PlayerDice + EnemyDice;
    if (TotalDice <= 0)
    {
        UE_LOG(LogSkaldDice, Warning, TEXT("PlayScriptedRoll called with no results."));
        return FGuid();
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        UE_LOG(LogSkaldDice, Error, TEXT("SkaldDiceManager has no world context."));
        return FGuid();
    }

    const float MinDuration = Config ? Config->RollDurationMin : 0.75f;
    const float MaxDuration = Config ? Config->RollDurationMax : 1.5f;
    const float Duration = DurationOverride > 0.f ? DurationOverride : FMath::Clamp(FMath::FRandRange(MinDuration, MaxDuration), MinDuration, MaxDuration);

    const FGuid RollId = ForcedRollId.IsValid() ? ForcedRollId : FGuid::NewGuid();
    FActiveRoll& Roll = AddRoll(PlayerDice, EnemyDice, Duration, RollId,
        bForInitiative, PlayerColor, EnemyColor);
    Roll.RollId = RollId;
    Roll.StartTime = World->GetTimeSeconds();
    Roll.Duration = Duration;
    Roll.bUseScriptedResults = true;
    Roll.ScriptedResults.Reset(TotalDice);
    Roll.ScriptedResults.Append(PlayerResults);
    Roll.ScriptedResults.Append(EnemyResults);

    const bool bSpawnedPhysical = SpawnPhysicalRoll(Roll, &PlayerResults, &EnemyResults);
    Roll.bSpawnedPhysicalDice = bSpawnedPhysical;

    OnDiceRollStarted.Broadcast(RollId);

    World->GetTimerManager().SetTimer(Roll.CompletionTimerHandle, FTimerDelegate::CreateUObject(this, &USkaldDiceManager::CompleteRoll, RollId), Duration, false);
    World->GetTimerManager().SetTimer(Roll.UpdateTimerHandle, FTimerDelegate::CreateUObject(this, &USkaldDiceManager::BroadcastInterim, RollId), 0.1f, true);

    if (!bSpawnedPhysical)
    {
        UE_LOG(LogSkaldDice, Verbose, TEXT("Scripted roll %s is using fallback results."), *RollId.ToString());
    }

    return RollId;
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
    Entry.bIsInitiative = bForInitiative;
    Entry.bUseScriptedResults = false;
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

    TArray<int32> FinalResults;
    FinalResults.Reserve(Roll->TotalDice);

    if (Roll->Dice.Num() > 0)
    {
        auto GenerateFallbackFace = [this]()
        {
            return bDeterministic ? DeterministicStream.RandRange(1, 6) : FMath::RandRange(1, 6);
        };

        for (FActiveRoll::FDieState& DieState : Roll->Dice)
        {
            ASkaldDiceD6* DiceActor = DieState.Actor.Get();
            int32 Value = DieState.ResolvedValue;

            if (DiceActor)
            {
                const bool bShouldSnap = DieState.bSnapToDesiredValue && DieState.DesiredValue != INDEX_NONE;
                const bool bValueOutOfRange = Value == INDEX_NONE || Value < 1 || Value > 6;

                if (bShouldSnap && DieState.DesiredValue != Value)
                {
                    DiceActor->ForceFaceValue(DieState.DesiredValue, false);
                    Value = DieState.DesiredValue;
                }

                if (bValueOutOfRange)
                {
                    Value = DiceActor->SampleFaceValue();
                }
            }
            else if (Value == INDEX_NONE && DieState.DesiredValue != INDEX_NONE)
            {
                Value = DieState.DesiredValue;
            }

            if (Value == INDEX_NONE || Value < 1 || Value > 6)
            {
                Value = GenerateFallbackFace();
            }

            FinalResults.Add(FMath::Clamp(Value, 1, 6));
        }
    }
    else if (Roll->bUseScriptedResults && Roll->ScriptedResults.Num() == Roll->TotalDice)
    {
        FinalResults = Roll->ScriptedResults;
    }
    else
    {
        FinalResults = GenerateResults(Roll->TotalDice);
    }

    OnDiceRollCompleted.Broadcast(RollId, FinalResults);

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
    ActiveRolls.Remove(RollId);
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

    const float Duration = Roll->Duration;
    if (Config && Duration > 0.f && Elapsed >= Duration)
    {
        CompleteRoll(RollId);
    }
}

bool USkaldDiceManager::SpawnPhysicalRoll(FActiveRoll& Roll, const TArray<int32>* PlayerResults, const TArray<int32>* EnemyResults)
{
    if (!Config)
    {
        UE_LOG(LogSkaldDice, Verbose, TEXT("SpawnPhysicalRoll aborted: no dice roll config available."));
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
    PresentationArenas.RemoveAll([](const TWeakObjectPtr<ADiceRollArena>& Item) { return !Item.IsValid(); });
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
        Arena->SetActorTransform(ArenaTransform);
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

    auto SpawnDiceForSide = [&](bool bPlayerSide, int32 Count, const TArray<int32>* DesiredValues)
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

            FVector SpawnPosition = ArenaCenter;
            SpawnPosition.X += FMath::FRandRange(-SpawnSpread, SpawnSpread);
            SpawnPosition.Y += FMath::FRandRange(-SpawnSpread, SpawnSpread);

            const float DesiredHeight = FloorZ + HeightOffset;
            const float RandomVariance = FMath::FRandRange(-HeightOffset * 0.25f, HeightOffset * 0.25f);
            float SpawnZ = DesiredHeight + RandomVariance;
            SpawnZ = FMath::Clamp(SpawnZ, MinSpawnZ, MaxSpawnZ);
            SpawnPosition.Z = SpawnZ;

            const FRotator SpawnRotation(0.f, FMath::FRandRange(0.f, 360.f), 0.f);

            FActorSpawnParameters DiceParams;
            DiceParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            DiceParams.ObjectFlags |= RF_Transient;

            ASkaldDiceD6* Dice = World->SpawnActorDeferred<ASkaldDiceD6>(DiceClass, FTransform(SpawnRotation, SpawnPosition));
            if (!Dice)
            {
                UE_LOG(LogSkaldDice, Warning, TEXT("SpawnPhysicalRoll: failed to spawn dice of class %s."), *GetNameSafe(*DiceClass));
                continue;
            }

            Dice->InitialiseFromConfig(Config);
            Dice->SetOwningRollId(Roll.RollId);

            const int32 RequestedValue = (DesiredValues && DesiredValues->IsValidIndex(Index)) ? (*DesiredValues)[Index] : INDEX_NONE;
            const bool bAllowDesiredValue = !Roll.bIsInitiative || Roll.bUseScriptedResults;
            const int32 DesiredValue = bAllowDesiredValue ? RequestedValue : INDEX_NONE;
            Dice->SetDesiredFaceValue(DesiredValue);
            const bool bSnapToDesired = Roll.bIsInitiative;
            Dice->SetShouldSnapToDesired(bSnapToDesired);
            const FLinearColor AppliedTint = bPlayerSide ? PlayerTint : EnemyTint;
            Dice->ApplyTint(AppliedTint, Config ? Config->DiceTintParameter : FName("TintColor"));
            Dice->OnDiceSettled.AddDynamic(this, &USkaldDiceManager::HandleDieSettled);
            Dice->FinishSpawning(FTransform(SpawnRotation, SpawnPosition));

            const float LinearMagnitude = FMath::RandRange(Config->SpawnImpulseRange.X, Config->SpawnImpulseRange.Y);
            FVector LinearDirection = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(0.35f, 1.f)).GetSafeNormal();
            FVector LinearImpulse = LinearDirection * LinearMagnitude;

            if (Config && Config->SpawnPopImpulse > KINDA_SMALL_NUMBER)
            {
                LinearImpulse += FVector::UpVector * Config->SpawnPopImpulse;
            }

            const float AngularMagnitude = FMath::RandRange(Config->AngularImpulseRange.X, Config->AngularImpulseRange.Y);
            FVector AngularDirection = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)).GetSafeNormal();
            FVector AngularImpulse = AngularDirection * AngularMagnitude;

            // Leave rotational clearance and avoid launching overlapping bodies.
            // Search a deterministic grid only when the random position is crowded.
            const FBox Box = Dice->GetComponentsBoundingBox(false);
            const double Radius = Box.IsValid ? Box.GetExtent().Size() + 1.0 : 20.0;
            const FVector Room = (Extent - FVector(Radius)).ComponentMax(FVector::ZeroVector);
            const FVector Offset = Box.IsValid ? Box.GetCenter() - Dice->GetActorLocation() : FVector::ZeroVector;
            FVector Center = (SpawnPosition + Offset - ArenaCenter).BoundToBox(-Room, Room);
            auto Clearance = [&](const FVector& Point) {
                double Best = TNumericLimits<double>::Max();
                for (const auto& Previous : Roll.Dice)
                {
                    if (auto* Other = Previous.Actor.Get())
                    {
                        const FBox OtherBox = Other->GetComponentsBoundingBox(false);
                        if (OtherBox.IsValid)
                            Best = FMath::Min(Best, FVector::Distance(ArenaCenter + Point, OtherBox.GetCenter())
                                                  - OtherBox.GetExtent().Size() - Radius);
                    }
                }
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
                    const FVector Test(Room.X * X * .5, Room.Y * Y * .5, Layer ? Room.Z : StartHeight);
                    const double Score = Clearance(Test);
                    if (Score > Space) { Space = Score; Center = Test; }
                }
            }
            SpawnPosition = ArenaCenter + Center - Offset;
            Dice->LaunchDie(SpawnPosition, SpawnRotation, LinearImpulse, AngularImpulse);

            FActiveRoll::FDieState& DieState = Roll.Dice.AddDefaulted_GetRef();
            DieState.Actor = Dice;
            DieState.DesiredValue = (DesiredValue != INDEX_NONE) ? FMath::Clamp(DesiredValue, 1, 6) : INDEX_NONE;
            DieState.ResolvedValue = INDEX_NONE;
            DieState.bIsPlayerDie = bPlayerSide;
            DieState.bSnapToDesiredValue = bSnapToDesired;
        }
    };

    SpawnDiceForSide(true, Roll.PlayerDice, PlayerResults);
    SpawnDiceForSide(false, Roll.EnemyDice, EnemyResults);

    const bool bSpawnedAll = Roll.Dice.Num() == Roll.TotalDice;
    if (!bSpawnedAll)
    {
        UE_LOG(LogSkaldDice, Warning, TEXT("SpawnPhysicalRoll aborted: spawned %d of %d dice, cleaning up."), Roll.Dice.Num(), Roll.TotalDice);
        for (FActiveRoll::FDieState& DieState : Roll.Dice)
        {
            if (ASkaldDiceD6* Dice = DieState.Actor.Get())
            {
                Dice->OnDiceSettled.RemoveDynamic(this, &USkaldDiceManager::HandleDieSettled);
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
            Dice->OnDiceSettled.RemoveDynamic(this, &USkaldDiceManager::HandleDieSettled);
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
            Dice->OnDiceSettled.RemoveDynamic(this, &USkaldDiceManager::HandleDieSettled);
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

void USkaldDiceManager::HandleDieSettled(ASkaldDiceD6* Dice, int32 FaceValue)
{
    if (!Dice)
    {
        return;
    }

    const FGuid RollId = Dice->GetOwningRollId();
    if (!RollId.IsValid())
    {
        return;
    }

    FActiveRoll* Roll = ActiveRolls.Find(RollId);
    if (!Roll)
    {
        return;
    }

    for (FActiveRoll::FDieState& DieState : Roll->Dice)
    {
        if (DieState.Actor.Get() == Dice)
        {
            int32 FinalValue = FaceValue;
            if (FinalValue < 1 || FinalValue > 6)
            {
                FinalValue = Dice->SampleFaceValue();
            }

            const bool bShouldSnap = DieState.bSnapToDesiredValue && DieState.DesiredValue != INDEX_NONE;
            if (bShouldSnap && DieState.DesiredValue != FinalValue)
            {
                Dice->ForceFaceValue(DieState.DesiredValue, false);
                FinalValue = DieState.DesiredValue;
            }

            DieState.ResolvedValue = FMath::Clamp(FinalValue, 1, 6);
            break;
        }
    }

    bool bAllResolved = true;
    for (const FActiveRoll::FDieState& DieState : Roll->Dice)
    {
        if (DieState.ResolvedValue == INDEX_NONE)
        {
            bAllResolved = false;
            break;
        }
    }

    if (bAllResolved)
    {
        CompleteRoll(RollId);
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
