#include "CoreMinimal.h"
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "ArtOfWar.h"
#include "BattlefieldSurvey.h"
#include "EngineUtils.h"
#include "FighterPawn.h"
#include "FourArmies.h"
#include "GridOverlayActor.h"
#include "GridOverlayComponent.h"
#include "Skald_AIController.h"
#include "Skald_PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Tests/SkaldAutomationTestHelpers.h"
#include "UObject/UnrealType.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFrameTest, "Skald.FourArmies.SurfaceFrame",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldFrameTest::RunTest(const FString&)
{
    FSkaldSurfaceFrame Frame;
    Frame.Columns=48;
    Frame.Rows=48;
    Frame.Layers=1;
    Frame.Pitch=125;
    Frame.Board=FTransform(FVector(-1851.076874,-3922.622864,-2391.809866));
    Frame.Data.Init(0,48*48*5);
    Frame.Data[4]=31;
    TArray<uint8> Wire;
    FMemoryWriter Writer(Wire);
    bool OK=false;
    TestTrue(TEXT("Write surface"),Frame.NetSerialize(Writer,nullptr,OK) && OK);
    FSkaldSurfaceFrame Received;
    FMemoryReader Reader(Wire);
    TestTrue(TEXT("Read surface"),Received.NetSerialize(Reader,nullptr,OK) && OK);
    TestTrue(TEXT("Exact origin"),Received.Board.GetLocation()==Frame.Board.GetLocation());
    TestTrue(TEXT("Bits preserved"),Received.Data==Frame.Data);
    Wire.Pop();
    FMemoryReader Short(Wire);
    TestFalse(TEXT("Truncated payload"),Received.NetSerialize(Short,nullptr,OK));
    TestFalse(TEXT("Truncated payload cannot be accepted"),OK);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldClientFootprintTest, "Skald.FourArmies.ReplicatedFootprints",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldClientFootprintTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World=Fixture.Get();
    if (!TestNotNull(TEXT("World"),World)) return false;
    auto* Board=World->SpawnActor<AGridOverlayActor>();
    if (!TestNotNull(TEXT("Board"),Board)) return false;
    if (!Board->HasActorBegunPlay()) Board->DispatchBeginPlay();
    auto* Grid=Board->FindComponentByClass<UGridOverlayComponent>();
    const auto* Cell=FindFProperty<FStructProperty>(AFighterPawn::StaticClass(),TEXT("CurrentCell"));
    if (!TestNotNull(TEXT("Grid"),Grid) || !TestNotNull(TEXT("Anchor"),Cell)) return false;
    const FIntPoint A(1,1), B(2,1), C(3,1);
    auto* First=World->SpawnActor<AFighterPawn>();
    auto* Second=World->SpawnActor<AFighterPawn>(FVector(1000,0,0),FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("First"),First) || !TestNotNull(TEXT("Second"),Second)) return false;
    First->Stats.Health=Second->Stats.Health=10;
    auto Set=[&](AFighterPawn* Pawn,FIntPoint To) {
        *Cell->ContainerPtrToValuePtr<FIntPoint>(Pawn)=To;
        Grid->RefreshClientFighters();
    };
    Grid->SetOccupied(C,true);
    Set(First,A);
    Set(Second,B);
    const auto Revision=Grid->GetMarchRevision();
    Set(Second,A);
    TestFalse(TEXT("Old deployment cell released"),Grid->IsDynamicallyOccupied(B));
    Set(First,B);
    TestTrue(TEXT("Replacement remains occupied"),Grid->IsDynamicallyOccupied(A));
    TestTrue(TEXT("Movement invalidated"),Revision!=Grid->GetMarchRevision());
    Second->Stats.Health=0;
    Grid->RefreshClientFighters();
    TestFalse(TEXT("Casualty releases its cell"),Grid->IsDynamicallyOccupied(A));
    Grid->RefreshClientFighters(First);
    TestFalse(TEXT("Withdrawal releases remaining fighter"),Grid->IsDynamicallyOccupied(B));
    TestTrue(TEXT("Unrelated reservation survives"),Grid->IsDynamicallyOccupied(C));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldLayeredCutawayTest, "Skald.FourArmies.LayeredCutaways",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldLayeredCutawayTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World=Fixture.Get();
    if (!TestNotNull(TEXT("World"),World)) return false;
    auto* PC=World->SpawnActor<ASkaldPlayerController>();
    if (!TestNotNull(TEXT("Controller"),PC) || !TestNotNull(TEXT("Camera"),PC->PlayerCameraManager.Get())) return false;
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    auto* Focus=World->SpawnActor<AFighterPawn>(Eye+FVector(1600,0,-35),FRotator::ZeroRotator);
    auto* Other=World->SpawnActor<AFighterPawn>(Eye+FVector(0,1600,-35),FRotator::ZeroRotator);
    if (!Focus || !Other) return false;
    Focus->Stats.Health=Other->Stats.Health=10;
    const FName Tag(TEXT("SkaldCutaway"));
    TArray<AActor*> Props;
    for (int32 I=0;I<5;++I) {
        AActor* Prop=World->SpawnActor<AActor>();
        UBoxComponent* Box=NewObject<UBoxComponent>(Prop);
        Prop->SetRootComponent(Box);
        Box->InitBoxExtent(FVector(35));
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->SetWorldLocation(Eye+FVector(250*(1+I),0,0));
        Box->RegisterComponent();
        Prop->Tags.Add(Tag);
        Props.Add(Prop);
    }
    PC->HiddenActors.Add(Props[1]);
    PC->UpdateMarchCutaway(Focus);
    PC->UpdateMarchCutaway(Focus);
    TestEqual(TEXT("Four layers, one pre-hidden, no duplicate ownership"),PC->MarchCutaways.Num(),3);
    TestFalse(TEXT("Fifth layer stays visible"),PC->HiddenActors.Contains(Props[4]));
    FHitResult Hit;
    World->LineTraceSingleByChannel(Hit,Eye,Eye+FVector(1500,0,0),ECC_Visibility);
    TestTrue(TEXT("World visibility traces still hit the nearest prop"),Hit.GetActor()==Props[0]);
    World->LineTraceSingleByChannel(Hit,Eye,Eye+FVector(1500,0,0),ECC_WorldStatic);
    TestTrue(TEXT("Terrain collision remains"),Hit.GetActor()==Props[0]);
    Props[2]->Tags.Remove(Tag);
    PC->UpdateMarchCutaway(Focus);
    TestEqual(TEXT("Stop at untagged cover"),PC->MarchCutaways.Num(),1);
    PC->UpdateMarchCutaway(Other);
    TestFalse(TEXT("Switch restores foreground"),PC->HiddenActors.Contains(Props[0]));
    PC->UpdateMarchCutaway(Focus);
    PC->UpdateMarchCutaway(nullptr);
    TestTrue(TEXT("Deselect releases all owned props"),PC->MarchCutaways.IsEmpty());
    TestTrue(TEXT("Restore preserves externally hidden prop"),PC->HiddenActors.Contains(Props[1]));
    return true;
}

