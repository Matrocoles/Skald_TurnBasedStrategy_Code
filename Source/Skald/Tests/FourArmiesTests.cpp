#include "FourArmies.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FighterDataLibrary.h"
#include "FighterPawn.h"
#include "Misc/AutomationTest.h"
#include "SkaldSaveGame.h"
#include "SkaldSaveGameLibrary.h"
#include "Tests/SkaldAutomationTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkaldFourArmiesTest, "Skald.FourArmies.Catalog",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSkaldFourArmiesTest::RunTest(const FString&)
{
    TSet<FName> Keys;
    TSet<FString> Assets;
    auto* Manager = NewObject<UGridBattleManager>();
    Skald::Tests::FScopedAutomationTestWorld Fixture;
    UWorld* World = Fixture.Get();
    if (!TestNotNull(TEXT("Roster fixture world"), World)) return false;
    for (auto Side : {ESkaldFaction::Human, ESkaldFaction::Orc, ESkaldFaction::Dwarf, ESkaldFaction::Elf})
    {
        const auto Rows = SkaldArmies::Build(Side);
        TestEqual(TEXT("Full faction"), Rows.Num(), 11);
        if (SkaldArmies::Enabled())
        {
            const auto Menu = UFighterDataLibrary::GetFightersForFaction(nullptr, Side);
            const auto Battle = Manager->GetFightersForFaction(Side);
            TestEqual(TEXT("Menu count"), Menu.Num(), Rows.Num());
            TestEqual(TEXT("Battle count"), Battle.Num(), Rows.Num());
            for (int32 I=0; I<Rows.Num(); ++I)
            {
                TestTrue(TEXT("Matching profile"), Menu.IsValidIndex(I) && Battle.IsValidIndex(I) &&
                    Menu[I].Id == Rows[I].Id && Battle[I].Id == Rows[I].Id);
            }
        }
        for (const auto& Row : Rows)
        {
            Keys.Add(Row.Id);
            const FString Path = SkaldArmies::MeshPath(Row.Id);
            Assets.Add(Path);
            TestTrue(TEXT("Printed identity"), !Path.IsEmpty() && Row.Faction == Side &&
                SkaldArmies::Name(Row.Id).ToString() != Row.Id.ToString());
            if (SkaldArmies::Enabled())
            {
                UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
                if (!TestNotNull(*Path, Mesh)) continue;
                if (FParse::Param(FCommandLine::Get(), TEXT("SkaldRequireOptimized")))
                {
                    TestTrue(*FString::Printf(TEXT("Optimized path %s"), *Path), Path.Contains(TEXT("/Optimized/")));
                    TestNotNull(*Row.Portrait.ToString(), Row.Portrait.LoadSynchronous());
                    const FStaticMeshRenderData* Data = Mesh->GetRenderData();
                    const int32 Limits[] = {45000, 18000, 6000};
                    if (!TestTrue(*Path, Data && Data->LODResources.Num() == 3)) continue;
                    for (int32 Index=0; Index<3; ++Index)
                    {
                        const int32 Triangles = Data->LODResources[Index].GetNumTriangles();
                        TestTrue(*FString::Printf(TEXT("%s LOD%d triangles %d"), *Path, Index, Triangles),
                            Triangles > 0 && Triangles <= Limits[Index]);
                    }
                }
                FActorSpawnParameters Spawn;
                Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                auto* Pawn = World->SpawnActor<AFighterPawn>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
                if (!TestNotNull(TEXT("Spawn canonical pawn"), Pawn)) continue;
                Pawn->FighterId = Row.Id;
                Pawn->Stats = Row.Stats;
                Pawn->OnRep_FighterId();
                TestTrue(TEXT("Native display binds canonical mesh"), Pawn->DisplayMesh->GetStaticMesh() == Mesh);
                TestTrue(TEXT("Scale and pivot"), FMath::Abs(Mesh->GetBoundingBox().Min.Z) <= 1 &&
                    Mesh->GetBoundingBox().Max.Z > 30 && Mesh->GetBoundingBox().Max.Z < 550);
                Pawn->Destroy();
            }
        }
    }
    TestEqual(TEXT("Unique ids"), Keys.Num(), 44);
    TestEqual(TEXT("Unique paths"), Assets.Num(), 44);
    TestTrue(TEXT("Unknown faction"), SkaldArmies::Build(ESkaldFaction::Ravpack).IsEmpty());
    auto* OtherMode = NewObject<USkaldSaveGame>();
    OtherMode->bFourArmiesRoster = !SkaldArmies::Enabled();
    FText Error;
    TestFalse(TEXT("Reject incompatible roster save"), USkaldSaveGameLibrary::ValidateMatchSnapshot(*OtherMode, Error));
    TestTrue(TEXT("Explain incompatible roster save"), Error.ToString().Contains(TEXT("roster mode")));
    return true;
}
#endif
