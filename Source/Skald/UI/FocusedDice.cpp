#include "UI/FocusedDice.h"
#include "PresentationRules.h"
#include "SkaldDiceD6.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SSpacer.h"

namespace SkaldPips {
static FVector Axis(int32 Face) {
  FVector V = FVector::ZeroVector;
  V[Face / 2] = Face % 2 ? -1.0 : 1.0;
  return V;
}

// Batch the bevels, faces and recessed pips into one Slate draw per die.
struct FMesh {
  const FGeometry &Geo;
  TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;
  explicit FMesh(const FGeometry &In) : Geo(In) {}
  void Point(FVector2f P, FColor Color) {
    Vertices.Add(FSlateVertex::Make(Geo.GetAccumulatedRenderTransform(), P,
        FVector2f(.5f,.5f), Color, FColor::Transparent, ESlateVertexRounding::Disabled));
  }
  void Fan(int32 First, int32 Count) {
    for (int32 K=0; K<Count; ++K) {
      Indices.Add(First);
      Indices.Add(First + 1 + K);
      Indices.Add(First + 1 + (K+1)%Count);
    }
  }
  void Disc(FVector2f Center, FVector2f X, FVector2f Y, FColor Inner, FColor Edge, int32 N=16) {
    const int32 Base = Vertices.Num();
    Point(Center,Inner);
    for (int32 I=0; I<N; ++I) {
      const float A = 2.f*PI*I/N;
      Point(Center + X*FMath::Cos(A) + Y*FMath::Sin(A),Edge);
    }
    Fan(Base,N);
  }
  void Tile(FVector2f Center, FVector2f X, FVector2f Y, FColor Fill, FColor Rim, float Cut) {
    const int32 Base = Vertices.Num();
    Point(Center,Fill);
    const float K = 1.f-Cut;
    for (const auto &P : {X*K+Y,X+Y*K,X-Y*K,X*K-Y,-X*K-Y,-X-Y*K,-X+Y*K,-X*K+Y})
      Point(Center+P,Rim);
    Fan(Base,8);
  }
  void Face(FVector2f Center, FVector2f X, FVector2f Y, int32 Value, float Light, FColor Tint) {
    Tile(Center,X,Y,Tint,FColor(67,39,15),0.f);
    auto Bone = [Light,Tint](float V) {
      // Retain the ownership color on the readable face itself, with enough
      // ivory mixed in to keep dark pips legible in every faction color.
      return FColor(uint8(FMath::Lerp(255.f, float(Tint.R), .40f)*Light*V),
                    uint8(FMath::Lerp(238.f, float(Tint.G), .40f)*Light*V),
                    uint8(FMath::Lerp(195.f, float(Tint.B), .40f)*Light*V));
    };
    Tile(Center,X*.95f,Y*.95f,Bone(1.f),Bone(.75f),.14f);
    Tile(Center,X*.87f,Y*.87f,Bone(1.f),Bone(.92f),.10f);
    auto Pip = [&](float U,float V) {
      const FVector2f P = Center + X*U + Y*V;
      const float Radius = Value == 1 ? .225f : .135f;
      Disc(P,X*(Radius+.028f),Y*(Radius+.028f),Bone(.4f),Bone(.98f));
      Disc(P,X*Radius,Y*Radius,Value==1 ? FColor(179,36,16) : FColor(37,25,17),FColor(11,7,5));
    };
    if (Value%2) Pip(0,0);
    if (Value>=2) { Pip(-.5f,-.5f); Pip(.5f,.5f); }
    if (Value>=4) { Pip(.5f,-.5f); Pip(-.5f,.5f); }
    if (Value==6) { Pip(-.5f,0); Pip(.5f,0); }
  }
};
}

TSharedRef<SWidget> UFocusedDice::RebuildWidget() {
  ForceVolatile(true);
  return SNew(SSpacer);
}

