#include "FourArmies.h"
#include "Engine/StaticMesh.h"
#include "FighterDataLibrary.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFourArmiesTest, "Skald.FourArmies.Catalog",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldFourArmiesTest::RunTest(const FString&)
{
    TSet<FName> Keys;
    TSet<FString> Assets;
    auto* Manager = NewObject<UGridBattleManager>();
    for (auto Side : {ESkaldFaction::Human, ESkaldFaction::Orc, ESkaldFaction::Dwarf, ESkaldFaction::Elf})
    {
        const auto Rows = SkaldArmies::Build(Side);
        TestEqual(TEXT("Full faction"), Rows.Num(), 11);
        if (SkaldArmies::Enabled())
        {
            const auto Menu = UFighterDataLibrary::GetFightersForFaction(nullptr, Side);
            const auto Battle = Manager->GetFightersForFaction(Side);
            TestEqual(TEXT("Menu count"), Menu.Num(), Rows.Num());
            TestEqual(TEXT("Battle count"), Battle.Num(), Rows.Num());
            for (int32 I=0; I<Rows.Num(); ++I)
            {
                TestTrue(TEXT("Matching profile"), Menu.IsValidIndex(I) && Battle.IsValidIndex(I) &&
                    Menu[I].Id == Rows[I].Id && Battle[I].Id == Rows[I].Id);
            }
        }
        for (const auto& Row : Rows)
        {
            Keys.Add(Row.Id);
            const FString Path = SkaldArmies::MeshPath(Row.Id);
            Assets.Add(Path);
            TestTrue(TEXT("Printed identity"), !Path.IsEmpty() && Row.Faction == Side &&
                SkaldArmies::Name(Row.Id).ToString() != Row.Id.ToString());
            if (SkaldArmies::Enabled())
                TestNotNull(*Path, LoadObject<UStaticMesh>(nullptr, *Path));
        }
    }
    TestEqual(TEXT("Unique ids"), Keys.Num(), 44);
    TestEqual(TEXT("Unique paths"), Assets.Num(), 44);
    TestTrue(TEXT("Unknown faction"), SkaldArmies::Build(ESkaldFaction::Ravpack).IsEmpty());
    return true;
}
#endif
