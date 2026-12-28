#include "ChampionRules.h"
#include "ClashRules.h"
#include "ArtOfWar.h"
#include "FourArmies.h"
#include "GridBattleManager.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "FighterPawn.h"
#include "GridOverlayActor.h"
#include "GridOverlayComponent.h"
#include "Skald_GameInstance.h"
#include "Skald_PlayerController.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldChampionFrameworkTest, "Skald.FourArmies.ChampionFramework",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

#if WITH_EDITOR
// Use the same authority fixture as support orders. Inject just the final die so
// the Ward decision is deterministic without replacing the match random stream.
struct FSkaldReactionProbe {
    static void CheckFortitude(FAutomationTestBase& Test, AFighterPawn* Mover, AFighterPawn* Enemy) {
        auto& Game=*Mover->GetGameInstance<USkaldGameInstance>();
        Game.PendingBattle.bAttackerIsAI=true;
        Mover->FollowKind=SkaldReact::Kind::Entry;
        Mover->FollowOther=Enemy;
        Mover->FollowDamage=3;
        Mover->FollowFace=4;
        Mover->GuardFollow();
        Test.TestEqual(TEXT("Fortitude protects even before unlock"),Mover->Stats.Health,8);
        Test.TestTrue(TEXT("Fortitude records round expenditure"),bool(Mover->LionFlags&SkaldRune::Fortitude));
        Test.TestFalse(TEXT("Fortitude releases the attack continuation"),Mover->IsResolvingQueuedAttack());
    }

    static void CheckWood(FAutomationTestBase& Test,AFighterPawn* Source,AFighterPawn* Enemy,
                          AFighterPawn* Ally,AFighterPawn* Other) {
        auto& Game=*Source->GetGameInstance<USkaldGameInstance>();
        Game.PendingBattle.bAttackerIsAI=true;
        Game.PendingBattle.bDefenderIsAI=true;
        Source->ChampionAwards=SkaldChampions::FirstBlood;
        const int32 Id=Source->LionId();
        const auto Here=Source->GetCurrentCell();
        if (Id==37 || Id==38 || Id==41 || Id==44) {
            FSkaldMovePreview Route;
            Route.Path={Here,Here+FIntPoint(0,-1)};
            Source->RecordLionPath(Route,true);
            if (Id==37) Test.TestTrue(TEXT("Flowing Guard from normal movement"),bool(Source->LionFlags&SkaldWood::Guard));
            if (Id==44) {
                Route.Path={Here,Here+FIntPoint(-1,0),Here+FIntPoint(-2,0),Here+FIntPoint(-3,0),Here+FIntPoint(-4,0),Here+FIntPoint(-5,0)};
                Source->RecordLionPath(Route,true);
            }
            if (Id==38 || Id==44)
                Test.TestEqual(TEXT("Dancing Blades or Dance and Momentum"),SkaldWar::Modifiers(Source,Enemy,true,Here).Dice,Id==44 ? 2 : 1);
            if (Id==41) {
                Source->PerformAttack(Enemy);
                Test.TestTrue(TEXT("Swift Cut committed on melee declaration"),bool(Source->LionFlags&SkaldLion::Used));
                Source->CancelQueuedAttack();
            }
            return;
        }
        if (Id==39) {
            Source->Stats.AttackRange=15;
            Source->SetAttackType(EFighterAttackType::Ranged);
            Source->PerformAttack(Enemy);
            Test.TestTrue(TEXT("Patient Aim declared"),bool(Source->LionFlags&SkaldLion::Used));
            Source->CancelQueuedAttack();
            return;
        }
        if (Id==40) {
            // Let the defender hold the spear and give the active fighter a missed attack.
            Enemy->FighterId=TEXT("OME-04");
            Enemy->ChampionAwards=SkaldChampions::FirstBlood;
        }
        Source->PendingAttackTarget=Enemy;
        Source->bHasPendingDiceResult=true;
        Source->bKitFullAttack=true;
        Source->bDeclaredMelee=Id!=43;
        Source->bChampionSpell=Id==43;
        auto& Result=Source->PendingAttackDiceResult;
        Result.StartingHealth=Enemy->Stats.Health;
        Result.DiceOutcomes.AddDefaulted();
        auto& Die=Result.DiceOutcomes[0];
        Die.RollValue=Id==40 ? 1 : 5;
        Die.bHit=Id!=40;
        Die.Damage=0;
        SeedSix(Game);
        Source->FinalizeQueuedAttack();
        if (Id==40) {
            Test.TestEqual(TEXT("Counterthrust damages attacker once"),Source->Stats.Health,6);
            Test.TestTrue(TEXT("Spear spends reaction"),bool(Enemy->LionFlags&SkaldLion::Used));
        }
        if (Id==42 && Other) Test.TestEqual(TEXT("Reaping Arc hits the other enemy"),Other->Stats.Health,5);
        if (Id==43) Test.TestTrue(TEXT("Veil on allied recipient"),bool(Ally->LionFlags&SkaldWood::Veil));
        if (Id==45) Test.TestTrue(TEXT("Roots after zero damage hit"),bool(Enemy->LionFlags&SkaldWood::Roots));
        Test.TestFalse(TEXT("Wood follow-up releases attack"),Source->IsResolvingQueuedAttack());
    }

