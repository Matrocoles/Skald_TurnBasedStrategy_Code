#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "SkaldTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldLegendRecordsTest,"Skald.Campaign.LegendaryWarriors.Records",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldLegendRecordsTest::RunTest(const FString&) {
    FSkaldCampaignSeat Seat;
    FSkaldWarrior Survivor;
    Survivor.Identity=FGuid::NewGuid();
    Survivor.Profile=FName(TEXT("KIN-09"));
    Survivor.Cost=5;
    Survivor.HP=1;
    Survivor.Maximum=45;
    Survivor.Site=9;
    Survivor.Deeds=SkaldLegend::Earned(Survivor,true,true,true,false,10,20);
    Seat.Warband.Add(Survivor);
    Seat.DeedCandidates.Add(Survivor);
    const FGuid Battle=FGuid::NewGuid();
    Seat.DeedWindow=Battle;
    FSkaldLegendChoice Pick;
    Pick.Identity=Survivor.Identity;
    Pick.WarriorName=TEXT("Emberwing");
    const auto Side=ESkaldFaction::Human;
    TestFalse(TEXT("Reject stale decision"),Seat.ResolveDeeds(FGuid::NewGuid(),Side,{Pick}));
    TestFalse(TEXT("Reject duplicates atomically"),Seat.ResolveDeeds(Battle,Side,{Pick,Pick}));
    TestTrue(TEXT("No partial changes"),Seat.Legends.IsEmpty());
    if (!TestTrue(TEXT("Name qualifying survivor"),Seat.ResolveDeeds(Battle,Side,{Pick}))) return false;
    TestFalse(TEXT("No duplicate processing"),Seat.ResolveDeeds(Battle,Side,{}));
    TestEqual(TEXT("No immediate healing"),Seat.Warband[0].HP,1);
    Seat.ReleaseCompany();
    TestEqual(TEXT("Legend outlives roster"),Seat.Legends.Num(),1);
    TestEqual(TEXT("Multiple titles"),Seat.Legends[0].Titles,int32(SkaldLegend::Deathless|SkaldLegend::Defiant));
    TestFalse(TEXT("No split"),Seat.TransferMarkers(9,false,10,4,1,12,false));
    TestTrue(TEXT("Whole warrior"),Seat.TransferMarkers(9,false,10,5,1,12,false));
    int32 Guard=8;
    TestTrue(TEXT("Join garrison"),Seat.AssignLegendGuard(Survivor.Identity,12,Guard));
    TestEqual(TEXT("Garrison cap"),Guard,10);
    TestFalse(TEXT("Immobile"),Seat.TransferMarkers(12,false,10,5,1,9,false));
    return true;
}
#endif
