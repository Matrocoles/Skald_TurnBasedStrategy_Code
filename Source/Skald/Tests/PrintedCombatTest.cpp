#include "ArtOfWar.h"
#include "FighterPawn.h"
#include "FourArmies.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldPrintedCombatTest, "Skald.FourArmies.PrintedCombat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldPrintedCombatTest::RunTest(const FString&)
{
    int32 Count=0;
    FRandomStream Stream(283);
    for (auto Side : {ESkaldFaction::Human,ESkaldFaction::Orc,ESkaldFaction::Dwarf,ESkaldFaction::Elf})
    {
        for (const auto& Def : SkaldArmies::Build(Side))
        {
            const auto* Card=SkaldPrint::Find(TCHAR_TO_UTF8(*Def.Id.ToString()));
            if (!TestNotNull(TEXT("Printed profile"),Card)) continue;
            for (int32 Index=0;Index<(Card->Sidearm.Dice ? 2 : 1);++Index)
            {
                const auto& W=Index ? Card->Sidearm : Card->Primary;
                SkaldWar::FOrder Order;
                Order.Measured=true;
                Order.Weapon=SkaldPrint::Choose(*Card,W.Reach,Index!=0,true,Card->Primary.Reach);
                TestTrue(TEXT("Legal weapon"),Order.Legal());
                const auto Offence=Order.Apply(Def.Stats,Def.Id);
                TestEqual(TEXT("Power"),Offence.Strength,W.Power);
                TestEqual(TEXT("ATK"),Offence.AttackDice,W.Dice);
                TestEqual(TEXT("Range"),Offence.AttackRange,W.Reach);
                TestEqual(TEXT("Wound"),Offence.AttackDamage,W.Wound);
                TestEqual(TEXT("Critical"),Offence.AttackDamage+Offence.CriticalBonusDamage,W.Critical);
                auto Modified=Def.Stats;
                ++Modified.Strength;
                ++Modified.AttackDice;
                TestEqual(TEXT("Power delta"),Order.Apply(Modified,Def.Id).Strength,W.Power+1);
                TestEqual(TEXT("Die delta"),Order.Apply(Modified,Def.Id).AttackDice,W.Dice+1);
                for (int32 Diff=-1; Diff<=1; ++Diff)
                {
                    FFighterStats Guard;
                    Guard.Health=1000;
                    Guard.Defence=W.Power+Diff;
                    TestEqual(TEXT("Hit threshold"),AFighterPawn::HitTarget(Offence,Guard,6),4+Diff);
                    for (int32 Face=1; Face<=6; ++Face)
                    {
                        TArray<int32> Rolls;
                        Rolls.Init(Face,W.Dice);
                        const auto Result=UGridBattleManager::ResolveAttackDice(Offence,Guard,Stream,Rolls);
                        const int32 Damage=Face==6 ? W.Critical : Face>=4+Diff ? W.Wound : 0;
                        TestEqual(TEXT("Fixed rolls"),Result.TotalDamage,Damage*W.Dice);
                    }
                }
                ++Count;
            }
        }
    }
    TestEqual(TEXT("All printed weapons"),Count,52);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldMeasuredFieldTest, "Skald.FourArmies.MeasuredField",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldMeasuredFieldTest::RunTest(const FString&)
{
    const auto Foot=SkaldPrint::Footprint("KIN-03");
    TestTrue(TEXT("Argoth adjacent overlap"),SkaldPrint::Sweeps(Foot,Foot,{31.25,0},{0,0}));
    TestFalse(TEXT("Argoth diagonal fits"),SkaldPrint::Sweeps(Foot,Foot,{31.25,31.25},{0,0}));
    int32 Count=0;
    const int32 Faces[]={6,2,3,4};
    const auto Result=SkaldPrint::ResolveChecks(2,[&](int Sides){
        TestEqual(TEXT("D6"),Sides,6);
        return Count<4 ? Faces[Count++] : 1;
    },[](int Index){return Index==1 ? SkaldPrint::Sight::Cover : SkaldPrint::Sight::Open;});
    TestEqual(TEXT("Unassigned face rerolled, redirect then cover"),Count,4);
    TestEqual(TEXT("Second ally"),Result.Index,1);
    TestEqual(TEXT("Passed cover"),Result.Cover,4);
    TestFalse(TEXT("Passing cover permits hit dice"),Result.StopsAttack());
    int32 HiddenRolls=0;
    const auto Hidden=SkaldPrint::ResolveChecks(1,[&](int){++HiddenRolls;return 3;},
        [](int){return SkaldPrint::Sight::Hidden;});
    TestEqual(TEXT("Concealment only rolls friendly fire"),HiddenRolls,1);
    TestTrue(TEXT("Concealed redirect prevents hit dice"),Hidden.StopsAttack());
    SkaldWar::FOrder Order;
    Order.Cover=true;
    TestEqual(TEXT("Whole pool cover probability"),Order.TargetChance(),.5);
    return true;
}
#endif
