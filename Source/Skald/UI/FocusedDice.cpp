#include "UI/FocusedDice.h"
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
  void Face(FVector2f Center, FVector2f X, FVector2f Y, int32 Value, FColor Enamel, float Light) {
    Tile(Center,X,Y,FColor(179,127,60),FColor(67,39,15),0.f);
    auto Bone = [Light,Enamel](float V) {
      return FColor(uint8(Enamel.R*Light*V),uint8(Enamel.G*Light*V),uint8(Enamel.B*Light*V));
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
  return SNew(SSpacer);
}

void UFocusedDice::Track(const TArray<AActor*> &Actors, FVector Extent) {
  Dice.Reset();
  RevealAge = -1.f;
  Origin = Actors[0]->GetActorLocation();
  Half = Extent.ComponentMax(FVector::OneVector);
  for (int32 I=1; I<Actors.Num(); ++I) {
    auto &D = Dice.AddDefaulted_GetRef();
    D.Body = Actors[I];
    if (auto *Die = Cast<ASkaldDiceD6>(Actors[I])) {
      const auto Tint = Die->GetPresentationTint();
      if (Tint.A > 0.f) {
        // Lift dark faction colours so black pips remain distinct.
        D.Enamel = (FLinearColor(.34f,.30f,.23f) + Tint * .65f).ToFColorSRGB();
        D.Enamel.A = 255;
      }
      int32 Values[6] = {};
      int32 Mask = 0;
      for (int32 F=0; F<6; ++F) {
        Values[F] = Die->FaceAlongAxis(SkaldPips::Axis(F));
        if (Values[F]>=1 && Values[F]<=6) Mask |= 1 << Values[F];
      }
      if (Mask==126) for (int32 F=0; F<6; ++F) D.Faces[F]=Values[F];
    }
  }
  Advance(0.f);
}

void UFocusedDice::Confirm(const TArray<int32> &Values) {
  Dice.SetNum(Values.Num());
  for (int32 I=0; I<Dice.Num(); ++I) {
    auto &D = Dice[I];
    for (int32 F=0; F<6; ++F) {
      if (D.Faces[F]!=Values[I]) continue;
      const FQuat FaceUp = FQuat::FindBetweenNormals(SkaldPips::Axis(F), FVector::UpVector);
      D.Finish = FQuat(FVector::ForwardVector,.12) * FQuat(FVector::RightVector,-.10) * FaceUp;
      break;
    }
  }
  RevealAge = 0.f;
}

void UFocusedDice::Advance(float Seconds) {
  if (RevealAge >= .18f) return;
  if (RevealAge>=0.f) RevealAge += Seconds;
  else for (auto &D : Dice) {
    if (auto *Die = D.Body.Get()) {
      const double Blend = Seconds > 0.f ? 1.0 - FMath::Exp(-38.0 * Seconds) : 1.0;
      const FQuat Body = Die->GetActorQuat();
      if (Seconds <= 0.f || Seconds > .10f) {
        D.DisplayTarget = Body;
      } else {
        // Amplify only the visible tumble. Ease back onto the live face as
        // angular speed drops, before Confirm takes over the final pose.
        const FQuat Delta = (Body * D.PreviousBody.Inverse()).GetNormalized();
        const double Speed = Body.AngularDistance(D.PreviousBody) / Seconds;
        const double Tumble = FMath::SmoothStep(1.0, 5.0, Speed);
        const FQuat Extra = FQuat::Slerp(FQuat::Identity, Delta, .15 * Tumble);
        const FQuat Predicted = (Extra * Delta * D.DisplayTarget).GetNormalized();
        const double Return = 1.0 - FMath::Exp(-18.0 * Seconds * (1.0 - Tumble));
        D.DisplayTarget = FQuat::Slerp(Predicted, Body, Return).GetNormalized();
      }
      D.PreviousBody = Body;
      D.Spin = FQuat::Slerp(D.Spin, D.DisplayTarget, Blend).GetNormalized();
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
  const float Ease=FMath::SmoothStep(0.f,.115f,RevealAge);
  // Wait for alignment before growing. During rotation a projected cube can
  // span sqrt(3) times its edge, plus drift on either side.
  const float Grow=FMath::SmoothStep(.115f,.18f,RevealAge);
  const float R=FMath::Min(W,H)*(.234f+.106f*Grow);
  for (int32 I=0; I<N; ++I) {
    const auto &D=Dice[I];
    const int32 Row=I/Cols, Count=FMath::Min(Cols,N-Row*Cols);
    const FQuat Q=FQuat::Slerp(D.Spin,D.Finish,Ease).GetNormalized();
    const FVector Drift=D.Drift*(1.f-Ease);
    const FVector2f Center(Mid.X+(I%Cols+.5f-.5f*Count)*W+.06f*W*Drift.Y,
                            (Row+.5f)*H+.045f*H*Drift.X-.025f*H*Drift.Z);
    SkaldPips::FMesh Mesh(Geometry);
    Mesh.Disc(Center+FVector2f(0,.28f*R),{R*1.36f,0},{0,R*1.15f},
              FColor(0,0,0,205),FColor(0,0,0,0),32);
    auto Project = [R](FVector V) { return FVector2f(float(V.Y)*R,-float(V.X)*R); };
    for (int32 F=0; F<6; ++F) {
      const FVector Normal=Q.RotateVector(SkaldPips::Axis(F));
      if (Normal.Z<=.0001) continue;
      const FVector2f X=Project(Q.RotateVector(SkaldPips::Axis((F/2+1)%3*2)));
      const FVector2f Y=Project(Q.RotateVector(SkaldPips::Axis((F/2+2)%3*2)));
      Mesh.Face(Center+Project(Normal),X,Y,D.Faces[F],D.Enamel,
          FMath::Clamp(float(.47+.53*Normal.Z-.12*Normal.Y),.33f,1.f));
    }
    Draw(Mesh);
  }
  return Layer;
}