// Disposable standalone PIE worlds only. Never run against a campaign or
// connected players. Reconstruct the final public anchors, not a battle result.
struct FSkaldFoundationFixture
{
    static void Crowd(UWorld* World)
    {
        if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone ||
            !FParse::Param(FCommandLine::Get(),TEXT("SkaldCrowdProbe")) || !SkaldWar::Enabled()) return;
        for (TActorIterator<AFighterPawn> It(World);It;++It) return;
        auto* Grid=Skald::GridOverlay::FindActiveGridOverlay(World);
        if (!Grid || !Grid->HasInitializedGrid() || !Grid->HasSurfaceArrays()) return;
        auto Defs=SkaldArmies::Build(ESkaldFaction::Human);
        Defs.Append(SkaldArmies::Build(ESkaldFaction::Orc));
        const auto Survey=SkaldField::Analyze(Grid,Defs,false);
        TArray<AFighterPawn*> Units;
        // Use the nearest legal stop to each formation slot. Occupation and
        // clearance are recomputed with all previously deployed bodies.
        for (int32 Side=0;Side<2;++Side) {
            const int32 Profiles[]={1,8,9,3,1,8,9,3};
            for (int32 N=0;N<8;++N) {
                const FName Id(*FString::Printf(TEXT("%s-%02d"),Side ? TEXT("IRN") : TEXT("KIN"),Profiles[N]));
                const auto* Def=Defs.FindByPredicate([&](const FFighterDefinition& D){return D.Id==Id;});
                if (!Def) return;
                SkaldWar::FPlacement Space(Grid,Id,nullptr);
                FIntPoint At=FIntPoint::NoneValue;
                int32 Best=MAX_int32;
                for (int32 X=0;X<Grid->GetWidth()/2;++X) for (int32 Y=0;Y<Grid->GetLength();++Y) {
                    const int32 DX=X-(Grid->GetWidth()/2-4-3*(N/4));
                    const int32 DY=Y-(Grid->GetLength()/2-5+3*(N%4));
                    const int32 Dist=DX*DX+DY*DY;
                    const FIntPoint P(Side ? Grid->GetWidth()-1-X : X,Y);
                    if (Dist>=Best || !Survey.Preferred(Id,P) || Grid->IsDynamicallyOccupied(P) || !Space.Clear(P,P)) continue;
                    Best=Dist;
                    At=P;
                }
                if (Best==MAX_int32) return;
                const FTransform Pose(Grid->GridToWorld(At)+FVector(0,0,88));
                auto* Unit=World->SpawnActorDeferred<AFighterPawn>(AFighterPawn::StaticClass(),Pose,
                    nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                if (!Unit) return;
                Unit->FighterId=Id;
                Unit->Faction=Def->Faction;
                Unit->Stats=Def->Stats;
                Unit->bIsAttacker=!Side;
                Unit->SetAttackType(Def->AttackType);
                Unit->FinishSpawning(Pose);
                if (Unit->GetGrid()!=Grid || Unit->GetCurrentCell()!=At) return;
                Units.Add(Unit);
            }
        }
        auto* AI=World->SpawnActor<ASkaldAIController>();
        if (!AI) return;
        int32 Contact=0, Moves=0, Waiting=0, Started[2]={};
        for (auto* Unit:Units) {
            Unit->ActionsRemaining=2;
            Unit->BeginActivation();
            const FIntPoint From=Unit->GetCurrentCell();
            const int32 Side=Unit->bIsAttacker ? 0 : 1;
            const bool CanHit=Units.ContainsByPredicate([Unit](const AFighterPawn* Other) {
                return Unit->bIsAttacker!=Other->bIsAttacker && SkaldWar::Resolve(Unit,Other).Legal();
            });
            if (CanHit) { ++Contact; continue; }
            const auto To=SkaldWar::Approach(*Unit,nullptr);
            TArray<FIntPoint> Path;
            int32 Cost=0;
            bool Pendant=false, Engaged=false;
            if (To==From || !Unit->PreviewMarch(To,Path,Cost,Pendant,Engaged)) {
                ++Waiting;
                UE_LOG(LogTemp,Display,TEXT("[CrowdWait] %s %s -> %s"),*Unit->FighterId.ToString(),*From.ToString(),*To.ToString());
                continue;
            }
            ++Moves;
            if (!Started[Side]) {
                AI->bAIControlsDefenderSide=Side!=0;
                Started[Side]=AI->TryMoveTowardsNearestEnemy(Unit) ? 1 : 0;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("[CrowdProbe] Units=%d Contact=%d Routes=%d Waiting=%d AI=%d/%d"),
               Units.Num(),Contact,Moves,Waiting,Started[0],Started[1]);
        AI->Destroy();
    }

    static void Run(UWorld* World)
    {
        if (!World || World->WorldType!=EWorldType::PIE || World->GetNetMode()!=NM_Standalone ||
            !World->GetMapName().Contains(TEXT("Skald_BM_Forest_Camp_01")) ||
            !FParse::Param(FCommandLine::Get(),TEXT("SkaldMarchTerrain")) || !SkaldWar::Enabled()) return;
        for (TActorIterator<AFighterPawn> It(World);It;++It) return;
        auto* Grid=Skald::GridOverlay::FindActiveGridOverlay(World);
        if (!Grid || !Grid->HasSurfaceArrays()) return;
        auto* Filter=IConsoleManager::Get().FindConsoleVariable(TEXT("skald.ApproachFilter"));
        auto* Verify=IConsoleManager::Get().FindConsoleVariable(TEXT("skald.VerifyMarch"));
        const int32 WasFilter=Filter->GetInt(), WasVerify=Verify->GetInt();
        Filter->Set(2,ECVF_SetByConsole);
        Verify->Set(1,ECVF_SetByConsole);
        TArray<AFighterPawn*> Units;
        const auto Spawn=[&](bool Attack,FIntPoint At) {
            const FName Id(Attack ? TEXT("KIN-01") : TEXT("IRN-01"));
            const auto Defs=SkaldArmies::Build(Attack ? ESkaldFaction::Human : ESkaldFaction::Orc);
            const auto* Def=Defs.FindByPredicate([&](const FFighterDefinition& D){return D.Id==Id;});
            if (!Def) return;
            const FTransform Pose(Grid->GridToWorld(At)+FVector(0,0,88));
            AFighterPawn* Unit=World->SpawnActorDeferred<AFighterPawn>(AFighterPawn::StaticClass(),Pose,
                nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (!Unit) return;
            Unit->FighterId=Id;
            Unit->Faction=Def->Faction;
            Unit->Stats=Def->Stats;
            Unit->bIsAttacker=Attack;
            Unit->SetAttackType(Def->AttackType);
            Unit->FinishSpawning(Pose);
            Unit->ActionsRemaining=2;
            if (Unit->GetGrid()==Grid && Unit->GetCurrentCell()==At) Units.Add(Unit);
        };
        Spawn(false,{47,26});
        const FIntPoint Positions[]={{41,17},{42,9},{38,13},{46,13},{45,17},{45,12},{46,15},{46,21},{45,19},{47,12}};
        for (const auto& P:Positions) Spawn(true,P);
        if (Units.Num()==11) {
            AFighterPawn* Defender=Units[0];
            Defender->BeginActivation();
            const FIntPoint Exit(47,27);
            TArray<FIntPoint> Path;
            int32 Cost=0;
            bool Pendant=false, Contact=false;
            const bool Legal=Defender->PreviewMarch(Exit,Path,Cost,Pendant,Contact);
            const auto Next=SkaldWar::Approach(*Defender,nullptr);
            int32 Approaches=0;
            for (int32 I=1;I<Units.Num();++I) {
                Units[I]->BeginActivation();
                if (SkaldWar::Approach(*Units[I],nullptr)!=Units[I]->GetCurrentCell()) ++Approaches;
            }
            UE_LOG(LogTemp,Display,TEXT("[FoundationFixture] ExitLegal=%d Cost=%d Next=%s AttackerRoutes=%d/10"),
                Legal,Cost,*Next.ToString(),Approaches);
            auto* AI=World->SpawnActor<ASkaldAIController>();
            if (AI) {
                AI->bAIControlsDefenderSide=true;
                const bool Started=AI->TryMoveTowardsNearestEnemy(Defender);
                UE_LOG(LogTemp,Display,TEXT("[FoundationFixture] AIStarted=%d Destination=%s AP=%d"),
                    Started,*Defender->GetCurrentCell().ToString(),Defender->ActionsRemaining);
                AI->Destroy();
            }
            const FIntPoint TestCell(41,17);
            const bool Marker=Grid->AddTrapMarker(TestCell)!=nullptr;
            FSkaldSurfaceFrame Frame;
            Grid->WriteSurface(Frame);
            const auto Before=Grid->GetMarchRevision();
            const bool Occupied=Grid->IsDynamicallyOccupied(TestCell);
            const bool Read=Grid->ReadSurface(Frame);
            UE_LOG(LogTemp,Display,TEXT("[FoundationFixture] Read=%d Occupied=%d Trap=%d Invalidated=%d"),
                Read,Occupied && Grid->IsDynamicallyOccupied(TestCell),Marker && Grid->HasTrapMarker(TestCell),
                Grid->GetMarchRevision()!=Before);
            Grid->RemoveTrapMarker(TestCell);
            Grid->bHostSurface=false;
        } else UE_LOG(LogTemp,Error,TEXT("[FoundationFixture] Only %d of 11 anchors initialized"),Units.Num());
        Filter->Set(WasFilter,ECVF_SetByConsole);
        Verify->Set(WasVerify,ECVF_SetByConsole);
    }
};
static FAutoConsoleCommandWithWorld GSkaldProbeFoundation(TEXT("Skald.ProbeFoundation"),
    TEXT("Standalone disposable Forest Camp PIE diagnostic. End PIE immediately afterwards."),
    FConsoleCommandWithWorldDelegate::CreateStatic(&FSkaldFoundationFixture::Run));
static FAutoConsoleCommandWithWorld GSkaldProbeCrowd(TEXT("Skald.ProbeCrowd"),
    TEXT("Standalone -SkaldCrowdProbe disposable measured worlds only. Quit afterwards."),
    FConsoleCommandWithWorldDelegate::CreateStatic(&FSkaldFoundationFixture::Crowd));
#endif