    static void CheckRuneAttack(FAutomationTestBase& Test, AFighterPawn* Source,
                                AFighterPawn* Primary, AFighterPawn* Ally, AFighterPawn* Secondary) {
        auto& Game=*Source->GetGameInstance<USkaldGameInstance>();
        Game.PendingBattle.bAttackerIsAI=true;
        Source->ChampionAwards=SkaldChampions::FirstBlood;
        const int32 Id=Source->LionId();
        if (Id==27 || Id==33) {
            if (Id==27) {
                Source->Stats.AttackRange=13;
                Source->SetAttackType(EFighterAttackType::Ranged);
            }
            if (Id==33) Source->LionFlags|=SkaldLion::TravelReady;
            Source->PerformAttack(Primary);
            Test.TestTrue(TEXT("Attack declaration commits the optional/ready modifier"),
                          bool(Source->LionFlags&SkaldLion::Used));
            Test.TestEqual(TEXT("Attack spends exactly one action"),Source->GetActionsRemaining(),1);
            Source->CancelQueuedAttack();
            return;
        }
        Source->PendingAttackTarget=Primary;
        Source->bHasPendingDiceResult=true;
        Source->bKitFullAttack=true;
        Source->bDeclaredMelee=Id!=31;
        Source->bChampionSpell=Id==31;
        auto& Result=Source->PendingAttackDiceResult;
        Result.StartingHealth=Primary->Stats.Health;
        Result.HitCount=2;
        Result.DiceOutcomes.AddDefaulted(2);
        Result.DiceOutcomes[0].RollValue=5;
        Result.DiceOutcomes[0].bHit=true;
        Result.DiceOutcomes[0].Damage=2;
        Result.DiceOutcomes[1].RollValue=6;
        Result.DiceOutcomes[1].bHit=Result.DiceOutcomes[1].bCritical=true;
        Result.DiceOutcomes[1].Damage=4;
        if (Id==26) {
            Source->PrepareKitDamage();
            Test.TestEqual(TEXT("Grudge Hew improves the normal hit"),Result.DiceOutcomes[0].Damage,3);
            Test.TestEqual(TEXT("Grudge Hew leaves the critical intact"),Result.DiceOutcomes[1].Damage,4);
            Source->CancelQueuedAttack();
            return;
        }
        if (Id==32) Source->LionFlags|=SkaldLion::TravelReady;
        if (Id==29) {
            Primary->Stats.Health=0;
            SeedSix(Game);
        }
        Source->FinalizeQueuedAttack();
        if (Id==29 && Secondary)
            Test.TestEqual(TEXT("Cleave wounds a second target beside the dead primary"),Secondary->Stats.Health,5);
        if (Id==30) Test.TestTrue(TEXT("Hammerfall marks the surviving target"),bool(Primary->LionFlags&SkaldRune::Hammer));
        if (Id==31) Test.TestTrue(TEXT("A spell hit grants Aegis to an ally"),bool(Ally->LionFlags&SkaldRune::Aegis));
        if (Id==32) Test.TestTrue(TEXT("Tusked Impact marks the surviving target"),bool(Primary->LionFlags&SkaldRune::Tusk));
        Test.TestFalse(TEXT("Follow-up completes the attack continuation"),Source->IsResolvingQueuedAttack());
    }

