#include "ChampionRules.h"
#include "FourArmies.h"
#include "GridBattleManager.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldChampionFrameworkTest, "Skald.FourArmies.ChampionFramework",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldChampionFrameworkTest::RunTest(const FString&)
{
    int32 Count=0;
    for (auto Side:{ESkaldFaction::Human,ESkaldFaction::Orc,ESkaldFaction::Dwarf,ESkaldFaction::Elf})
    {
        for (const auto& Def:SkaldArmies::Build(Side))
        {
            ++Count;
            const auto* Row=SkaldChampions::Find(TCHAR_TO_UTF8(*Def.Id.ToString()));
            TestNotNull(TEXT("Profile has a unique ability"),Row);
            if (SkaldChampions::Enabled())
            {
                TestFalse(TEXT("Legacy active suppressed"),Def.ActiveAbility.IsValid());
                TestFalse(TEXT("Legacy passive suppressed"),Def.PassiveAbility.IsValid());
            }
        }
    }
    TestEqual(TEXT("All 44 fighters"),Count,44);
    SkaldChampions::Battle Battle;
    SkaldChampions::Fighter A,B;
    SkaldChampions::Action Action;
    SkaldChampions::Allocation Hit;
    Hit.Dice=Hit.Hits=2;
    Hit.Before=Hit.After=3;
    Hit.NaturalSix=true;
    Action.Record(Battle,A,B,"IRN-02",Hit);
    Action.ClosePool(A);
    TestFalse(TEXT("No retroactive attack bonus"),A.Unlocked());
    TestFalse(TEXT("No retroactive reaction"),B.Unlocked());
    TestFalse(TEXT("Fully prevented wound leaves First Blood available"),Battle.Claimed);
    TestEqual(TEXT("Both offensive feats"),A.Finish(),int32(SkaldChampions::Precision|SkaldChampions::CriticalStrike));
    TestEqual(TEXT("Survived hit rolls"),B.Finish(),int32(SkaldChampions::Survive));
    return true;
}
#endif
