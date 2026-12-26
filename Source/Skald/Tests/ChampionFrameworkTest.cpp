#include "ChampionRules.h"
#include "ClashRules.h"
#include "ArtOfWar.h"
#include "FourArmies.h"
#include "GridBattleManager.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldChampionFrameworkTest, "Skald.FourArmies.ChampionFramework",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldChampionFrameworkTest::RunTest(const FString&)
{
    // Exercise the Unreal snapshot and actual outcome types alongside the portable model.
    SkaldWar::FOrder Order;
    Order.Measured=true;
    Order.Effects=SkaldLion::Evaluate(9,13,SkaldLion::TravelReady,SkaldLion::Broken,true,false,true,false,1.);
    FFighterStats Printed{};
    Printed.AttackDice=4;
    Printed.Strength=5;
    Printed.Defence=4;
    const auto Modified=Order.Apply(Printed,FName(TEXT("KIN-09")));
    TestEqual(TEXT("Raking Dive adds a die"),Modified.AttackDice,5);
    TestEqual(TEXT("Challenge applies once to pool"),Modified.Strength,4);
    TestEqual(TEXT("Broken armour"),Order.Guard(Printed).Defence,3);
    TestEqual(TEXT("Preview leaves original intact"),Printed.AttackDice,4);
    TArray<FDiceRollOutcome> Faces;
    Faces.AddDefaulted(2);
    Faces[0].RollValue=5;
    Faces[1].RollValue=4;
    Faces[1].bHit=true;
    Faces[1].Damage=1;
    SkaldLion::FinalFaces(Faces,true,false,2);
    TestTrue(TEXT("Savage five is critical"),Faces[0].bHit && Faces[0].bCritical);
    TestEqual(TEXT("Five stays a five"),Faces[0].RollValue,5);
    TestEqual(TEXT("Normal wound unchanged"),Faces[1].Damage,1);
    SkaldClash::Pool Sequence;
    TestTrue(TEXT("First critical offers Battle Flow"),Sequence.NextCritical(Faces));
    TestFalse(TEXT("Critical examined once"),Sequence.NextCritical(Faces));
    TestTrue(TEXT("Arcane Ward reduces one event"),SkaldClash::Ward(Faces));
    TestEqual(TEXT("Reduction on first die"),Faces[0].Damage,1);
    TestEqual(TEXT("Second die unchanged"),Faces[1].Damage,1);
    Faces[1].bHit=false;
    Sequence.Rerolled=1;
    TestEqual(TEXT("No second reroll of the same die"),Sequence.Failure(Faces),INDEX_NONE);
    TestTrue(TEXT("Volley blocked after movement"),
        SkaldClash::Declare(3,SkaldClash::Moved,false)==SkaldClash::Choice::None);
    TestTrue(TEXT("Momentum requires normal movement"),
        SkaldClash::Declare(17,SkaldClash::NormalMove,true)==SkaldClash::Choice::Momentum);
    const int32 Buffs=SkaldOrders::ExtraDie|SkaldOrders::Inspired|SkaldOrders::Courage;
    const int32 AfterBow=Buffs & ~SkaldOrders::Commit(Buffs,false);
    TestTrue(TEXT("Bow uses Inspire and preserves Courage"),AfterBow==(SkaldOrders::Inspired|SkaldOrders::Courage));
    TestFalse(TEXT("Cannot inspire recipient twice"),SkaldOrders::CanReceive(SkaldOrders::Kind::Inspire,SkaldOrders::Kind::Mend,AfterBow,3.,true));
    TestEqual(TEXT("Half HP Sanctuary"),SkaldOrders::Heal(10,false,1,10,20),3);
    TestEqual(TEXT("No chained Blood Fury"),SkaldOrders::EarnFury(SkaldOrders::FurySpent,true,true,true),int32(SkaldOrders::FurySpent));
    Faces[1].bHit=true;
    SkaldOrders::EnhanceHits(Faces,true,true);
    TestEqual(TEXT("Rhythm excludes criticals"),Faces[0].Damage,1);
    TestEqual(TEXT("Rhythm combines with momentum"),Faces[1].Damage,3);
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

    using namespace SkaldChampions;
    Fighter Duplicate;
    Hit.Before=3;
    Hit.After=0;
    Hit.Dice=3;
    Hit.Hits=2;
    Hit.NaturalSix=false;
    Hit.Stopped=true;
    Action.Record(Battle,Duplicate,B,"IRN-02",Hit);
    Action.ClosePool(Duplicate);
    TestEqual(TEXT("Failed cover awards nothing"),Duplicate.Finish(),0);
    Hit.Stopped=false;
    Hit.Enemy=false;
    Action.Record(Battle,Duplicate,B,"IRN-02",Hit);
    Action.ClosePool(Duplicate);
    TestEqual(TEXT("Redirected allied kill awards nothing"),Duplicate.Finish(),0);
    Hit.Enemy=true;
    Action.Record(Battle,B,Duplicate,"IRN-02",Hit);
    Action.ClosePool(B);
    TestEqual(TEXT("Other side can claim first wound. Extra miss denies Precision"),
        B.Finish(),int32(FirstBlood|KillShot));
    Action.Record(Battle,A,Duplicate,"IRN-02",Hit);
    Action.ClosePool(A);
    TestEqual(TEXT("The first wound cannot be claimed again"),A.Finish(),int32(KillShot));
    TestFalse(TEXT("Duplicate profile stays independent"),Duplicate.Unlocked());

    Hit.Before=Hit.After=3;
    Hit.Hits=0;
    Action.Record(Battle,B,Duplicate,"IRN-02",Hit);
    Action.ClosePool(B);
    TestEqual(TEXT("All misses qualify the actual defender"),Duplicate.Finish(),int32(Survive));
    Hit.Hits=1;
    Hit.Spell=true;
    Hit.Gap=Hit.PrintedRange=7;
    Action.Record(Battle,B,Duplicate,"IRN-02",Hit);
    Action.ClosePool(B);
    TestEqual(TEXT("Non-Mage cannot earn Arcane Focus"),B.Finish(),0);
    Action.Record(Battle,B,Duplicate,"IRN-07",Hit);
    Action.ClosePool(B);
    TestEqual(TEXT("Mage hit at printed maximum qualifies"),B.Finish(),int32(ArcaneFocus));

    Fighter Fresh;
    Fresh.Objective(false,true,2);
    Fresh.Objective(true,false,2);
    Fresh.Objective(true,true,4);
    TestEqual(TEXT("Ineligible locations do not award Hold the Line"),Fresh.Finish(),0);
    Fresh.Objective(true,true,3);
    TestEqual(TEXT("Eligible capital objective at boundary"),Fresh.Finish(),int32(HoldLine));
    for (auto Event : {BloodMoon,Awakening})
    {
        Fighter Recipient;
        TestTrue(TEXT("Fate stages one unlock"),Recipient.Fate(Event));
        TestFalse(TEXT("Pending Fate cannot be spent"),Recipient.Spend(Window::Action));
        TestEqual(TEXT("Fate is distinct from feats"),Recipient.Finish(),int32(Event));
        for (auto Scope : {Window::Action,Window::Activation,Window::Round,Window::Battle})
        {
            TestTrue(TEXT("First use succeeds"),Recipient.Spend(Scope));
            TestFalse(TEXT("Duplicate use fails"),Recipient.Spend(Scope));
        }
        Recipient.Refresh(Window::Activation);
        TestTrue(TEXT("Activation limit refreshes"),Recipient.Spend(Window::Activation));
        TestFalse(TEXT("Battle limit survives activation refresh"),Recipient.Spend(Window::Battle));
    }
    return true;
}
#endif