bool UFocusedDice::Track(const TArray<AActor*> &Actors, FVector Extent) {
  Clear();
  if (Actors.Num() < 2 || !IsValid(Actors[0])) return false;
  Origin = Actors[0]->GetActorLocation();
  Half = Extent.ComponentMax(FVector::OneVector);
  for (int32 I = 1; I < Actors.Num(); ++I) {
    const auto *Die = Cast<ASkaldDiceD6>(Actors[I]);
    if (!IsValid(Die)) { Clear(); return false; }
    auto &D = Dice.AddDefaulted_GetRef();
    D.Body = Actors[I];
    D.Tint = Die->GetPresentationTint().ToFColorSRGB();
    int32 Mask = 0;
    for (int32 F = 0; F < 6; ++F) {
      D.Faces[F] = Die->FaceAlongAxis(SkaldPips::Axis(F));
      if (D.Faces[F] >= 1 && D.Faces[F] <= 6) Mask |= 1 << D.Faces[F];
    }
    if (Mask != 126) { Clear(); return false; }
  }
  Advance(0.f);
  return true;
}

void UFocusedDice::Confirm(const TArray<int32> &Values) {
  Dice.SetNum(Values.Num());
  for (int32 I = 0; I < Dice.Num(); ++I) {
    Dice[I].ConfirmedValue = Values[I];
    Dice[I].Body.Reset();
  }
  bShowingResults = true;
  InvalidateLayoutAndVolatility();
}

void UFocusedDice::Clear() {
  CampaignSides=6;
  Dice.Reset();
  bShowingResults = false;
  InvalidateLayoutAndVolatility();
}

void UFocusedDice::PreviewCampaign(int32 Sides,int32 Value,float Elapsed) {
  Dice.SetNum(1);
  auto& Die=Dice[0];
  CampaignSides=Sides;
  Die.Tint=FColor(255,228,170);
  Die.ConfirmedValue=Value;
  for (int32 I=0;I<6;++I) Die.Faces[I]=I+1;
  const float Progress=FMath::Clamp(Elapsed/.48f,0.f,1.f);
  bShowingResults=Progress>=1.f;
  const float Angle=720.f*(1.f-Progress)*(1.f-Progress);
  Die.Spin=FRotator(Angle*.5f,Angle,Angle*.75f).Quaternion();
  InvalidateLayoutAndVolatility();
}

void UFocusedDice::Advance(float Seconds) {
  if (bShowingResults) return;
  for (auto &D : Dice) {
    if (auto *Die = D.Body.Get()) {
      const double Blend = Seconds > 0.f ? 1.0 - FMath::Exp(-38.0 * Seconds) : 1.0;
      D.Spin = FQuat::Slerp(D.Spin, Die->GetActorQuat(), Blend).GetNormalized();
      const FVector TargetDrift = ((Die->GetActorLocation()-Origin)/Half).BoundToCube(1.0);
      D.Drift += (TargetDrift - D.Drift) * Blend;
    }
  }
  InvalidateLayoutAndVolatility();
}

