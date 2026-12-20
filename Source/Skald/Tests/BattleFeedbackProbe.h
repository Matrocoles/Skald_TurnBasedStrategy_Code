#pragma once
#include "GridBattleManager.h"
#include "BattleFeedbackProbe.generated.h"

UCLASS()
class UBattleFeedbackProbe : public UObject {
    GENERATED_BODY()
public:
    TArray<int32> CompletedDamage;
    TArray<int32> RevealedFaces;
    UFUNCTION()
    void Completed(AFighterPawn* Attacker, AFighterPawn* Defender, const FDiceRollResult& Result) { CompletedDamage.Add(Result.TotalDamage); }
    UFUNCTION()
    void Revealed(AFighterPawn* Attacker, AFighterPawn* Defender, const FDiceRollOutcome& Outcome, int32 Index) { RevealedFaces.Add(Outcome.RollValue); }
};
