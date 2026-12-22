#include "CampaignFate.h"
#include "SkaldTypes.h"
#include "FateCatalogue.h"
#include "Misc/AutomationTest.h"
#include "SkaldSaveGame.h"
#include "SkaldSaveGameLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Skald_GameMode.h"
#include "Skald_GameState.h"
#include "Skald_PlayerController.h"
#include "Skald_PlayerState.h"
#include "Skald_AIController.h"
#include "Skald_TurnManager.h"
#include "Territory.h"
#include "WorldMap.h"
#include "CampaignSea.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "Tests/SkaldGameModeAutomationAccessor.h"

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
    for (int32 I=1; I<=30; ++I) {
        TestTrue(TEXT("Named Fate"),*SkaldFate::Lookup(I).Name!=0);
        const FBox2f UV=SkaldFate::ArtworkUV(I);
        const int32 Column=(I-1)%5, Row=(I-1)/5;
        TestEqual(TEXT("Atlas left pixel"),FMath::RoundToInt(UV.Min.X*1145.f),Column*229+2);
        TestEqual(TEXT("Atlas top pixel"),FMath::RoundToInt(UV.Min.Y*1374.f),Row*229+2);
        TestEqual(TEXT("Atlas right pixel"),FMath::RoundToInt(UV.Max.X*1145.f),(Column+1)*229-2);
        TestEqual(TEXT("Atlas bottom pixel"),FMath::RoundToInt(UV.Max.Y*1374.f),(Row+1)*229-2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFateSaveTest, "Skald.Campaign.Fate.SaveRoundTrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldFateSaveTest::RunTest(const FString&) {
    auto* Save = NewObject<USkaldSaveGame>();
    Save->GameFlow.bTurnsStarted = true;
    Save->GameFlow.CurrentPhase = ETurnPhase::EndActions;
    Save->Players.SetNum(2);
    for (int32 I=0; I<2; ++I) {
        auto& Player = Save->Players[I];
        Player.PlayerID = 41+I;
        Player.Campaign.Version = 1;
        Player.Campaign.Turn = 2-I;
        Player.Campaign.bOpensRound = I==0;
        Player.Campaign.FateRound = 2;
        Player.Campaign.FateHistory = {29};
        Save->GameFlow.TurnOrder.AddDefaulted_GetRef().PlayerId = Player.PlayerID;
        auto& Site = Save->Territories.AddDefaulted_GetRef();
        Site.TerritoryID = I+1;
        Site.OwnerPlayerID = Player.PlayerID;
        Site.IsCapital = true;
        Site.bAtlasRules = true;
        Site.ArmyUnits = 12;
    }
    auto& First = Save->Players[0].Campaign;
    auto& Second = Save->Players[1].Campaign;
    for (int32 I=0; I<4; ++I) {
        auto& Move = First.RecordOrder(SkaldFate::Order::Move);
        Move.TerritoryID = 1;
        Move.Points = 1;
    }
    FText Error;
    TestTrue(TEXT("Valid shared Fate and previous seat turn"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
    const FString Slot = TEXT("Automation_Fate_") + FGuid::NewGuid().ToString();
    if (!TestTrue(TEXT("Write disposable Fate save"), USkaldSaveGameLibrary::SaveSkaldGame(Save,Slot,0))) return false;
    auto* Loaded = USkaldSaveGameLibrary::LoadSkaldGame(Slot,0);
    UGameplayStatics::DeleteGameInSlot(Slot,0);
    if (!TestNotNull(TEXT("Load Fate save"), Loaded) || Loaded->Players.Num()!=2) return false;
    TestEqual(TEXT("One shared draw after restore"), Loaded->Players[0].Campaign.FateHistory.Num(),1);
    TestEqual(TEXT("Previous seat has no round-one bonus"), Loaded->Players[1].Campaign.OrderFate(),0);
    TestEqual(TEXT("Four spent orders"), Loaded->Players[0].Campaign.LeftFor(),0);
    Second.FateHistory={28};
    TestFalse(TEXT("Divergent history rejected"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
    Second.FateHistory={29};
    First.EndActions[1].bFateBonus=true;
    TestFalse(TEXT("Duplicate bonus rejected"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
    First.EndActions.Reset();
    First.FateHistory=Second.FateHistory={10};
    Save->GameFlow.CurrentPhase=ETurnPhase::Revolt;
    auto& Site=Save->Territories.AddDefaulted_GetRef();
    Site.TerritoryID=3;
    Site.OwnerPlayerID=41;
    Site.ArmyUnits=5;
    Site.bAtlasRules=true;
    Site.Unrest.DueTurn=2;
    Site.Unrest.Die=1;
    First.AmnestySite=3;
    TestTrue(TEXT("Pending non-capital Amnesty is saveable before board roll"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize pending choice"), UGameplayStatics::SaveGameToMemory(Save,Bytes))) return false;
    auto* Pending=Cast<USkaldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestNotNull(TEXT("Read pending choice"), Pending)) return false;
    TestEqual(TEXT("Restored Amnesty site"), Pending->Players[0].Campaign.AmnestySite,3);
    TestTrue(TEXT("Restored pending choice validates"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Pending,Error));
    First.bUsedAmnesty=true;
    TestFalse(TEXT("Cannot use Amnesty twice"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*Save,Error));
    return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFateOpeningTest, "Skald.Campaign.Fate.OpeningAuthority",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldFateOpeningTest::RunTest(const FString&) {
    for (int32 Card : {3,7,8,9,11,12,28}) {
        Skald::Tests::FScopedAutomationTestWorld Fixture;
        UWorld* World=Fixture.Get();
        if (!TestNotNull(TEXT("World"),World)) return false;
        auto* Mode=World->SpawnActor<ASkaldGameMode>();
        Skald::Tests::AttachGameModeToWorld(World,Mode);
        auto* Turns=World->SpawnActor<ATurnManager>();
        auto* State=Mode->GetGameState<ASkaldGameState>();
        auto* Active=World->SpawnActor<ASkaldPlayerController>();
        auto* Rival=World->SpawnActor<ASkaldPlayerController>();
        for (auto* PC : {Active,Rival}) {
            auto* Seat=World->SpawnActor<ASkaldPlayerState>();
            PC->PlayerState=Seat;
            Seat->SetOwner(PC);
            Seat->SetPlayerId(PC==Active ? 101 : 202);
            Seat->Faction=PC==Active ? ESkaldFaction::Human : ESkaldFaction::Orc;
            Seat->Campaign.Version=1;
            Seat->Campaign.Turn=1;
            Seat->Campaign.bOpensRound=PC==Active;
            State->AddPlayerState(Seat);
            Turns->RegisterController(PC);
        }
        auto* Owner=Active->GetPlayerState<ASkaldPlayerState>();
        auto* Opponent=Rival->GetPlayerState<ASkaldPlayerState>();
        auto* Map=World->SpawnActor<AWorldMap>();
        for (int32 Id=1; Id<=5; ++Id) {
            auto* Site=World->SpawnActor<ATerritory>();
            Site->TerritoryID=Id;
            Site->OwningPlayer=Id<=2 ? Owner : Opponent;
            Site->ArmyUnits=Id==1 ? 5 : 10;
            Site->bIsCapital=Id==2 || Id==4;
            Site->bAtlasRules=true;
            Map->Territories.Add(Site);
        }
        auto* Field=Map->GetTerritoryById(1);
        auto* Enemy=Map->GetTerritoryById(3);
        Field->TerritoryName=TEXT("Frayton");
        Enemy->TerritoryName=TEXT("Killbrooke");
        Field->AdjacentTerritories={Map->GetTerritoryById(5)};
        if (Card==3 || Card==28) {
            auto& Fleet=Owner->Campaign.Fleet;
            Fleet.From=1; Fleet.To=3; Fleet.Points=10;
            SkaldWorks::Stock Cargo;
            Cargo.Qty[SkaldWorks::Boat]=1;
            Fleet.Cargo.Write(Cargo);
        } else if (Card>=7 && Card<=9) Field->Unrest.DueTurn=2;
        else if (Card==12) Field->Unrest.bCleared=true;
        FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode,Map,Turns);
        Turns->FateTestCard=Card;
        Turns->StartTurns(Active);
        TestEqual(TEXT("One shared opening draw"),Owner->Campaign.FateHistory.Num(),1);
        TestEqual(TEXT("Both seats see current card"),Opponent->Campaign.Fate(),Card);
        TestEqual(TEXT("Opening card is current"),Owner->Campaign.Fate(),Card);
        if (Card==3 || Card==28) {
            const auto& Fleet=Owner->Campaign.Fleet;
            TestTrue(TEXT("Safe Passage skips roll; Tempest uses D10"),Card==28 ? Fleet.Die==11 : Fleet.Die>=1 && Fleet.Die<=10);
            TestEqual(TEXT("Exact modified attrition applied in opening"),Fleet.Points,10-SkaldSea::Loss(Fleet.Die,10,Card==3,Card==28));
        } else if (Card==11) {
            TestEqual(TEXT("Guild recipient is fewer holdings"),Owner->Campaign.GuildRecipient,Owner->GetStablePlayerId());
            TestEqual(TEXT("Replicated Guild recipient"),Opponent->Campaign.GuildRecipient,Owner->GetStablePlayerId());
            Enemy->OwningPlayer=Owner;
            TestEqual(TEXT("Later control change does not reassign guilds"),Owner->Campaign.GuildRecipient,Owner->GetStablePlayerId());
        } else if (Card==12) {
            TestEqual(TEXT("Uprising selects sole eligible regular holding"),Field->Unrest.DueTurn,2);
            TestFalse(TEXT("Previously cleared holding can rise again"),Field->Unrest.bCleared);
            Turns->SetRevoltTestRoll(1,6,3);
            Turns->ChooseRevolt(Active,1,2,ESkaldFaction::None);
            TestTrue(TEXT("Temporary marker clears after loyal result"),Field->Unrest.bCleared && !Field->Unrest.DueTurn);
        } else {
            Turns->SetRevoltTestRoll(1,Card==7 ? 3 : Card==8 ? 2 : 1,3);
            Turns->ChooseRevolt(Active,1,2,ESkaldFaction::None);
            if (Card==7) TestEqual(TEXT("Rebellion modifier turns three into revolt"),Field->Unrest.Adjustment,-1);
            if (Card==8) TestTrue(TEXT("Loyalty modifier avoids revolt on two"),Field->Unrest.bCleared && !Field->Unrest.Die);
            if (Card==9) {
                Turns->ChooseRevolt(Rival,1,2,ESkaldFaction::Dwarf);
                if (!TestTrue(TEXT("Rebel force prepares normal battle"),Turns->HasPendingBattlePreparation())) return false;
                TestEqual(TEXT("Defiance adds one point without owner deduction"),Turns->GetPendingBattlePreparation().ArmyCountSent,4);
                TestEqual(TEXT("Original owner retains troops"),Field->ArmyUnits,5);
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldAmnestyAuthorityTest, "Skald.Campaign.Fate.AmnestyAuthority",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldAmnestyAuthorityTest::RunTest(const FString&) {
    for (bool IsAI : {false,true}) {
        Skald::Tests::FScopedAutomationTestWorld Fixture;
        UWorld* World=Fixture.Get();
        if (!TestNotNull(TEXT("World"),World)) return false;
        auto* Mode=World->SpawnActor<ASkaldGameMode>();
        Skald::Tests::AttachGameModeToWorld(World,Mode);
        auto* Turns=World->SpawnActor<ATurnManager>();
        auto* State=Mode->GetGameState<ASkaldGameState>();
        auto* Active=IsAI ? static_cast<ASkaldPlayerController*>(World->SpawnActor<ASkaldAIController>()) : World->SpawnActor<ASkaldPlayerController>();
        auto* Rival=World->SpawnActor<ASkaldPlayerController>();
        for (auto* PC : {Active,Rival}) {
            auto* Player=World->SpawnActor<ASkaldPlayerState>();
            PC->PlayerState=Player;
            Player->SetOwner(PC);
            Player->SetPlayerId(PC==Active ? 101 : 202);
            Player->Faction=PC==Active ? ESkaldFaction::Human : ESkaldFaction::Orc;
            Player->bIsAI=PC==Active && IsAI;
            Player->Campaign.Version=1;
            Player->Campaign.Turn=1;
            Player->Campaign.FateRound=2;
            Player->Campaign.FateHistory={10};
            State->AddPlayerState(Player);
            Turns->RegisterController(PC);
        }
        auto* Owner=Active->GetPlayerState<ASkaldPlayerState>();
        auto* Map=World->SpawnActor<AWorldMap>();
        auto* Field=World->SpawnActor<ATerritory>();
        auto* Capital=World->SpawnActor<ATerritory>();
        auto* Enemy=World->SpawnActor<ATerritory>();
        Field->TerritoryID=1;
        Capital->TerritoryID=2;
        Enemy->TerritoryID=3;
        Field->OwningPlayer=Capital->OwningPlayer=Owner;
        Enemy->OwningPlayer=Rival->GetPlayerState<ASkaldPlayerState>();
        Field->ArmyUnits=4;
        Capital->ArmyUnits=Enemy->ArmyUnits=10;
        Capital->bIsCapital=Enemy->bIsCapital=true;
        Field->bAtlasRules=Capital->bAtlasRules=Enemy->bAtlasRules=true;
        Field->AdjacentTerritories={Enemy};
        Map->Territories={Field,Capital,Enemy};
        Field->Unrest.DueTurn=2;
        FSkaldGameModeAutomationAccessor::SetMatchWorld(*Mode,Map,Turns);
        Turns->SetRevoltTestRoll(1,1,3);
        Turns->StartTurns(Active);
        TestEqual(TEXT("Revolt before income"),Turns->GetCurrentPhase(),ETurnPhase::Revolt);
        Turns->ChooseRevolt(Active,1,2,ESkaldFaction::None);
        if (!IsAI) {
            TestEqual(TEXT("Human chooses before formation"),Owner->Campaign.AmnestySite,1);
            Turns->ResolveAmnesty(Rival,1,2,true);
            Turns->ResolveAmnesty(Active,1,1,true);
            TestEqual(TEXT("Foreign and stale requests rejected"),Owner->Campaign.AmnestySite,1);
            Turns->ResolveAmnesty(Active,1,2,true);
        }
        TestTrue(TEXT("One optional reroll consumed"),Owner->Campaign.bUsedAmnesty);
        TestEqual(TEXT("No pending choice after decision"),Owner->Campaign.AmnestySite,0);
        TestEqual(TEXT("No ownership/casualty mutation from reroll"),Field->ArmyUnits,4);
        const auto Resolved=Field->Unrest;
        Turns->ResolveAmnesty(Active,1,2,true);
        TestTrue(TEXT("Replay cannot alter result"),Field->Unrest.Die==Resolved.Die && Field->Unrest.BoardDie==Resolved.BoardDie && Field->Unrest.DueTurn==Resolved.DueTurn);
    }
    return true;
}
#endif
#endif
