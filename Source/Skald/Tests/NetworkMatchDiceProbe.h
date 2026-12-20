#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "NetworkMatchDiceProbe.generated.h"

UCLASS()
class UNetworkMatchDiceProbe : public UObject
{
    GENERATED_BODY()

public:
    int32 GetCompletedRollCount() const { return CompletedRollIds.Num(); }

    UFUNCTION()
    void RecordRoll(const FGuid& RollId, const TArray<int32>& Results)
    {
        if (!Results.IsEmpty() && !CompletedRollIds.Contains(RollId))
        {
            CompletedRollIds.Add(RollId);
            const FString Values = FString::JoinBy(Results, TEXT(","), [](int32 Face)
            {
                return FString::FromInt(Face);
            });
            UE_LOG(LogTemp, Display, TEXT("[NetworkMatch] Dice RollId=%s Values=%s"),
                *RollId.ToString(), *Values);
        }
    }

private:
    TSet<FGuid> CompletedRollIds;
};