int32 UFocusedDice::NativePaint(const FPaintArgs &Args, const FGeometry &Geometry,
    const FSlateRect &Clip, FSlateWindowElementList &List, int32 Layer,
    const FWidgetStyle &Style, bool bParentEnabled) const {
  Layer = Super::NativePaint(Args,Geometry,Clip,List,Layer,Style,bParentEnabled);
  if (Dice.IsEmpty()) return Layer;
  const auto Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(
      *FCoreStyle::Get().GetBrush("WhiteBrush"));
  const FVector2D Local = Geometry.GetLocalSize();
  const FVector2f Size(float(Local.X),float(Local.Y));
  const FVector2f Mid = Size*.5f;
  auto Draw = [&](const SkaldPips::FMesh &M) {
    FSlateDrawElement::MakeCustomVerts(List,++Layer,Handle,M.Vertices,M.Indices,
        nullptr,0,0,ESlateDrawEffect::None);
  };
  SkaldPips::FMesh Felt(Geometry);
  Felt.Tile(Mid,{Mid.X,0},{0,Mid.Y},FColor(32,67,62),FColor(7,19,21),.055f);
  Draw(Felt);
  const int32 N = Dice.Num();
  const int32 Cols = N<=3 ? N : FMath::Min(N,FMath::CeilToInt(FMath::Sqrt(N*1.45f)));
  const int32 Rows = FMath::DivideAndRoundUp(N,Cols);
  const float W=Size.X/Cols, H=Size.Y/Rows;
  const float R=FMath::Min(W,H)*(bShowingResults ? .34f : .234f);
  for (int32 I=0; I<N; ++I) {
    const auto &D=Dice[I];
    const int32 Row=I/Cols, Count=FMath::Min(Cols,N-Row*Cols);
    const FQuat Q=D.Spin;
    const FVector Drift=bShowingResults ? FVector::ZeroVector : D.Drift;
    const FVector2f Center(Mid.X+(I%Cols+.5f-.5f*Count)*W+.06f*W*Drift.Y,
                            (Row+.5f)*H+.045f*H*Drift.X-.025f*H*Drift.Z);
    SkaldPips::FMesh Mesh(Geometry);
    Mesh.Disc(Center+FVector2f(0,.28f*R),{R*1.36f,0},{0,R*1.15f},
              FColor(0,0,0,205),FColor(0,0,0,0),32);
    if (CampaignSides!=6) {
      // Numbered campaign dice use a faceted silhouette on the same felt.
      const int32 Sides=CampaignSides==4 ? 3 : CampaignSides;
      const float Angle=float(Q.Rotator().Yaw)*PI/180.f;
      for (int32 K=0;K<Sides;++K) {
        auto Corner=[&](int32 J) {
          const float A=Angle+2.f*PI*J/Sides-PI*.5f;
          return Center+FVector2f(FMath::Cos(A),FMath::Sin(A))*R*1.33f;
        };
        const int32 Base=Mesh.Vertices.Num();
        Mesh.Point(Center,FColor(255,224,147));
        Mesh.Point(Corner(K),FColor(118,61,26));
        Mesh.Point(Corner(K+1),FColor(253,189,90));
        Mesh.Indices.Add(Base); Mesh.Indices.Add(Base+1); Mesh.Indices.Add(Base+2);
      }
      Mesh.Disc(Center,{R*.61f,0},{0,R*.61f},FColor(45,24,14),FColor(89,47,21));
      Draw(Mesh);
      continue;
    }
    if (SkaldPresentation::Embers(bShowingResults,CampaignSides,D.ConfirmedValue)) {
      const float T=float(FMath::Fmod(FPlatformTime::Seconds(),8.0));
      Mesh.Disc(Center,{R*1.48f,0},{0,R*1.47f},FColor(255,147,15,238),FColor(255,42,0,0));
      for (int32 J=0;J<17;++J) {
        const float A=J*2.f*PI/17.f;
        const float P=FMath::Frac(T*1.5f+J*.618f);
        const FVector2f Spark=Center+FVector2f(FMath::Cos(A),FMath::Sin(A))*(R*1.07f)
            -FVector2f(0,P*R*.35f);
        Mesh.Disc(Spark,{R*.17f,0},{0,R*(.29f-.12f*P)},
            FColor(255,195,44,uint8(254*(1.f-P))),FColor(255,48,0,0),9);
      }
    }
    if (bShowingResults) {
      if (D.ConfirmedValue >= 1 && D.ConfirmedValue <= 6)
        Mesh.Face(Center, {R,0}, {0,R}, D.ConfirmedValue, 1.f, D.Tint);
      Draw(Mesh);
      continue;
    }
    auto Project = [R](FVector V) { return FVector2f(float(V.Y)*R,-float(V.X)*R); };
    for (int32 F=0; F<6; ++F) {
      const FVector Normal=Q.RotateVector(SkaldPips::Axis(F));
      if (Normal.Z<=.0001) continue;
      const FVector2f X=Project(Q.RotateVector(SkaldPips::Axis((F/2+1)%3*2)));
      const FVector2f Y=Project(Q.RotateVector(SkaldPips::Axis((F/2+2)%3*2)));
      Mesh.Face(Center+Project(Normal),X,Y,D.Faces[F],
          FMath::Clamp(float(.47+.53*Normal.Z-.12*Normal.Y),.33f,1.f), D.Tint);
    }
    Draw(Mesh);
  }
  return Layer;
}
