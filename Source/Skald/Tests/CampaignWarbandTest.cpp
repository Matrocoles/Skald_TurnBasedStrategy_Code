#include "CampaignWarband.h"
#include "SkaldTypes.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldCompanyTest, "Skald.Campaign.Warband.RecoveryAndMarch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldCompanyTest::RunTest(const FString&) {
    FSkaldCampaignSeat Side;
    Side.Version=1;
    Side.FateHistory.Add(16);
    Side.FateRound=Side.Turn=2;
    Side.RecoveryId=FGuid::NewGuid();
    Side.bPhysicians=true;
    FSkaldWarrior A;
    A.Profile=FName(TEXT("Twin"));
    A.Site=6;
    A.Identity=FGuid::NewGuid();
    A.Cost=3;
    A.HP=7;
    A.Maximum=15;
    A.Kit=4;
    A.bHurt=true;
    A.FirstRoll=4;
    FSkaldWarrior B=A;
    B.Identity=FGuid::NewGuid();
    B.Kit=0;
    B.FirstRoll=2;
    A.bWithdrew=true;
    Side.LastBattle={A,B};
    Side.Warband=Side.LastBattle;
    FSkaldWarrior Dead=B;
    Dead.Identity=FGuid::NewGuid();
    Dead.HP=Dead.FirstRoll=0;
    Side.LastBattle.Add(Dead);
    TArray<uint8> Bytes;
    {
        FMemoryWriter Writer(Bytes);
        FObjectAndNameAsStringProxyArchive Save(Writer,false);
        Save.ArIsSaveGame=true;
        FSkaldCampaignSeat::StaticStruct()->SerializeItem(Save,&Side,nullptr);
    }
    FSkaldCampaignSeat Copy;
    {
        FMemoryReader Reader(Bytes);
        FObjectAndNameAsStringProxyArchive Load(Reader,false);
        Load.ArIsSaveGame=true;
        FSkaldCampaignSeat::StaticStruct()->SerializeItem(Load,&Copy,nullptr);
    }
    if (Copy.Warband.Num()!=2 || Copy.LastBattle.Num()!=3) return false;
    TestTrue(TEXT("Exit and carrier survive save"),Copy.Warband[0].bWithdrew &&
        Copy.LastBattle[0].bWithdrew && Copy.Warband[0].Kit==4 && !Copy.Warband[1].bWithdrew);
    TestTrue(TEXT("Pending decision survives"),Copy.bPhysicians && Copy.RecoveryId==Side.RecoveryId);
    FSkaldCampaignSeat Declined=Copy;
    TestTrue(TEXT("Decline the optional replacement"),Declined.CompleteRecovery(FGuid(),0));
    TestEqual(TEXT("Keep original D10"),Declined.Warband[0].HP,13);
    TestEqual(TEXT("Keep second original D10"),Declined.Warband[1].HP,10);
    TestFalse(TEXT("Decline consumes optional replacement"),Declined.CompleteRecovery(A.Identity,10));
    TestEqual(TEXT("No resurrection after decline"),Declined.Warband.Num(),2);
    TestFalse(TEXT("Dead ineligible"),Copy.CompleteRecovery(Dead.Identity,10));
    TestTrue(TEXT("Accept lower replacement"),Copy.CompleteRecovery(A.Identity,1));
    TestEqual(TEXT("Replacement from original HP"),Copy.Warband[0].HP,8);
    TestEqual(TEXT("Twin independent"),Copy.Warband[1].HP,10);
    TestFalse(TEXT("No duplicate replacement"),Copy.CompleteRecovery(B.Identity,10));
    std::vector<int> Picks;
    TestEqual(TEXT("No split"),SkaldMarch::Select(Copy.Warband,6,5,1,Picks),0);
    Copy.CommitMarch({A},6,8,true);
    TestFalse(TEXT("Leaving the origin clears the previous exit"),Copy.Warband[0].bWithdrew);
    TestTrue(TEXT("Carrier moved"),Copy.Warband[0].Site==8 && Copy.Warband[0].Kit==4);
    TestTrue(TEXT("Occupation locked"),Copy.Warband[1].bStationed && Copy.Warband[1].bHold);
    Copy.ReleaseCompany();
    TestTrue(TEXT("Turn cleanup"),Copy.LastBattle.IsEmpty() && Copy.Warband.IsEmpty() && !Copy.RecoveryId.IsValid());
    return true;
}
#endif
