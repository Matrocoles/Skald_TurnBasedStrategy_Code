#include "FighterDataLibrary.h"
#include "FourArmies.h"

#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Skald_GameInstance.h"

/** Resolve the fighter data table from game singletons or a fallback path. */
static UDataTable* ResolveFighterDataTable(UObject* WorldContext)
{
    static const TCHAR* FallbackPath = TEXT("/Game/DataTables/FighterTable.FighterTable");

    if (WorldContext)
    {
        if (UWorld* World = WorldContext->GetWorld())
        {
            if (USkaldGameInstance* GI = World->GetGameInstance<USkaldGameInstance>())
            {
                if (GI->GridBattleManager && GI->GridBattleManager->FighterDefinitions)
                {
                    return GI->GridBattleManager->FighterDefinitions;
                }
            }
        }
    }

    return LoadObject<UDataTable>(nullptr, FallbackPath);
}

TArray<FFighterDefinition> UFighterDataLibrary::GetFightersForFaction(UObject* WorldContext, ESkaldFaction Faction)
{
    if (SkaldArmies::Enabled()) return SkaldArmies::Build(Faction);
    TArray<FFighterDefinition> Out;
    if (UDataTable* DT = ResolveFighterDataTable(WorldContext))
    {
        const TArray<FName> Rows = DT->GetRowNames();
        for (const FName& N : Rows)
        {
            if (const FFighterDefinition* Row = DT->FindRow<FFighterDefinition>(N, TEXT("FighterFilter")))
            {
                if (Row->Faction == Faction)
                {
                    FFighterDefinition Definition = *Row;
                    Definition.PassiveAbility = GetFactionPassive(Faction);
                    Definition.ActiveAbility = GetFactionActiveAbility(Faction, Row->Stats.ArmyCost);
                    Out.Add(MoveTemp(Definition));
                }
            }
        }
    }
    return Out;
}

