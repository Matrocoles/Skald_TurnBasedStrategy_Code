#include "PrintedAtlas.h"
#include "WorldMap.h"
#include "Territory.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "StaticMeshResources.h"

namespace SkaldPrint {
static UStaticMeshComponent *FindSurface(AWorldMap *Map) {
  if (Map->AtlasSurface)
    return Map->AtlasSurface->FindComponentByClass<UStaticMeshComponent>();
  // Prefer an explicit actor tag. Do not guess among multiple copies.
  UStaticMeshComponent *Found = nullptr;
  for (TActorIterator<AActor> It(Map->GetWorld()); It; ++It) {
    if (!It->ActorHasTag(TEXT("SkaldAtlas"))) continue;
    if (Found) return nullptr;
    Found = It->FindComponentByClass<UStaticMeshComponent>();
  }
  if (Found) return Found;
  for (TActorIterator<AStaticMeshActor> It(Map->GetWorld()); It; ++It) {
    UStaticMeshComponent *Part = It->GetStaticMeshComponent();
    auto *Material = Part ? Part->GetMaterial(0) : nullptr;
    if (!Material || !Part->GetStaticMesh()) continue;
    TArray<UTexture*> Textures;
    Material->GetUsedTextures(Textures, EMaterialQualityLevel::High, true, ERHIFeatureLevel::SM5, true);
    if (!Textures.ContainsByPredicate([](const UTexture *Tex) {
        return Tex && Tex->GetFName() == FName(TEXT("T_Skald_Overworld_8K"));
    })) continue;
    if (Found) return nullptr;
    Found = Part;
  }
  return Found;
}

struct Frame {
  FVector Corner, Right, Down;
  FVector At(UV P) const { return Corner + P.U*Right + P.V*Down; }
};

// Recover the plane's affine UV0 basis, including rotated/flipped mesh UVs.
// Only touch CPU buffers retained for editing or explicitly enabled at cook.
static bool ReadFrame(UStaticMesh *Mesh, Frame &Out) {
#if !WITH_EDITOR
  if (!Mesh->bAllowCPUAccess) return false;
#endif
  const FStaticMeshRenderData *Data = Mesh->GetRenderData();
  if (!Data || !Data->LODResources.Num()) return false;
  const auto& Buffers = Data->LODResources[0].VertexBuffers;
  const auto& Points = Buffers.PositionVertexBuffer;
  const auto& UVs = Buffers.StaticMeshVertexBuffer;
  const uint32 N = FMath::Min(Points.GetNumVertices(), UVs.GetNumVertices());
  if (N < 3 || !UVs.GetNumTexCoords() || N > 4096) return false;
  const FVector P0(Points.VertexPosition(0));
  const FVector2D T0(UVs.GetVertexUV(0,0));
  for (uint32 I=1; I<N; ++I) {
    const FVector2D A = FVector2D(UVs.GetVertexUV(I,0)) - T0;
    if (A.IsNearlyZero()) continue;
    for (uint32 J=I+1; J<N; ++J) {
      const FVector2D B = FVector2D(UVs.GetVertexUV(J,0)) - T0;
      const double Det = A.X*B.Y - B.X*A.Y;
      if (FMath::Abs(Det) < 1.e-6) continue;
      const FVector X = FVector(Points.VertexPosition(I)) - P0;
      const FVector Y = FVector(Points.VertexPosition(J)) - P0;
      Out.Right = (B.Y*X - A.Y*Y)/Det;
      Out.Down = (A.X*Y - B.X*X)/Det;
      Out.Corner = P0 - T0.X*Out.Right - T0.Y*Out.Down;
      for (uint32 K=0; K<N; ++K) {
        const FVector2D Tex(UVs.GetVertexUV(K,0));
        if (!Out.At({Tex.X,Tex.Y}).Equals(FVector(Points.VertexPosition(K)), .05)) return false;
      }
      return true;
    }
    break;
  }
  return false;
}
}