    static void SeedSix(USkaldGameInstance& Game) {
        int32 Seed=0;
        for (FRandomStream Trial(Seed); Trial.RandRange(1,6)!=6; Trial.Initialize(++Seed)) {}
        Game.CombatRandomStream.Initialize(Seed);
    }

    static void CheckEntry(FAutomationTestBase& Test, AFighterPawn* Mover, AFighterPawn* Spear,
                           const FStructProperty& Cell, bool Brace) {
        auto& Game=*Mover->GetGameInstance<USkaldGameInstance>();
        const FIntPoint Origin=Mover->GetCurrentCell();
        *Cell.ContainerPtrToValuePtr<FIntPoint>(Spear)=Origin+FIntPoint(-3,0);
        Spear->FighterId=Brace ? TEXT("KIN-06") : TEXT("IRN-06");
        Spear->ChampionAwards=SkaldChampions::FirstBlood;
        Mover->Stats.Movement=4;
        Game.PendingBattle.bDefenderIsAI=true;
        SeedSix(Game);
        if (!Brace) Mover->Stats.Health=1;
        const FIntPoint ContactCell=Origin+FIntPoint(-1,0);
        Mover->MoveToCell(ContactCell);
        Test.TestEqual(TEXT("Voluntary entry commits the destination"),Mover->GetCurrentCell(),ContactCell);
        Test.TestTrue(TEXT("AI spear reacts and spends its round use"),bool(Spear->LionFlags&SkaldLion::Used));
        Test.TestEqual(TEXT("Entry reaction applies printed critical wounds"),Mover->Stats.Health,Brace ? 6 : 0);
        Test.TestFalse(TEXT("Entry releases its continuation"),Mover->IsResolvingQueuedAttack());
        Test.TestFalse(TEXT("Reaction kill cannot earn Fury"),bool(Spear->LionFlags&SkaldOrders::FuryReady));
        if (Brace) {
            Game.GridBattleManager->StartRound();
            Test.TestFalse(TEXT("Next round refreshes Brace"),bool(Spear->LionFlags&SkaldLion::Used));
        } else {
            Skald::Tests::TickAutomationTimers(*Mover->GetWorld(),12,.25f);
            Test.TestTrue(TEXT("Lethal Skwer releases the active fighter"),
                          Game.GridBattleManager->GetActiveFighter()!=Mover);
        }
    }

    static void CheckFollow(FAutomationTestBase& Test, AFighterPawn* Source, AFighterPawn* Primary,
                            AFighterPawn* Other, bool WildMagic) {
        auto& Game=*Source->GetGameInstance<USkaldGameInstance>();
        Game.PendingBattle.bAttackerIsAI=true;
        Source->ChampionAwards=SkaldChampions::FirstBlood;
        Source->PendingAttackTarget=Primary;
        Source->bHasPendingDiceResult=true;
        Source->bKitFullAttack=true;
        Source->bDeclaredMelee=!WildMagic;
        Source->bChampionSpell=WildMagic;
        Source->PendingAttackDiceResult.CriticalHitCount=WildMagic ? 2 : 0;
        Primary->Stats.Health=0;
        Other->Stats.Health=WildMagic ? 2 : 10;
        SeedSix(Game);
        Test.TestTrue(TEXT("Full attack finds an eligible follow-up beside the dead primary"),
                      Source->BeginFollow(Primary));
        Test.TestEqual(TEXT("Authority applies the follow-up damage"),Other->Stats.Health,WildMagic ? 0 : 6);
        Test.TestFalse(TEXT("Full attack releases its continuation once"),Source->IsResolvingQueuedAttack());
        if (WildMagic) {
            Test.TestTrue(TEXT("A personal splash kill can earn Fury"),bool(Source->LionFlags&SkaldOrders::FuryReady));
        }
    }

