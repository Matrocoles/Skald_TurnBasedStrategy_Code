#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

#include "DiceRollArena.h"
#include "UI/FocusedDice.h"
#include "Components/BoxComponent.h"
#include "DiceRollConfig.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "SkaldDiceD6.h"
#include "SkaldDiceManager.h"
#include "Tests/NetworkMatchDiceProbe.h"
#include "Tests/SkaldAutomationTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldLateRemoteDiceTest, "Skald.Dice.LateRemoteResult",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldLateRemoteDiceTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World)) return false;

    auto* Manager = World->GetGameInstance()->GetSubsystem<USkaldDiceManager>();
    auto* Probe = NewObject<UNetworkMatchDiceProbe>(World);
    Manager->OnDiceRollCompleted.AddDynamic(Probe, &UNetworkMatchDiceProbe::RecordRoll);
    const FGuid Id = FGuid::NewGuid();
    auto& Roll = Manager->AddRoll(1, 1, 0.f, Id, false, FLinearColor::Red, FLinearColor::Blue);
    Roll.bRemotePresentation = true;
    Manager->CompleteRoll(Id);

    TestFalse(TEXT("Expired presentation is removed"), Manager->IsRollActive(Id));
    TestEqual(TEXT("Expiry does not fabricate results"), Probe->GetCompletedRollCount(), 0);
    Manager->FinishRemoteRoll(Id, {}, {3});
    Manager->FinishRemoteRoll(Id, {}, {3, 7});
    TestEqual(TEXT("Malformed results are ignored"), Probe->GetCompletedRollCount(), 0);
    Manager->FinishRemoteRoll(Id, {}, {3, 6});
    TestEqual(TEXT("Late authoritative faces complete the tracked roll"), Probe->GetCompletedRollCount(), 1);
    TestFalse(TEXT("The late-result slot was consumed"), Manager->ExpiredRemoteRollDiceCounts.Contains(Id));
    Manager->FinishRemoteRoll(Id, {}, {3, 6});
    Manager->FinishRemoteRoll(FGuid::NewGuid(), {}, {3, 6});
    TestEqual(TEXT("Duplicate and unknown results are ignored"), Probe->GetCompletedRollCount(), 1);

    const FGuid OldMatchId = FGuid::NewGuid();
    Manager->AddRoll(1, 1, 0.f, OldMatchId, false, FLinearColor::Red, FLinearColor::Blue).bRemotePresentation = true;
    Manager->CompleteRoll(OldMatchId);
    Manager->ResetMatchRolls();
    Manager->FinishRemoteRoll(OldMatchId, {}, {3, 6});
    TestEqual(TEXT("Match reset invalidates expired roll metadata"), Probe->GetCompletedRollCount(), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldPhysicalDiceTest, "Skald.Dice.AuthoritativePhysicalFaces",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldPhysicalDiceTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World))
    {
        return false;
    }

    World->GetWorldSettings()->NotifyBeginPlay();
    auto* Config = NewObject<UDiceRollConfig>(World);
    Config->ArenaClass = ADiceRollArena::StaticClass();
    Config->PlayerDiceClass = ASkaldDiceD6::StaticClass();
    Config->bAnchorArenaToCamera = false;
    Config->SpawnHeightOffset = 26.f;
    Config->SpawnImpulseRange = FVector2D(15.f, 35.f);
    Config->SpawnPopImpulse = 0.f;
    Config->bDeterministicSeed = true;
    Config->PhysicalThrowTimeout = 8.f;
    const FVector Normals[] = { FVector::UpVector, FVector::ForwardVector, FVector::RightVector,
        FVector::LeftVector, FVector::BackwardVector, FVector::DownVector };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Normals); ++Index)
    {
        FSkaldDiceFaceMapping& Mapping = Config->FaceLookup.AddDefaulted_GetRef();
        Mapping.LocalNormal = Normals[Index];
        Mapping.FaceValue = Index + 1;
    }

    auto* Manager = World->GetGameInstance()->GetSubsystem<USkaldDiceManager>();
    Manager->SetConfig(Config);
    auto* ProbeDie = World->SpawnActor<ASkaldDiceD6>();
    ProbeDie->InitialiseFromConfig(Config);
    ProbeDie->PreparePresentation();
    ProbeDie->SetActorRotation(FRotator(0.f, 0.f, 45.f));
    TestEqual(TEXT("Edge-balanced die has no readable face"), ProbeDie->SampleFaceValue(), INDEX_NONE);
    ProbeDie->Destroy();

    TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
    for (int32 RollIndex = 0; RollIndex < 3; ++RollIndex)
    {
        const FGuid Id = FGuid::NewGuid();
        int32 Submissions = 0;
        TArray<int32> Faces;
        TArray<FTransform> FinalPoses;
        const int32 DicePerSide = RollIndex == 2 ? 3 : 1;
        Manager->StartAuthoritativeRoll(DicePerSide, DicePerSide, RollIndex == 0, FLinearColor::Red,
            FLinearColor::Blue, Id,
            [&](const TArray<FTransform>& Poses, const TArray<int32>& Results)
            {
                if (!Results.IsEmpty())
                {
                    ++Submissions;
                    Faces = Results;
                    FinalPoses = Poses;
                }
            });
        TestTrue(TEXT("Roll spawned physics actors"), Manager->DidRollUsePhysicalDice(Id));
        TArray<AActor*> SceneActors;
        FVector SceneExtent;
        bool bInitiativeScene = false;
        TestTrue(TEXT("Inset can resolve the authoritative dice scene"),
            Manager->GetRollScene(Id, SceneActors, SceneExtent, bInitiativeScene));
        TestEqual(TEXT("Inset captures the arena and both dice"), SceneActors.Num(), DicePerSide * 2 + 1);
        TestEqual(TEXT("Inset distinguishes initiative and attack rolls"), bInitiativeScene, RollIndex == 0);
        TestTrue(TEXT("Inset has valid capture bounds"), SceneExtent.GetMin() > 0.f);
        if (SceneActors.Num() > 1) {
            auto* View = CreateWidget<UFocusedDice>(World, UFocusedDice::StaticClass());
            if (TestNotNull(TEXT("Focused dice widget"), View)) {
                const FTransform Before = SceneActors[1]->GetActorTransform();
                TestTrue(TEXT("Focused dice reads actual configured face mappings"), View->Track(SceneActors, SceneExtent));
                TArray<int32> Confirmed;
                Confirmed.Init(6, SceneActors.Num() - 1);
                View->Confirm(Confirmed);
                TestTrue(TEXT("Confirmed face display cannot rotate physical dice"), SceneActors[1]->GetActorTransform().Equals(Before));
                View->Clear();
            }
        }
        if (SceneActors.Num() > 0) {
            TArray<UBoxComponent*> Boxes;
            SceneActors[0]->GetComponents<UBoxComponent>(Boxes);
            int32 BlockingFaces = 0;
            for (const UBoxComponent* Box : Boxes) {
                if (Box->GetCollisionEnabled() != ECollisionEnabled::NoCollision &&
                    Box->GetCollisionResponseToChannel(ECC_PhysicsBody) == ECR_Block) {
                    ++BlockingFaces;
                    TestFalse(TEXT("Collision face does not fill the playable volume"),
                        Box->Bounds.GetBox().IsInside(SceneActors[0]->GetActorLocation()));
                }
            }
            TestEqual(TEXT("Six enclosed collision faces"), BlockingFaces, 6);
        }

        for (int32 Frame = 0; Frame < 1600 && Manager->IsRollActive(Id); ++Frame)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, 1.f / 60.f);
        }

        TestEqual(TEXT("One authoritative submission"), Submissions, 1);
        TestFalse(TEXT("Completed roll is no longer a live inset scene"),
            Manager->GetRollScene(Id, SceneActors, SceneExtent, bInitiativeScene));
        TestEqual(TEXT("Both dice have a value"), Faces.Num(), DicePerSide * 2);
        TestEqual(TEXT("Both values were physically read"), FinalPoses.Num(), DicePerSide * 2);
        for (int32 Index = 0; Index < Faces.Num() && FinalPoses.IsValidIndex(Index); ++Index)
        {
            const int32 Face = Faces[Index];
            if (TestTrue(TEXT("Face is a D6 value"), Face >= 1 && Face <= 6))
            {
                const FVector Normal = FinalPoses[Index].TransformVectorNoScale(Normals[Face - 1]);
                TestTrue(TEXT("Submitted value faces up in the final transform"),
                    FVector::DotProduct(Normal, FVector::UpVector) >= Config->MinimumFaceUpDot);
            }
        }
        TestFalse(TEXT("Completed GUID cannot start again"),
            Manager->RollDice_D6(1, 1, false, FLinearColor::Red, FLinearColor::Blue, Id).IsValid());
        for (int32 Frame = 0; Frame < 60; ++Frame)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, 1.f / 60.f);
        }
    }
    const FGuid First = Manager->StartAuthoritativeRoll(1, 0, false, FLinearColor::Red,
        FLinearColor::Blue, FGuid::NewGuid(), {});
    const FGuid Second = Manager->StartAuthoritativeRoll(1, 0, false, FLinearColor::Red,
        FLinearColor::Blue, FGuid::NewGuid(), {});
    TArray<AActor*> FirstScene, SecondScene;
    FVector Extent;
    bool bInitiative = false;
    if (TestTrue(TEXT("First simultaneous scene"), Manager->GetRollScene(First, FirstScene, Extent, bInitiative)) &&
        TestTrue(TEXT("Second simultaneous scene"), Manager->GetRollScene(Second, SecondScene, Extent, bInitiative)))
    {
        const FVector FirstLocation = FirstScene[0]->GetActorLocation();
        const FVector SecondLocation = SecondScene[0]->GetActorLocation();
        TestTrue(TEXT("Simultaneous dice arenas are physically isolated"),
            FVector::Dist(FirstLocation, SecondLocation) > Extent.GetMax() * 2.f);
        Manager->ResetMatchRolls();
        const FGuid Third = Manager->StartAuthoritativeRoll(1, 0, false, FLinearColor::Red,
            FLinearColor::Blue, FGuid::NewGuid(), {});
        TArray<AActor*> ThirdScene;
        if (TestTrue(TEXT("Fresh session scene"), Manager->GetRollScene(Third, ThirdScene, Extent, bInitiative)))
        {
            const FVector ThirdLocation = ThirdScene[0]->GetActorLocation();
            TestTrue(TEXT("Arenas awaiting cleanup cannot collide with a new roll"),
                !ThirdLocation.Equals(FirstLocation) && !ThirdLocation.Equals(SecondLocation));
        }
    }
    Manager->ResetMatchRolls();
    return true;
}