bool AWorldMap::ApplyPrintedAtlas() {
  if (!HasAuthority() || !bAlignPrintedAtlas || Territories.Num() != UE_ARRAY_COUNT(SkaldPrint::Pins)) return false;
  ATerritory *Ordered[UE_ARRAY_COUNT(SkaldPrint::Pins)]{};
  for (ATerritory *Site : Territories) {
    if (!IsValid(Site) || !Site->bAtlasRules) return false;
    const int32 I = SkaldPrint::Index(TCHAR_TO_UTF8(*Site->TerritoryName));
    if (I < 0 || Ordered[I]) {
      UE_LOG(LogTemp, Warning, TEXT("[PrintedAtlas] Unmatched or repeated site %s"), *Site->TerritoryName);
      return false;
    }
    Ordered[I] = Site;
  }
  auto *Surface = SkaldPrint::FindSurface(this);
  UStaticMesh *Mesh = Surface ? Surface->GetStaticMesh() : nullptr;
  if (!Mesh) {
    UE_LOG(LogTemp, Warning, TEXT("[PrintedAtlas] No unique map surface. Tag the map plane actor SkaldAtlas."));
    return false;
  }
  SkaldPrint::Frame Frame;
  const bool Measured = SkaldPrint::ReadFrame(Mesh,Frame);
  if (!Measured) {
    const FBox Box = Mesh->GetBoundingBox();
    Frame.Corner = FVector(Box.Min.X,Box.Min.Y,Box.Max.Z);
    Frame.Right = FVector(Box.GetSize().X,0,0);
    Frame.Down = FVector(0,Box.GetSize().Y,0);
  }
  const FTransform Transform = Surface->GetComponentTransform();
  const FVector U = Transform.TransformVector(Frame.Right);
  const FVector V = Transform.TransformVector(Frame.Down);
  FVector Normal = FVector::CrossProduct(U,V).GetSafeNormal();
  if (Normal.Z < 0.) Normal *= -1.;
  if (Normal.Z < .95 || U.ContainsNaN() || V.ContainsNaN()) return false;
  UE_LOG(LogTemp, Display, TEXT("[PrintedAtlas] %s 42 anchors via %s. Corner=%s U=%s V=%s"),
      *Surface->GetPathName(), Measured ? TEXT("UV0") : TEXT("XY bounds"),
      *Transform.TransformPosition(Frame.Corner).ToString(), *U.ToString(), *V.ToString());
  bool bAllPlaced = true;
  for (int32 I=0; I<Territories.Num(); ++I) {
    auto *Site = Ordered[I];
    const auto P = SkaldPrint::Position(SkaldPrint::Pins[I],AtlasQuarterTurns,bMirrorAtlasU);
    FVector WorldPoint = Transform.TransformPosition(Frame.At(P));
    // Seat each marker on the board using the mesh bottom, not the label or decal.
    if (auto *Root = Cast<UStaticMeshComponent>(Site->GetRootComponent())) {
      const auto Bounds = Root->Bounds;
      WorldPoint += Normal * (Bounds.BoxExtent.Z + Site->GetActorLocation().Z - Bounds.Origin.Z);
    }
    WorldPoint += Normal * AtlasClearance;
    Site->SetReplicateMovement(true);
    Site->SetActorLocation(WorldPoint,false,nullptr,ETeleportType::TeleportPhysics);
    Site->bPrintedAnchor = Site->GetActorLocation().Equals(WorldPoint,.1);
    if (!Site->bPrintedAnchor) {
      bAllPlaced = false;
      UE_LOG(LogTemp, Warning, TEXT("[PrintedAtlas] Could not move %s. Check movable root."), *Site->TerritoryName);
    }
    SpawnedLocations.Add(Site->TerritoryID, Site->GetActorLocation());
    Site->ForceNetUpdate();
  }
  return bAllPlaced;
}
