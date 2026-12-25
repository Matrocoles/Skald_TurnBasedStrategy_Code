#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "FighterPawn.h"
#include "GridBattleManager.h"
#include "Kismet/GameplayStatics.h"
#include "SkaldSaveGame.h"
#include "SkaldTypes.h"
#include "Tests/SkaldAutomationTestHelpers.h"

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
    if (!TestEqual(TEXT("One promotion history entry"),Seat.Legends[0].History.Num(),1)) return false;
    TestEqual(TEXT("Original engagement recorded"),Seat.Legends[0].History[0].Battle,Battle);
    TestFalse(TEXT("No split"),Seat.TransferMarkers(9,false,10,4,1,12,false));
    TestTrue(TEXT("Whole warrior"),Seat.TransferMarkers(9,false,10,5,1,12,false));
    int32 Guard=8;
    TestTrue(TEXT("Join garrison"),Seat.AssignLegendGuard(Survivor.Identity,12,Guard));
    TestEqual(TEXT("Garrison cap"),Guard,10);
    TestFalse(TEXT("Immobile"),Seat.TransferMarkers(12,false,10,5,1,9,false));
    Survivor.Marker=1;
    Survivor.Site=12;
    Survivor.bGuard=true;
    Survivor.HP=0;
    Survivor.Deeds=0;
    Survivor.PersonalKills=2;
    Seat.DeedWindow=FGuid::NewGuid();
    Seat.DeedCandidates={Survivor};
    TestTrue(TEXT("Settle death when no promotion is selected"),Seat.ResolveDeeds(Seat.DeedWindow,Side,{}));
    TestTrue(TEXT("Death archives the identity"),Seat.Legends[0].bArchived);
    TestEqual(TEXT("Final kills remain recorded"),Seat.Legends[0].Slain,2);
    if (!TestEqual(TEXT("Death adds a separate engagement"),Seat.Legends[0].History.Num(),2)) return false;
    TestFalse(TEXT("The final engagement records death"),Seat.Legends[0].History.Last().bSurvived);
    TestEqual(TEXT("Death releases the marker"),SkaldLegend::FreeMarker(Seat.Legends),1);

    // A naturally completed Four Armies battle can have an empty Hall. Use
    // this populated archive to exercise the real save archive on disk.
    const FString Slot = TEXT("Automation_LegendArchive_") + FGuid::NewGuid().ToString();
    USkaldSaveGame* Save = NewObject<USkaldSaveGame>();
    Save->Players.Emplace_GetRef().Campaign = Seat;
    if (!TestTrue(TEXT("Write populated Legend archive"), UGameplayStatics::SaveGameToSlot(Save, Slot, 0)))
    {
        return false;
    }
    const auto* Loaded = Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
    TestTrue(TEXT("Delete disposable Legend test slot"), UGameplayStatics::DeleteGameInSlot(Slot, 0));
    if (!TestNotNull(TEXT("Read populated Legend archive"), Loaded) || Loaded->Players.Num() != 1 ||
        !TestEqual(TEXT("Restored archive count"), Loaded->Players[0].Campaign.Legends.Num(), 1))
    {
        return false;
    }
    const auto& Restored = Loaded->Players[0].Campaign.Legends[0];
    TestEqual(TEXT("Restored identity"), Restored.Identity, Survivor.Identity);
    TestEqual(TEXT("Restored name"), Restored.WarriorName, Pick.WarriorName);
    TestEqual(TEXT("Restored titles"), Restored.Titles, Seat.Legends[0].Titles);
    TestTrue(TEXT("Restored archived flag"), Restored.bArchived);
    if (!TestEqual(TEXT("Restored history count"), Restored.History.Num(), 2)) return false;
    TestEqual(TEXT("Restored opening engagement"), Restored.History[0].Battle, Battle);
    TestEqual(TEXT("Restored final engagement kills"), Restored.History.Last().PersonalKills, 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldLegendAttributionTest,"Skald.Campaign.LegendaryWarriors.Attribution",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldLegendAttributionTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World=Fixture.Get();
    if (!TestNotNull(TEXT("Fixture world"),World)) return false;
    auto* Battle=NewObject<UGridBattleManager>(World);
    auto* Killer=World->SpawnActor<AFighterPawn>();
    auto* Friend=World->SpawnActor<AFighterPawn>();
    auto* First=World->SpawnActor<AFighterPawn>();
    auto* Second=World->SpawnActor<AFighterPawn>();
    if (!Killer || !Friend || !First || !Second) {
        AddError(TEXT("Fighter spawn failed"));
        return false;
    }
    Killer->CampaignIndex=Battle->CompanyReport.AddDefaulted();
    First->DefenceIndex=Battle->DefenceReport.AddDefaulted();
    Second->DefenceIndex=Battle->DefenceReport.AddDefaulted();
    First->FighterId=Second->FighterId=TEXT("Armored Griffon");
    First->Faction=Second->Faction=ESkaldFaction::Human;
    Battle->DefenceReport[Second->DefenceIndex].Marker=2;
    Battle->RegisterFighter(Killer,true);
    Battle->RegisterFighter(Friend,true);
    Battle->RegisterFighter(First,false);
    Battle->RegisterFighter(Second,false);
    First->Stats.Health=1;
    Battle->RecordPersonalKill(Killer,First,SkaldLegend::Cause::Attack);
    First->Stats.Health=Friend->Stats.Health=Second->Stats.Health=0;
    First->CarriedKit=4;
    Battle->RecordPersonalKill(Killer,Friend,SkaldLegend::Cause::Attack);
    Battle->RecordPersonalKill(Killer,First,SkaldLegend::Cause::Hazard);
    auto& Ledger=Battle->CompanyReport[Killer->CampaignIndex];
    TestEqual(TEXT("Living, friendly and hazard victims are excluded"),Ledger.PersonalKills,0);
    Battle->RecordPersonalKill(Killer,First,SkaldLegend::Cause::Reaction);
    Battle->RecordPersonalKill(Killer,First,SkaldLegend::Cause::Attack);
    Battle->RecordPersonalKill(Killer,Second,SkaldLegend::Cause::Ability);
    TestEqual(TEXT("Same profile, two individual kills"),Ledger.PersonalKills,2);
    TestEqual(TEXT("Exactly one reaction credit"),Ledger.ReactionKills,1);
    TestEqual(TEXT("Victim custody recorded"),Ledger.VictimKit,4);
    TestTrue(TEXT("Known legacy Beast alias"),Ledger.bSlewBeast);
    TestTrue(TEXT("Victim was a pre-existing Legend"),Ledger.bSlewLegend);
    return true;
}
#endif
