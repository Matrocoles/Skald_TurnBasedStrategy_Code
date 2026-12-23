#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Tests/SkaldAutomationTestHelpers.h"
#include "FighterPawn.h"
#include "GridBattleManager.h"
#include "GridOverlayActor.h"
#include "GridOverlayComponent.h"
#include "Skald_GameInstance.h"
#include "Skald_AIController.h"
#include "Skald_PlayerState.h"
#include "UObject/UnrealType.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldWithdrawalAuthorityTest,
    "Skald.Battle.Withdrawal.WholeFighterAndEdge",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldWithdrawalAuthorityTest::RunTest(const FString&)
{
    // Exercise the real grid, activation and withdrawal path independently on
    // each edge. Controlled initial cells avoid needing a movement animation.
    for (int32 Edge=0; Edge<4; ++Edge) {
        Skald::Tests::FScopedAutomationTestWorld Fixture;
        auto* World=Fixture.Get();
        if (!TestNotNull(TEXT("World"),World)) return false;
        auto* Game=World->GetGameInstance<USkaldGameInstance>();
        auto* Board=World->SpawnActor<AGridOverlayActor>();
        auto* Grid=Board ? Board->FindComponentByClass<UGridOverlayComponent>() : nullptr;
        if (!TestNotNull(TEXT("Grid"),Grid) || !Game) return false;
        if (!Board->HasActorBegunPlay()) Board->DispatchBeginPlay();
        const auto* Cell=FindFProperty<FStructProperty>(AFighterPawn::StaticClass(),TEXT("CurrentCell"));
        if (!TestNotNull(TEXT("Cell property"),Cell)) return false;
        auto* Manager=NewObject<UGridBattleManager>(World);
        Game->GridBattleManager=Manager;
        Game->PendingBattle.ArmyCountSent=12;
        Game->PendingBattle.FromTerritoryID=7;
        TArray<FFighter> Army;
        Army.AddDefaulted(2);
        for (auto& Model : Army) { Model.Stats.Health=10; Model.Stats.ArmyCost=3; Model.Faction=ESkaldFaction::Human; }
        auto Defence=Army;
        for (auto& Model : Defence) { Model.Faction=ESkaldFaction::Dwarf; Model.Stats.ArmyCost=2; }
        Manager->InitBattle(Army,Defence);
        const FIntPoint Centre(Grid->GetWidth()/2,Grid->GetLength()/2);
        const FIntPoint Edges[]={FIntPoint(0,Centre.Y),FIntPoint(Grid->GetWidth()-1,Centre.Y),
            FIntPoint(Centre.X,0),FIntPoint(Centre.X,Grid->GetLength()-1)};
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto Make=[&](const FIntPoint& At,bool Attacks,int32 Index) {
            auto* Pawn=World->SpawnActor<AFighterPawn>(FVector(200*Index,0,0),FRotator::ZeroRotator,Spawn);
            *Cell->ContainerPtrToValuePtr<FIntPoint>(Pawn)=At;
            Pawn->Stats.Health=7;
            Pawn->Stats.ArmyCost=Attacks ? 3 : 2;
            Pawn->Faction=Attacks ? ESkaldFaction::Human : ESkaldFaction::Dwarf;
            Pawn->InitializeMaxHealth(10);
            Manager->RegisterFighter(Pawn,Attacks);
            for (const auto& Occupied : Pawn->GetOccupiedCells()) Grid->SetOccupied(Occupied,true);
            return Pawn;
        };
        auto* Fighter=Make(Centre,true,0);
        auto* Ally=Make(Centre+FIntPoint(2,0),true,1);
        auto* Enemy=Make(Centre+FIntPoint(-2,0),false,2);
        auto* EnemyAlly=Make(Centre+FIntPoint(0,2),false,3);
        FSkaldWarrior Record;
        Record.Identity=FGuid::NewGuid(); Record.Profile=TEXT("Test");
        Record.Cost=3; Record.HP=Record.Maximum=10;
        Fighter->CampaignIndex=Manager->CompanyReport.Add(Record);
        auto AllyRecord=Record;
        AllyRecord.Identity=FGuid::NewGuid();
        Ally->CampaignIndex=Manager->CompanyReport.Add(AllyRecord);
        Fighter->CarriedKit=32;
        Fighter->bCampaignDamage=true;
        Manager->StartRound();
        Manager->ConfirmInitiativeRoll(6,1);
        Skald::Tests::TickAutomationTimers(*World,12,.25f);
        if (Edge==3) {
            // Real AI delegate and timer path. The opponent has already
            // exhausted both activations; the remaining ally must be selected.
            auto* AI=World->SpawnActor<ASkaldAIController>();
            auto* PS=World->SpawnActor<ASkaldPlayerState>();
            AI->PlayerState=PS;
            PS->SetPlayerId(101);
            PS->bIsAI=true;
            PS->Faction=ESkaldFaction::Human;
            Game->PendingBattle.AttackerPlayerID=PS->GetStablePlayerId();
            Game->PendingBattle.AttackerFaction=ESkaldFaction::Human;
            Game->PendingBattle.bAttackerIsAI=true;
            for (auto* Opponent : {Enemy,EnemyAlly}) { Opponent->BeginActivation(); Opponent->FinishActivation(); }
            for (const auto& Occupied : Fighter->GetOccupiedCells()) Grid->SetOccupied(Occupied,false);
            *Cell->ContainerPtrToValuePtr<FIntPoint>(Fighter)=Edges[Edge];
            for (const auto& Occupied : Fighter->GetOccupiedCells()) Grid->SetOccupied(Occupied,true);
            Fighter->Stats.Health=2;
            if (!AI->HasActorBegunPlay()) AI->DispatchBeginPlay();
            // Rebind after fixture ownership and the battle payload are assigned.
            Game->OnBattleMapStateChanged.Broadcast(false);
            Game->OnBattleMapStateChanged.Broadcast(true);
            if (!TestTrue(TEXT("Activate AI carrier"),Manager->ActivateFighter(Fighter))) return false;
            bool bAllyActivated=false;
            {
                TGuardValue<uint64> RestoreFrameCounter(GFrameCounter,GFrameCounter);
                for (int32 I=0; I<80 && !bAllyActivated; ++I) {
                    ++GFrameCounter;
                    World->GetTimerManager().Tick(.25f);
                    bAllyActivated=Manager->GetActiveFighter()==Ally;
                }
            }
            TestEqual(TEXT("AI preserves critically wounded carrier"),Manager->Withdrawals.Attack,3);
            TestEqual(TEXT("AI evacuates artifact"),Manager->Withdrawals.AttackKit,32);
            TestTrue(TEXT("AI same-side activation resumes"),bAllyActivated);
            Game->OnBattleMapStateChanged.Broadcast(false);
            Game->GridBattleManager=nullptr;
            continue;
        }
        if (!TestTrue(TEXT("Activate attacker"),Manager->ActivateFighter(Fighter))) return false;
        TestFalse(TEXT("Inactive ally cannot withdraw"),Manager->TryWithdraw(Ally));
        TestFalse(TEXT("Enemy cannot withdraw during attacker activation"),Manager->TryWithdraw(Enemy));
        TestFalse(TEXT("Interior cannot withdraw"),Manager->TryWithdraw(Fighter));
        for (const auto& Occupied : Fighter->GetOccupiedCells()) Grid->SetOccupied(Occupied,false);
        *Cell->ContainerPtrToValuePtr<FIntPoint>(Fighter)=Edges[Edge];
        for (const auto& Occupied : Fighter->GetOccupiedCells()) Grid->SetOccupied(Occupied,true);
        TestTrue(TEXT("Actual edge"),Fighter->AtBattleEdge());
        TestTrue(TEXT("Spend first action"),Fighter->ConsumeAction());
        TestTrue(TEXT("Spend last action"),Fighter->ConsumeAction());
        TestFalse(TEXT("Exhausted activation cannot withdraw"),Manager->TryWithdraw(Fighter));
        TestTrue(TEXT("Restore action for test"),Fighter->TryRestoreAction());
        const FIntPoint EnemyCell=Enemy->GetCurrentCell();
        const FIntPoint Inward[]={FIntPoint(1,0),FIntPoint(-1,0),FIntPoint(0,1),FIntPoint(0,-1)};
        *Cell->ContainerPtrToValuePtr<FIntPoint>(Enemy)=Edges[Edge]+Inward[Edge];
        TestFalse(TEXT("Engaged edge cannot withdraw"),Manager->TryWithdraw(Fighter));
        *Cell->ContainerPtrToValuePtr<FIntPoint>(Enemy)=EnemyCell;
        Fighter->Tags.Add(TEXT("KnockedDown"));
        TestFalse(TEXT("Knocked down cannot exit"),Manager->TryWithdraw(Fighter));
        Fighter->Tags.Remove(TEXT("KnockedDown"));
        Game->PendingBattle.bRevolt=true;
        TestFalse(TEXT("Revolutionary cannot exit"),Manager->TryWithdraw(Fighter));
        Game->PendingBattle.bRevolt=false;
        TestTrue(TEXT("One whole fighter leaves"),Manager->TryWithdraw(Fighter));
        TestEqual(TEXT("Cost counted once"),Manager->Withdrawals.Attack,3);
        TestEqual(TEXT("Artifact evacuated"),Manager->Withdrawals.AttackKit,32);
        TestTrue(TEXT("Wounded survivor recorded"),Manager->CompanyReport[0].bWithdrew && Manager->CompanyReport[0].bHurt &&
            Manager->CompanyReport[0].HP==7 && Manager->CompanyReport[0].Identity==Record.Identity);
        TestFalse(TEXT("Duplicate withdrawal"),Manager->TryWithdraw(Fighter));
        TestFalse(TEXT("No orphan initiative entry"),Manager->GetInitiativeOrderSnapshot().Contains(Fighter));
        TestFalse(TEXT("Edge cell released"),Grid->IsOccupied(Edges[Edge]));
        if (Edge==0 && TestTrue(TEXT("Defender can activate after exit"),Manager->ActivateFighter(Enemy))) {
            for (const auto& Occupied : Enemy->GetOccupiedCells()) Grid->SetOccupied(Occupied,false);
            *Cell->ContainerPtrToValuePtr<FIntPoint>(Enemy)=Edges[2];
            for (const auto& Occupied : Enemy->GetOccupiedCells()) Grid->SetOccupied(Occupied,true);
            TestFalse(TEXT("Defender with no route cannot exit"),Manager->TryWithdraw(Enemy));
            Game->PendingBattle.Refuge.Site=8;
            Game->PendingBattle.Refuge.Capacity=2;
            Game->PendingBattle.IsCapitalAttack=true;
            TestFalse(TEXT("External capital defender cannot exit"),Manager->TryWithdraw(Enemy));
            Game->PendingBattle.bRevolt=true;
            Enemy->bCapitalGarrison=true;
            TestFalse(TEXT("Capital revolt garrison cannot exit"),Manager->TryWithdraw(Enemy));
            Enemy->bCapitalGarrison=false;
            Game->PendingBattle.bRevolt=false;
            Game->PendingBattle.IsCapitalAttack=false;
            Game->PendingBattle.bNeutralDefence=true;
            TestFalse(TEXT("Neutral defender cannot exit"),Manager->TryWithdraw(Enemy));
            Game->PendingBattle.bNeutralDefence=false;
            Enemy->Stats.ArmyCost=3;
            TestFalse(TEXT("Whole cost exceeds remaining capacity"),Manager->TryWithdraw(Enemy));
            Enemy->Stats.ArmyCost=2;
            TestTrue(TEXT("Whole fighter fits remaining capacity"),Manager->TryWithdraw(Enemy));
            TestEqual(TEXT("Defender capacity consumed"),Manager->Withdrawals.Defence,2);
            if (TestTrue(TEXT("Last attacker activates"),Manager->ActivateFighter(Ally))) {
                for (const auto& Occupied : Ally->GetOccupiedCells()) Grid->SetOccupied(Occupied,false);
                *Cell->ContainerPtrToValuePtr<FIntPoint>(Ally)=Edges[Edge];
                for (const auto& Occupied : Ally->GetOccupiedCells()) Grid->SetOccupied(Occupied,true);
                TestTrue(TEXT("Last attacker can voluntarily concede"),Manager->TryWithdraw(Ally));
                Skald::Tests::TickAutomationTimers(*World,24,.25f);
                TestTrue(TEXT("All attackers withdrawn concludes battle"),Manager->HasBroadcastBattleConclusion());
                TestEqual(TEXT("No occupation by evacuated fighters"),Manager->GetAttackerSurvivorCost(),0);
                TestEqual(TEXT("Both costs return"),Manager->Withdrawals.Attack,6);
                TestTrue(TEXT("Both alive in report"),Manager->CompanyReport[0].HP>0 && Manager->CompanyReport[1].HP>0);
            }
        }
        Game->GridBattleManager=nullptr;
    }
    return true;
}
#endif