    static void Check(FAutomationTestBase& Test,AFighterPawn* Mover,AFighterPawn* Spear) {
        Mover->FighterId=FName(TEXT("KIN-07"));
        Mover->ChampionAwards=SkaldChampions::FirstBlood;
        Spear->FighterId=FName(TEXT("IRN-06"));
        Spear->ChampionAwards=SkaldChampions::KillShot;
        Mover->FollowKind=SkaldReact::Kind::Entry;
        Mover->FollowOther=Spear;
        const auto Actions=Mover->GetActionsRemaining();
        Test.TestTrue(TEXT("Interrupt blocks new order"),Mover->IsResolvingQueuedAttack());
        Mover->ClashToken=FGuid::NewGuid();
        Mover->ClashChoice=SkaldClash::Choice::Trigger;
        Mover->ClashVictim=Spear;
        auto* World=Mover->GetWorld();
        Mover->bIsEngaged=true;
        auto& CombatStream=Mover->GetGameInstance<USkaldGameInstance>()->CombatRandomStream;
        const int32 BeforeDisengage=CombatStream.GetCurrentSeed();
        Test.TestFalse(TEXT("Disengage cannot replace a pending reaction"),
                       Mover->TryDisengageToCell(Mover->GetCurrentCell()+FIntPoint(0,-1)));
        Test.TestEqual(TEXT("Rejected movement does not consume a die"),CombatStream.GetCurrentSeed(),BeforeDisengage);
        Mover->bIsEngaged=false;
        auto* Unrelated=World->SpawnActor<ASkaldPlayerController>();
        const FGuid Token=Mover->ClashToken;
        Mover->AnswerClash(Unrelated,Token,true);
        Mover->AnswerClash(nullptr,FGuid::NewGuid(),true);
        Test.TestTrue(TEXT("Wrong controller and stale token cannot consume the choice"),
                      Mover->ClashToken==Token);
        World->GetTimerManager().SetTimer(Mover->ClashTimer,Mover,&AFighterPawn::ExpireClash,45.f,false);
        Skald::Tests::TickAutomationTimers(*World,177,.25f);
        Test.TestTrue(TEXT("Mover waits before the deadline"),Mover->IsResolvingQueuedAttack());
        Skald::Tests::TickAutomationTimers(*World,8,.25f);
        Test.TestFalse(TEXT("Timeout passes and releases mover"),Mover->IsResolvingQueuedAttack());
        Test.TestFalse(TEXT("Timed-out pass preserves Skwer"),bool(Spear->LionFlags&SkaldLion::Used));
        Mover->AnswerClash(nullptr,Token,true);
        Test.TestFalse(TEXT("Expired token replay cannot spend Skwer"),bool(Spear->LionFlags&SkaldLion::Used));
        Mover->FollowKind=SkaldReact::Kind::Entry;
        Mover->FollowOther=Spear;
        Mover->FollowFace=6;
        Mover->FollowDamage=SkaldReact::Weapon(18,5).Wounds(6,4);
        Mover->AnswerFollow(SkaldClash::Choice::Protect,true);
        Test.TestEqual(TEXT("Ward absorbs one point from Skwer"),Mover->Stats.Health,6);
        Test.TestTrue(TEXT("Ward spent"),bool(Mover->LionFlags&SkaldLion::Used));
        Test.TestTrue(TEXT("Reaction critical credited to spear"),bool(Spear->ChampionAwards&SkaldChampions::CriticalStrike));
        Test.TestEqual(TEXT("Reaction spends no mover action"),Mover->GetActionsRemaining(),Actions);
        Test.TestFalse(TEXT("Reaction finished"),Mover->IsResolvingQueuedAttack());
    }
};