// Tick a real authority world with the production asset. Fixed launch seeds
// reproduce initial conditions only. Never prescribe a face or a final pose.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldDiceCadenceTest, "Skald.Dice.PhysicalCadence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkaldDiceCadenceTest::RunTest(const FString&)
{
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("World"), World)) return false;
    World->GetWorldSettings()->NotifyBeginPlay();
    auto* Original = LoadObject<UDiceRollConfig>(nullptr,
        TEXT("/Game/DataTables/Skald_DiceRollConfig.Skald_DiceRollConfig"));
    if (!TestNotNull(TEXT("Production dice configuration"), Original)) return false;
    auto* Config = DuplicateObject<UDiceRollConfig>(Original, World);
    Config->bDeterministicSeed = true;
    auto* Manager = World->GetGameInstance()->GetSubsystem<USkaldDiceManager>();
    TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
    int32 Samples = 4;
    FParse::Value(FCommandLine::Get(), TEXT("SkaldDiceSamples="), Samples);
    Samples = FMath::Clamp(Samples, 1, 256);
    int32 BatchSeed = 0;
    const bool Independent = FParse::Value(FCommandLine::Get(), TEXT("SkaldIndependentSeed="), BatchSeed);
    FRandomStream Launch(BatchSeed);
    TSet<int32> UsedSeeds;
    for (int32 Hz : {60, 30, 24, 20, 15, 10})
    {
        int32 Physical = 0;
        TArray<double> EarlyTickUs;
        for (int32 Index = 0; Index < Samples; ++Index)
        {
            Config->Seed = 32300 + Index;
            if (Independent)
            {
                do { Config->Seed = int32(Launch.GetUnsignedInt() & 0x7fffffff); }
                while (!Config->Seed || UsedSeeds.Contains(Config->Seed));
                UsedSeeds.Add(Config->Seed);
            }
            Manager->SetConfig(Config);
            const int32 Counts[] = {2, 1, 2, 6};
            const int32 N = Counts[Index % 4];
            int32 Submissions = 0;
            TArray<int32> Faces;
            TArray<FTransform> Poses;
            const FGuid Id = FGuid::NewGuid();
            Manager->StartAuthoritativeRoll(N - int32(Index%4 == 0), int32(Index%4 == 0),
                Index%4 == 0, FLinearColor::Red, FLinearColor::Blue, Id,
                [&](const TArray<FTransform>& Final, const TArray<int32>& Values)
                {
                    if (Values.IsEmpty()) return;
                    ++Submissions;
                    Faces = Values;
                    Poses = Final;
                });
            TArray<AActor*> Actors;
            FVector Extent;
            bool Initiative = false;
            if (!Manager->GetRollScene(Id, Actors, Extent, Initiative) || Actors.Num() != N + 1)
            {
                Manager->ResetMatchRolls();
                AddError(TEXT("Missing physical dice"));
                return false;
            }
            for (int32 Frame = 0; Frame < 20 * Hz && Manager->IsRollActive(Id); ++Frame)
            {
                ++GFrameCounter;
                // Compare the first half-second only. Longer failed rolls
                // and recovery launches must not bias the cost comparison.
                const double Start = FPlatformTime::Seconds();
                World->Tick(LEVELTICK_All, 1.f / Hz);
                if (Frame < Hz / 2)
                    EarlyTickUs.Add(1.e6 * (FPlatformTime::Seconds() - Start));
            }
            if (Manager->IsRollActive(Id))
            {
                Manager->ResetMatchRolls();
                AddError(TEXT("Timed out waiting for dice"));
                return false;
            }
            TestEqual(TEXT("One result"), Submissions, 1);
            TestEqual(TEXT("Correct face count"), Faces.Num(), N);
            TestTrue(TEXT("Valid D6 values"), !Faces.ContainsByPredicate([](int32 Face){ return Face < 1 || Face > 6; }));
            if (Poses.Num() == N && Faces.Num() == N)
            {
                ++Physical;
                for (int32 I = 0; I < Faces.Num(); ++I)
                {
                    auto* Die = CastChecked<ASkaldDiceD6>(Actors[I + 1]);
                    TestEqual(TEXT("Authoritative top face"), Die->SampleFaceValue(), Faces[I]);
                }
            }
            UE_LOG(LogTemp, Display, TEXT("[DiceCadence] Id=%s Hz=%d Seed=%d N=%d Poses=%d"),
                *Id.ToString(), Hz, Config->Seed, N, Poses.Num());
            for (int32 Frame = 0; Frame < Hz; ++Frame)
            {
                ++GFrameCounter;
                World->Tick(LEVELTICK_All, 1.f / Hz);
            }
        }
        UE_LOG(LogTemp, Display, TEXT("[DiceCadence] Hz=%d Physical=%d/%d"), Hz, Physical, Samples);
        EarlyTickUs.Sort();
        if (EarlyTickUs.Num())
        {
            UE_LOG(LogTemp, Display, TEXT("[DiceTick] Hz=%d Frames=%d MedianUs=%.2f P95Us=%.2f"),
                Hz, EarlyTickUs.Num(), EarlyTickUs[(EarlyTickUs.Num()-1)/2],
                EarlyTickUs[FMath::CeilToInt(0.95 * EarlyTickUs.Num())-1]);
        }
        TestEqual(TEXT("Controlled throws settle physically"), Physical, Samples);
    }
    return true;
}
#endif
