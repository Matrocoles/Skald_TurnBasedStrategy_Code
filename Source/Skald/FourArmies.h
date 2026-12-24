#pragma once
#include "GridBattleManager.h"

namespace SkaldArmies
{
    bool Enabled();
    bool Allows(ESkaldFaction Side);
    FString Label(ESkaldFaction Side, const FString& Legacy);
    int64 Parse(const UEnum* Enum, const FString& Option);
    FText Name(FName Id);
    FString MeshPath(FName Id);
    TArray<FFighterDefinition> Build(ESkaldFaction Side);
}
