#pragma once

#include "GridBattleManager.h"
#include "BattleInitiativePresentationProbe.generated.h"

UCLASS()
class UBattleInitiativePresentationProbe : public UObject
{
    GENERATED_BODY()

public:
    int32 CompletionCount = 0;
    int32 LastAttacker = 0;
    int32 LastDefender = 0;
    TArray<FGuid> StartedRolls;
    UFUNCTION()
    void ObserveDiceStart(const FGuid& Id) { StartedRolls.Add(Id); }
    UFUNCTION()
    void Observe(int32 Round, int32 Attacker, int32 Defender, ESkaldFaction Winner) {
        ++CompletionCount; LastAttacker = Attacker; LastDefender = Defender;
    }
};