static bool CheckBattleOrders(FAutomationTestBase& Test)
{
    bool bPassHedge=true;
    for (const auto* Profile : {TEXT("KIN-10"), TEXT("IRN-10"), TEXT("RUN-10"), TEXT("OME-10"),
                               TEXT("KIN-11"), TEXT("IRN-11"), TEXT("RUN-11"), TEXT("OME-11"),
                               TEXT("OME-01"), TEXT("OME-02"), TEXT("OME-03"), TEXT("OME-04"), TEXT("OME-05"),
                               TEXT("OME-06"), TEXT("OME-07"), TEXT("OME-08"), TEXT("OME-09"),
                               TEXT("RUN-01"), TEXT("RUN-02"), TEXT("RUN-03"), TEXT("RUN-04"), TEXT("RUN-04"), TEXT("RUN-05"),
                               TEXT("RUN-06"), TEXT("RUN-07"), TEXT("RUN-08"), TEXT("RUN-09"),
                               TEXT("IRN-08"), TEXT("KIN-07"), TEXT("KIN-01"), TEXT("IRN-01"), TEXT("KIN-05"), TEXT("IRN-07")})
    {
        using namespace SkaldOrders;
        Skald::Tests::FScopedAutomationTestWorld Fixture;
        UWorld* World=Fixture.Get();
        if (!Test.TestNotNull(TEXT("Support test world"),World)) return false;
        auto* Game=World->GetGameInstance<USkaldGameInstance>();
        auto* Board=World->SpawnActor<AGridOverlayActor>();
        const auto* Cell=FindFProperty<FStructProperty>(AFighterPawn::StaticClass(),TEXT("CurrentCell"));
        if (!Game || !Board || !Cell) return false;
        if (!Board->HasActorBegunPlay()) Board->DispatchBeginPlay();
        auto* Grid=Board->FindComponentByClass<UGridOverlayComponent>();
        if (!Grid) return false;
        auto* Manager=NewObject<UGridBattleManager>(World);
        Game->GridBattleManager=Manager;
        TArray<FFighter> Army;
        Army.AddDefaulted(1);
        Army[0].Stats.Health=10;
        Army[0].Stats.ArmyCost=2;
        Army[0].Faction=ESkaldFaction::Human;
        auto Defence=Army;
        Defence[0].Faction=ESkaldFaction::Orc;
        Manager->InitBattle(Army,Defence);
        const FIntPoint Centre(Grid->GetWidth()/2,Grid->GetLength()/2);
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const auto Add=[&](const TCHAR* Id,FIntPoint Offset,bool Friendly) {
            auto* Pawn=World->SpawnActor<AFighterPawn>(FVector::ZeroVector,FRotator::ZeroRotator,Spawn);
            *Cell->ContainerPtrToValuePtr<FIntPoint>(Pawn)=Centre+Offset;
            Pawn->FighterId=FName(Id);
            Pawn->Faction=Friendly ? ESkaldFaction::Human : ESkaldFaction::Orc;
            Pawn->InitializeMaxHealth(20);
            Pawn->Stats.Health=10;
            Manager->RegisterFighter(Pawn,Friendly);
            return Pawn;
        };
        auto* Source=Add(Profile,{0,0},true);
        auto* First=Add(TEXT("KIN-01"),{2,0},true);
        auto* Second=Add(TEXT("KIN-01"),{0,2},true);
        const FName TestId(Profile);
        const int32 RuneId=SkaldRune::Id(TCHAR_TO_UTF8(Profile));
        const int32 WoodId=SkaldWood::Id(TCHAR_TO_UTF8(Profile));
        auto* Enemy=Add(TEXT("IRN-01"),WoodId==42 ? FIntPoint(-2,-2) :
            WoodId==40 || WoodId==41 || WoodId==45 ? FIntPoint(-2,0) : RuneId==29 ? FIntPoint(-2,-2) :
            RuneId==33 ? FIntPoint(-2,0) : FIntPoint(-5,0),false);
        auto* CleaveTarget=(RuneId==29 || WoodId==42) ? Add(TEXT("IRN-02"),{-2,0},false) : nullptr;
        const bool Follow=TestId==TEXT("KIN-05") || TestId==TEXT("IRN-07");
        auto* SecondaryEnemy=Follow ? Add(TEXT("IRN-02"),TestId==TEXT("KIN-05") ? FIntPoint(-1,0) : FIntPoint(-4,0),false) : nullptr;
        Manager->StartRound();
        Manager->ConfirmInitiativeRoll(6,1);
        Skald::Tests::TickAutomationTimers(*World,12,.25f);
        if (!Test.TestTrue(TEXT("Activate support fighter"),Manager->ActivateFighter(Source))) return false;
        if (WoodId>=37 && WoodId<=45) {
            FSkaldReactionProbe::CheckWood(Test,Source,Enemy,First,CleaveTarget);
            Game->GridBattleManager=nullptr;
            continue;
        }
        if (TestId==TEXT("RUN-04")) {
            Enemy->FighterId=FName(TEXT("RUN-04"));
            Enemy->ChampionAwards=SkaldChampions::FirstBlood;
            Game->PendingBattle.bDefenderIsAI=!bPassHedge;
            Source->Stats.Movement=6;
            const FIntPoint Destination=Centre+FIntPoint(-3,0);
            const FSkaldMovePreview Fresh=Source->PreviewMove(Destination);
            TArray<FIntPoint> CachedPath;
            int32 CachedCost=0;
            bool bPendant=false, bContact=false;
            Test.TestTrue(TEXT("March field finds the legal Hedge approach"),
                          Source->PreviewMarch(Destination,CachedPath,CachedCost,bPendant,bContact));
            Test.TestTrue(TEXT("March field path matches fresh search"),CachedPath==Fresh.Path);
            if (Test.TestFalse(TEXT("Hedge fixture landing starts unoccupied"),Grid->IsOccupied(Destination))) {
                Grid->SetOccupied(Destination,true);
                Test.TestFalse(TEXT("Occupancy invalidates cached landing"),
                               Source->PreviewMarch(Destination,CachedPath,CachedCost,bPendant,bContact));
                Grid->SetOccupied(Destination,false);
                Test.TestTrue(TEXT("Clearing occupancy restores the cached landing"),
                              Source->PreviewMarch(Destination,CachedPath,CachedCost,bPendant,bContact));
            }
            Source->MoveToCell(Destination);
            if (bPassHedge) {
                Test.TestEqual(TEXT("Passed Hedge resumes to the original destination"),Source->GetCurrentCell(),Destination);
                Test.TestFalse(TEXT("Passed Hedge preserves the use"),bool(Enemy->LionFlags&SkaldLion::Used));
            } else {
                Test.TestTrue(TEXT("Accepted Hedge stops the mover early"),
                              Source->GetCurrentCell()!=Centre && Source->GetCurrentCell()!=Destination);
                Test.TestTrue(TEXT("Accepted Hedge spends the defender use"),bool(Enemy->LionFlags&SkaldLion::Used));
            }
            Test.TestEqual(TEXT("Hedge preserves the second action"),Source->GetActionsRemaining(),1);
            if (Test.TestTrue(TEXT("Hedge movement is still in flight"),Source->IsMoving())) {
                const FIntPoint CommittedCell=Source->GetCurrentCell();
                Source->MoveToCell(Centre);
                Test.TestEqual(TEXT("Duplicate move preserves the committed landing"),
                               Source->GetCurrentCell(),CommittedCell);
                Test.TestEqual(TEXT("Duplicate move preserves the second action"),Source->GetActionsRemaining(),1);
            }
            Test.TestEqual(TEXT("Hedge deals no damage"),Source->Stats.Health,10);
            Test.TestFalse(TEXT("Hedge releases input"),Source->IsResolvingQueuedAttack());
            bPassHedge=false;
            Game->GridBattleManager=nullptr;
            continue;
        }
        if (TestId==TEXT("RUN-01")) {
            FSkaldReactionProbe::CheckFortitude(Test,Source,Enemy);
            Source->ChampionAwards=SkaldChampions::FirstBlood;
            Source->FinishActivation();
            Test.TestFalse(TEXT("Stance requires unlock at activation start"),bool(Source->LionFlags&SkaldRune::Stance));
            Source->BeginActivation();
            Source->FinishActivation();
            Test.TestTrue(TEXT("Stationary activation earns Stance"),bool(Source->LionFlags&SkaldRune::Stance));
            First->GrantRune(Source,SkaldRune::Stone);
            First->GrantRune(Second,SkaldRune::Aegis);
            First->RefreshRuneRound(false);
            Test.TestTrue(TEXT("Wards survive round refresh"),bool(First->LionFlags&SkaldRune::Stone));
            Source->ExpireRunes();
            Test.TestFalse(TEXT("Source activation removes its ward"),bool(First->LionFlags&SkaldRune::Stone));
            Test.TestTrue(TEXT("Unrelated source retains Aegis"),bool(First->LionFlags&SkaldRune::Aegis));
            Second->Stats.Health=0;
            First->RefreshRuneRound(false);
            Test.TestTrue(TEXT("Dead caster grace round"),bool(First->LionFlags&SkaldRune::Aegis));
            First->RefreshRuneRound(false);
            Test.TestFalse(TEXT("Dead caster ward expires"),bool(First->LionFlags&SkaldRune::Aegis));
            Game->GridBattleManager=nullptr;
            continue;
        }
        if (RuneId>=26 && RuneId<=33) {
            FSkaldReactionProbe::CheckRuneAttack(Test,Source,Enemy,First,CleaveTarget);
            Game->GridBattleManager=nullptr;
            continue;
        }
        if (TestId==TEXT("KIN-01") || TestId==TEXT("IRN-01")) {
            FSkaldReactionProbe::CheckEntry(Test,Source,Enemy,*Cell,TestId==TEXT("KIN-01"));
            Game->GridBattleManager=nullptr;
            continue;
        }
        if (Follow) {
            FSkaldReactionProbe::CheckFollow(Test,Source,Enemy,SecondaryEnemy,TestId==TEXT("IRN-07"));
            Game->GridBattleManager=nullptr;
            continue;
        }
        if (TestId==TEXT("KIN-07")) {
            FSkaldReactionProbe::Check(Test,Source,Enemy);
            Game->GridBattleManager=nullptr;
            continue;
        }
        const auto Stamp=Source->OrderStamp;
        const bool Healing=Role(TCHAR_TO_UTF8(Profile))==Kind::Mend;
        Source->ChampionAwards=SkaldChampions::FirstBlood;
        if (Source->LionId()==20)
        {
            Source->LionFlags=EarnPursuit(FuryReady,20,true,true);
            const FIntPoint Destination=Centre+FIntPoint(0,-1);
            Source->bIsEngaged=true;
            Test.TestFalse(TEXT("Engaged Savage Pursuit cannot move"),Source->TryPursuit(Destination,true));
            Source->bIsEngaged=false;
            Test.TestFalse(TEXT("Savage Pursuit rejects a route beyond three inches"),
                           Source->TryPursuit(Centre+FIntPoint(0,-4),true));
            Test.TestTrue(TEXT("Savage Pursuit accepts a legal route"),Source->TryPursuit(Destination,true));
            Test.TestEqual(TEXT("Savage Pursuit spends no normal action"),Source->GetActionsRemaining(),2);
            Test.TestTrue(TEXT("Savage Pursuit spends only its own bonus"),
                          (Source->LionFlags & (Pursuit|FuryReady))==FuryReady);
            Test.TestFalse(TEXT("Savage Pursuit cannot move twice"),Source->TryPursuit(Centre,true));
            Game->GridBattleManager=nullptr;
            continue;
        }
        const bool Enhanced=Enhancement(Source->LionId(),Source->Stats.Health)!=0;
        Test.TestFalse(TEXT("Reject stale support request"),Source->IssueOrder(FGuid::NewGuid(),First,nullptr,false,false));
        Test.TestFalse(TEXT("Reject opposing recipient"),Source->IssueOrder(Stamp,Enemy,nullptr,false,false));
        Test.TestFalse(TEXT("Reject duplicate recipient"),Source->IssueOrder(Stamp,First,First,false,false));
        Test.TestEqual(TEXT("Invalid requests preserve both actions"),Source->GetActionsRemaining(),2);
        if (TestId==TEXT("RUN-10")) Game->PendingBattle.bAttackerIsAI=true;
        if (!Test.TestTrue(FString::Printf(TEXT("%s submits a support order"),Profile),
                           Source->IssueOrder(Stamp,First,Healing ? nullptr : Second,Enhanced,false))) return false;
        Test.TestEqual(TEXT("Legal support costs one normal action"),Source->GetActionsRemaining(),1);
        Test.TestFalse(TEXT("Duplicate submission rejected"),Source->IssueOrder(Stamp,First,nullptr,false,false));
        Test.TestTrue(TEXT("First recipient records support"),(First->LionFlags & (Healing ? Mended : Inspired))!=0);
        Test.TestTrue(TEXT("Only Inspire grants the second recipient a die"),
                      bool(Second->LionFlags & ExtraDie)==!Healing);
        if (WoodId==46) Test.TestTrue(TEXT("Mend grants Lifewind"),bool(First->LionFlags&SkaldWood::Wind));
        if (WoodId==47) {
            Test.TestTrue(TEXT("First recipient gets Song"),bool(First->LionFlags&SkaldWood::Song));
            Test.TestFalse(TEXT("Second recipient gets ordinary Inspire"),bool(Second->LionFlags&SkaldWood::Song));
        }
        if (TestId==TEXT("RUN-11")) {
            Test.TestTrue(TEXT("First ally gains Ancestors"),bool(First->LionFlags&SkaldRune::Call));
            Test.TestFalse(TEXT("Second ally only gains Inspire"),bool(Second->LionFlags&SkaldRune::Call));
        }
        if (TestId==TEXT("RUN-10")) Test.TestTrue(TEXT("Wardstone follows a legal Mend"),bool(First->LionFlags&SkaldRune::Stone));
        Test.TestEqual(TEXT("Blood Covenant cost bypasses damage"),Source->Stats.Health,
                       FName(Profile)==FName(TEXT("IRN-10")) ? 8 : 10);
        Source->LionFlags &= ~SupportSpent;
        Test.TestFalse(TEXT("Recipient cap is independent of the source cap"),Source->CanOrder(First,false));
        if (FName(Profile)==FName(TEXT("IRN-10")))
        {
            Test.TestTrue(TEXT("Spend remaining normal action"),Source->ConsumeAction());
            *Cell->ContainerPtrToValuePtr<FIntPoint>(Enemy)=Centre+FIntPoint(-1,0);
            Source->LionFlags=EarnFury(0,true,true,true);
            Test.TestTrue(TEXT("Earned Blood Fury accepts an attack at zero normal actions"),
                          Source->IssueOrder(Stamp,Enemy,nullptr,false,true));
            Test.TestEqual(TEXT("Blood Fury does not spend normal actions"),Source->GetActionsRemaining(),0);
            Test.TestTrue(TEXT("Blood Fury records spent instead of ready"),
                          (Source->LionFlags & (FuryReady|FurySpent))==FurySpent);
            Test.TestFalse(TEXT("Duplicate Blood Fury is rejected"),
                           Source->IssueOrder(Stamp,Enemy,nullptr,false,true));
        }
        Source->FinishActivation();
        Test.TestFalse(TEXT("Finished activation invalidates order stamp"),Source->OrderStamp.IsValid());
        Game->GridBattleManager=nullptr;
    }
    return true;
}
#endif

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
#if WITH_EDITOR
    if (SkaldChampions::Enabled() && !CheckBattleOrders(*this)) return false;
#endif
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
