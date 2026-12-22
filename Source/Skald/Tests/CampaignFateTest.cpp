#include "CampaignFate.h"
#include "SkaldTypes.h"
#include "FateCatalogue.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFateOrdersTest, "Skald.Campaign.Fate.Orders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldFateOrdersTest::RunTest(const FString&) {
    using Kind = SkaldFate::Order;
    FSkaldCampaignSeat Seat;
    TestEqual(TEXT("No opening Fate"), Seat.Fate(),0);
    Seat.FateRound=Seat.Turn=2;
    Seat.FateHistory.Add(18);
    for (int32 I=0; I<3; ++I) Seat.RecordOrder(Kind::Move).Points=1;
    TestEqual(TEXT("Cannot spend ladders on ordinary builds"),Seat.LeftFor(Kind::Build),0);
    TestEqual(TEXT("Ladders remain"),Seat.LeftFor(Kind::Ladders),1);
    Seat.RecordOrder(Kind::Ladders).bEngineering=true;
    TestTrue(TEXT("Bonus is marked"),Seat.EndActions.Last().bFateBonus);
    ++Seat.FateRound;
    Seat.FateHistory.Add(26);
    TestEqual(TEXT("Previous orders retain their Fate"),Seat.OrderFate(),18);
    TestEqual(TEXT("Public Fate advances"),Seat.Fate(),26);
    SkaldCampaign::BeginTurn(Seat,[](SkaldCampaign::OpeningStep){});
    TestEqual(TEXT("New search budget"),Seat.LeftFor(Kind::Search),4);
    TestEqual(TEXT("Unchanged movement budget"),Seat.LeftFor(Kind::Move),3);
    for (int32 I=1; I<=30; ++I) TestTrue(TEXT("Named Fate"),*SkaldFate::Lookup(I).Name!=0);
    return true;
}
#endif
