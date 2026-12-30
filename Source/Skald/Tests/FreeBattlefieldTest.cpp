#include "FreeBattlefield.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFreeMarchTest, "Skald.FourArmies.FreeMarch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldFreeMarchTest::RunTest(const FString&)
{
    using namespace SkaldFree;
    const Base Shape=SkaldPrint::Footprint("RUN-01");
    Board Terrain{{150,240},{{Kind::Wall,{8,-22},{3,3}}},{.06,0.}};
    Turn Activation{{-35,-40},0,257,2,false};
    Request First{Activation.Position,{1.1188,8.1584},0};
    TestFalse(TEXT("Observer refused"),Commit(Terrain,Shape,3,Activation,256,First).Legal());
    const Route A=Commit(Terrain,Shape,3,Activation,257,First);
    TestTrue(TEXT("Fractional slope"),A.Legal() && FMath::Abs(A.MM-60.198)<Tolerance);
    TestFalse(TEXT("Replay refused"),Commit(Terrain,Shape,3,Activation,257,First).Legal());
    Request Next{Activation.Position,{1.1188,-52},1};
    TestFalse(TEXT("Obstructed direct leg"),Terrain.Clear(Shape,Next.From,Next.To));
    Activation.Interrupted=true;
    TestFalse(TEXT("Interrupt suspends orders"),Commit(Terrain,Shape,3,Activation,257,Next).Legal());
    TestEqual(TEXT("Rejected requests preserve AP"),Activation.Actions,1);
    Activation.Interrupted=false;
    auto Stopped=Activation;
    const auto Partial=Commit(Terrain,Shape,3,Stopped,257,Next,33.);
    TestTrue(TEXT("Stop preserves the detour prefix"),Partial.Path.size()>2 && Partial.MM==33. &&
        Distance(Stopped.Position,Next.To)>1. && Stopped.Actions==0 && Stopped.Revision==2);
    TestFalse(TEXT("Reaction cannot resolve twice"),Commit(Terrain,Shape,3,Stopped,257,Next,33.).Legal());
    const Route B=Commit(Terrain,Shape,3,Activation,257,Next);
    TestTrue(TEXT("Swept detour within allowance"),B.Path.size()>2 && B.MM>60.1584 && B.MM<=76.2);
    TestEqual(TEXT("One AP per move"),Activation.Actions,0);
    return true;
}
#endif
