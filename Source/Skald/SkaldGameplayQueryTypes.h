#pragma once

#include "CoreMinimal.h"
#include "SkaldGameplayQueryTypes.generated.h"

UENUM(BlueprintType)
enum class ESkaldTacticalBlock : uint8
{
    None,
    Inactive,
    NoActions,
    Busy,
    Engaged,
    NoMovement,
    SameCell,
    NoGrid,
    Unreachable,
    InvalidTarget,
    FriendlyTarget,
    OutOfRange,
    BlockedLineOfSight,
    NoBattleContext
};

USTRUCT(BlueprintType)
struct FSkaldMovePreview
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    ESkaldTacticalBlock Block = ESkaldTacticalBlock::None;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 MovementBudget = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 PathCost = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    TArray<FIntPoint> Path;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    TArray<FIntPoint> Footprint;
};

USTRUCT(BlueprintType)
struct FSkaldAttackPreview
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    ESkaldTacticalBlock Block = ESkaldTacticalBlock::None;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 Distance = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 Range = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 ActionCost = 1;
};

USTRUCT(BlueprintType)
struct FSkaldBaseAttackOdds
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    bool bAvailable = false;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 DiceCount = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 HitThreshold = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    double HitChancePerDie = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    double AtLeastOneHitChance = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    double ExpectedHits = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    double DamagingCriticalChancePerDie = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    double ExpectedRawDamage = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    int32 MaximumRawDamage = 0;

    UPROPERTY(BlueprintReadOnly, Category="Skald|Tactical")
    TArray<double> HitCountProbabilities;
};
