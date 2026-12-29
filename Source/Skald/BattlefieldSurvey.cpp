#include "BattlefieldSurvey.h"
#include "GridOverlayComponent.h"
#include "FourArmies.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "UObject/Package.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace SkaldField {
FSurvey Analyze(const UGridOverlayComponent* Grid,const TArray<FFighterDefinition>& Army,bool WriteFiles)
{
    FSurvey Out;
    if (!Grid || !SkaldWar::Enabled() || Grid->GetWidth()<2 || Grid->GetLength()<2 ||
        Grid->GetCellSize()<=0.f) return Out;
    const int32 W=Grid->GetWidth(), H=Grid->GetLength(), Count=W*H;
    Out.Width=W;
    auto Cell=[W](int32 I){return FIntPoint(I%W,I/W);};
    TMap<FIntVector,int32> Keys;
    std::vector<std::vector<int>> Links;
    TArray<FString> Members;
    TArray<TArray<uint8>> Reasons;
    for (const auto& Def:Army) {
        if (Out.Profiles.Contains(Def.Id)) continue;
        const auto Base=SkaldPrint::Footprint(TCHAR_TO_UTF8(*Def.Id.ToString()));
        const FIntVector Key(FMath::RoundToInt(Base.X*2.),FMath::RoundToInt(Base.Y*2.),Def.Stats.Movement);
        if (const int32* Existing=Keys.Find(Key)) {
            Out.Profiles.Add(Def.Id,*Existing);
            Members[*Existing]+=TEXT("|")+Def.Id.ToString();
            continue;
        }
        const int32 Group=Members.Add(Def.Id.ToString());
        Keys.Add(Key,Group);
        Out.Profiles.Add(Def.Id,Group);
        auto& Reason=Reasons.AddDefaulted_GetRef();
        Reason.Init(0,Count);
        std::vector<unsigned char> Free(Count);
        TArray<FVector> Centers;
        Centers.SetNumUninitialized(Count);
        const SkaldWar::FPlacement Empty(Grid,Def.Id,nullptr,true);
        for (int32 I=0;I<Count;++I) {
            const auto P=Cell(I);
            if (Grid->HasStaticBlock(P)) Reason[I]=1;
            else if (Grid->IsObscured(P)) Reason[I]=2;
            else if (!Empty.Clear(P,P)) Reason[I]=3;
            else {
                Centers[I]=SkaldWar::CenterOf(Grid,P,Def.Id);
                Free[I]=1;
            }
        }
        const int32 Budget=SkaldWar::Budget(Def.Stats.Movement);
        auto Cross=[&](int A,int B) {
            const auto From=Cell(A), To=Cell(B);
            if (!Grid->CanTraverseVertical(From,To) || !Empty.Clear(From,To,true)) return false;
            const double Inches=FVector::Dist(Centers[A],Centers[B])/101.6;
            const double Cost=SkaldPrint::TravelCost(Inches,Grid->IsDifficultTerrain(From),
                                                    Grid->IsDifficultTerrain(To),false);
            return FMath::Max(1,FMath::RoundToInt(Cost*SkaldWar::Precision))<=Budget;
        };
        if (WriteFiles) Links.emplace_back();
        Out.Groups.push_back(Survey(W,Free,Cross,WriteFiles ? &Links.back() : nullptr));
    }
    Out.Common=Select(Out.Groups);
    FString Directory;
    if (WriteFiles) {
        Directory=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Diagnostics"),
            TEXT("Battlefields"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
        IFileManager::Get().MakeDirectory(*Directory,true);
#if WITH_EDITOR
        // A second, read-only trace distinguishes authored surfaces from
        // height values cached at grid initialization. Never resample the grid.
        if (FParse::Param(FCommandLine::Get(),TEXT("SkaldMarchTerrain")) && Grid->GetOwner()) {
            FString Hits=TEXT("x,y,world_x,world_y,cached_z,trace_z,normal_z,actor,component,mesh,vertical_mask\n");
            const auto Transform=Grid->GetOwner()->GetActorTransform();
            // Keep local trace coordinates separate from the canonical host surface.
            const double Pitch=Grid->GetCellSize();
            FString Authority=TEXT("x,y,world_x,world_y,z,static,scenery,opaque,rough,host_frame\n");
            for (int32 I=0;I<Count;++I) {
                const auto P=Cell(I);
                const auto Pos=Grid->GridToWorld(P);
                Authority.Appendf(TEXT("%d,%d,%.9f,%.9f,%.9f,%d,%d,%d,%d,%d\n"),P.X,P.Y,
                    Pos.X,Pos.Y,Pos.Z,int32(Grid->HasStaticBlock(P)),int32(Grid->IsScenery(P)),
                    int32(Grid->IsObscured(P)),int32(Grid->IsDifficultTerrain(P)),int32(Grid->HasHostSurface()));
            }
            FFileHelper::SaveStringToFile(Authority,*(Directory/TEXT("CanonicalSurface.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            const FVector Ray(0,0,10000);
            UE_LOG(LogTemp,Display,TEXT("[MarchTerrain] Pitch=%.1f Layers=%d Transform=%s"),
                Pitch,Grid->GetHeight(),*Transform.ToString());
            for (int32 I=0;I<Count;++I) {
                const auto P=Cell(I);
                const auto Position=Transform.TransformPositionNoScale(FVector((P.X+.5)*Pitch,(P.Y+.5)*Pitch,0));
                FHitResult Hit;
                const bool Found=Grid->GetWorld()->LineTraceSingleByChannel(Hit,Position+Ray,Position-Ray,ECC_WorldStatic);
                const auto* Mesh=Cast<UStaticMeshComponent>(Hit.GetComponent());
                int32 Vertical=0;
                for (int32 DY=-1;DY<=1;++DY) for (int32 DX=-1;DX<=1;++DX) {
                    const auto Next=P+FIntPoint(DX,DY);
                    if ((DX || DY) && Grid->IsCellInBounds(Next) && Grid->CanTraverseVertical(P,Next))
                        Vertical|=1<<((DY+1)*3+DX+1);
                }
                Hits.Appendf(TEXT("%d,%d,%.2f,%.2f,%.2f,%s,%.3f,%s,%s,%s,%d\n"),P.X,P.Y,Position.X,Position.Y,
                    Grid->GetCellHeight(P),Found ? *FString::Printf(TEXT("%.2f"),Hit.Location.Z) : TEXT(""),
                    Hit.Normal.Z,*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),
                    *GetNameSafe(Mesh ? Mesh->GetStaticMesh() : nullptr),Vertical);
            }
            const FString Path=Directory/TEXT("Surfaces.csv");
            if (!FFileHelper::SaveStringToFile(Hits,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                UE_LOG(LogTemp,Warning,TEXT("[MarchTerrain] Failed writing %s"),*Path);
        }
#endif
    }
    for (int32 Index=0;Index<Members.Num();++Index) {
        const auto& Field=Out.Groups[Index];
        int32 Spanning=0;
        for (const auto& Area:Field.Areas) if (Area.Capacity()>0) ++Spanning;
        const int32 Capacity=Field.Selected<0 ? 0 : Field.Areas[Field.Selected].Capacity();
        UE_LOG(LogTemp,Display,TEXT("[Battlefield] Grid=%s Group=%d Profiles=%s Regions=%d Spanning=%d SharedRegion=%d SmallerHalf=%d"),
            *Grid->GetPathName(),Index,*Members[Index],int32(Field.Areas.size()),Spanning,Field.Selected,Capacity);
        if (!WriteFiles) continue;
        FString CSV=TEXT("x,y,height,rough,block,region,spanning,preferred,links,profiles\n");
        for (int32 I=0;I<Count;++I) {
            const int32 Label=Field.Labels[I];
            const auto P=Cell(I);
            const TCHAR* Kind=Reasons[Index][I]==1 ? TEXT("static") : Reasons[Index][I]==2 ?
                TEXT("obscured") : Reasons[Index][I]==3 ? TEXT("base") : TEXT("clear");
            CSV.Appendf(TEXT("%d,%d,%.2f,%d,%s,%d,%d,%d,%d,%s\n"),P.X,P.Y,Grid->GetCellHeight(P),
                int32(Grid->IsDifficultTerrain(P)),Kind,Label,int32(Label>=0 && Field.Areas[Label].Capacity()>0),
                int32(Field.Preferred(I)),Links[Index][I],*Members[Index]);
        }
        const FString Path=Directory/FString::Printf(TEXT("Group-%d.csv"),Index);
        if (!FFileHelper::SaveStringToFile(CSV,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) {
            UE_LOG(LogTemp,Warning,TEXT("[Battlefield] Cannot write %s"),*Path);
        } else {
            UE_LOG(LogTemp,Display,TEXT("[Battlefield] Saved %s"),*Path);
        }
    }
    if (WriteFiles && Grid->GetOwner()) {
        const FString Package=Grid->GetOwner()->GetOutermost()->GetName();
        const FString Descriptor=FString::Printf(TEXT("%s\n%d %d %d %d\n"),
            *Package,W,H,Out.Profiles.Num(),Members.Num());
        if (FFileHelper::SaveStringToFile(Descriptor,*(Directory/TEXT("Board.txt")),
                FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp,Display,TEXT("[SkaldBoard] %s"),*FPaths::GetCleanFilename(Directory));
    }
    return Out;
}

#if WITH_EDITOR
static FAutoConsoleCommandWithWorld ValidateTerrain(
    TEXT("Skald.ValidateBattlefield"),
    TEXT("Survey all tabletop profiles on the current tactical grid. See Saved/Diagnostics/Battlefields."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) {
        auto* Grid=World && World->IsGameWorld() ? Skald::GridOverlay::FindActiveGridOverlay(World) : nullptr;
        if (!Grid || !Grid->HasInitializedGrid() || !SkaldWar::Enabled()) {
            UE_LOG(LogTemp,Display,TEXT("[Battlefield] Run during a measured grid battle in Play In Editor."));
            return;
        }
        TArray<FFighterDefinition> Rows;
        for (auto Side:{ESkaldFaction::Human,ESkaldFaction::Orc,ESkaldFaction::Dwarf,ESkaldFaction::Elf})
            Rows.Append(SkaldArmies::Build(Side));
        Analyze(Grid,Rows,true);
    }));
#endif
}
