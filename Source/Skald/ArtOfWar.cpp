#include "ArtOfWar.h"
#include "BattlefieldFoundation.h"
#include "HAL/IConsoleManager.h"
#include "LivingRoute.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "TrialRoute.h"
#include "TacticalArtifacts.h"
#include "FighterPawn.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "FourArmies.h"
#include "GridOverlayComponent.h"
#include "Misc/CommandLine.h"
#include "PlaytestPolicy.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

namespace SkaldWar
{
// U02.8.1 trial import scale of 4 cm per printed mm. One Unreal unit is one cm.
constexpr double UnitsPerMM=4.0;
bool Enabled()
{
    static const bool Active=SkaldArmies::Enabled() &&
        (SkaldPlaytest::FullTabletop() || FParse::Param(FCommandLine::Get(), TEXT("SkaldArtOfWar")));
    return Active;
}

static const SkaldPrint::Card* CardFor(FName Id)
{
    static const TMap<FName,const SkaldPrint::Card*> Cards=[]{
        TMap<FName,const SkaldPrint::Card*> Map;
        for (const auto& Row: SkaldPrint::Cards) Map.Add(FName(UTF8_TO_TCHAR(Row.Id)),&Row);
        return Map;
    }();
    return Cards.FindRef(Id);
}

struct FBoardAxes
{
    FVector Origin,X,Y;
    double DX,DY;
    explicit FBoardAxes(const UGridOverlayComponent* Board)
    {
        Origin=Board->GridToWorld({0,0});
        X=Board->GridToWorld({1,0})-Origin;
        Y=Board->GridToWorld({0,1})-Origin;
        X.Z=Y.Z=0;
        DX=X.Size(); DY=Y.Size();
        X.Normalize(); Y.Normalize();
    }
    FVector Local(FVector Delta) const
    {
        return FVector(Delta|X,Delta|Y,Delta.Z)/UnitsPerMM;
    }
};
static SkaldPrint::Base Shape(FName Id)
{
    const auto* Card=CardFor(Id);
    return Card ? SkaldPrint::Footprint(Card->Id) : SkaldPrint::Base{16,16};
}
FVector CenterOf(const UGridOverlayComponent* Board,FIntPoint Cell,FName Id)
{
    FVector P=Board->GridToWorld(Cell);
    if (!Enabled() || Id.IsNone()) return P;
    const FBoardAxes Axes(Board);
    const auto Base=Shape(Id);
    P+=Axes.X*(SkaldPrint::Center(Cell.X,Axes.DX,Base.X*UnitsPerMM,Board->GetWidth()*Axes.DX)-(Cell.X+.5)*Axes.DX);
    P+=Axes.Y*(SkaldPrint::Center(Cell.Y,Axes.DY,Base.Y*UnitsPerMM,Board->GetLength()*Axes.DY)-(Cell.Y+.5)*Axes.DY);
    return P;
}

FPlacement::FPlacement(const UGridOverlayComponent* Board,FName Id,const AFighterPawn* Moving,bool StaticOnly)
    : Grid(Board),Profile(Id)
{
    if (StaticOnly || !Enabled() || !Board || !Board->GetWorld()) return;
    for (TActorIterator<AFighterPawn> It(Board->GetWorld()); It; ++It)
    {
        if (*It==Moving || !It->IsAlive() || It->IsActorBeingDestroyed() || It->GetGrid()!=Board) continue;
        const auto Cell=It->GetCurrentCell();
        if (!Board->IsCellInBounds(Cell)) continue;
        const bool Ally=Moving && Moving->bIsAttacker==It->bIsAttacker;
        Bodies.Add(FBody{CenterOf(Board,Cell,It->GetFighterId()),Shape(It->GetFighterId()),Ally,Cell});
    }
}
// Same calibrated board axes and printed radii as the placement test.
void LandingOutline(const UGridOverlayComponent* Grid,FIntPoint Cell,FName Id,TArray<FVector>& Out)
{
    const FBoardAxes Axes(Grid);
    const auto Base=Shape(Id);
    const FVector Center=CenterOf(Grid,Cell,Id)+FVector(0,0,6);
    constexpr int32 Samples=24;
    Out.Reset(Samples+1);
    for (int32 I=0;I<Samples;++I) {
        const double Angle=2.*PI*I/Samples;
        Out.Add(Center+Axes.X*(UnitsPerMM*Base.X*FMath::Cos(Angle))
                      +Axes.Y*(UnitsPerMM*Base.Y*FMath::Sin(Angle)));
    }
    Out.Add(Center+Axes.X*(UnitsPerMM*Base.X));
}

bool AtEdge(const UGridOverlayComponent* Board,FName Id,FIntPoint Cell)
{
    if (!Board || !Board->IsCellInBounds(Cell)) return false;
    const FBoardAxes Axes(Board);
    const FVector P=Axes.Local(CenterOf(Board,Cell,Id)-Axes.Origin)*UnitsPerMM;
    const auto Base=Shape(Id);
    const double X=FMath::Min(P.X+.5*Axes.DX,(Board->GetWidth()-.5)*Axes.DX-P.X);
    const double Y=FMath::Min(P.Y+.5*Axes.DY,(Board->GetLength()-.5)*Axes.DY-P.Y);
    return FMath::Abs(X-Base.X*UnitsPerMM)<.01 || FMath::Abs(Y-Base.Y*UnitsPerMM)<.01;
}
void FPlacement::Reserve(FName Id,FIntPoint Cell)
{
    Bodies.Add(FBody{CenterOf(Grid,Cell,Id),Shape(Id),false,Cell});
}
bool FPlacement::Friendly(FIntPoint Cell) const
{
    return Bodies.ContainsByPredicate([Cell](const FBody& B){return B.Ally && B.Cell==Cell;});
}
bool FPlacement::Clear(FIntPoint From,FIntPoint To,bool Transit,FString* Blocker) const
{
    if (!Enabled()) return true;
    if (!Grid || !Grid->IsCellInBounds(From) || !Grid->IsCellInBounds(To)) return false;
    const FBoardAxes Axes(Grid);
    const auto Base=Shape(Profile);
    if (Axes.DX*Grid->GetWidth()<2*Base.X*UnitsPerMM || Axes.DY*Grid->GetLength()<2*Base.Y*UnitsPerMM) return false;
    const FVector Start=CenterOf(Grid,From,Profile);
    const FVector End=From==To ? Start : CenterOf(Grid,To,Profile);
    const FVector V=Axes.Local(End-Start);
    // Check the full printed base between anchors, including diagonal
    // moves past rock corners. Allies remain passable during transit.
    const FIntPoint A=Grid->WorldToGrid(Start);
    const FIntPoint B=From==To ? A : Grid->WorldToGrid(End);
    const int32 RX=FMath::CeilToInt(Base.X*UnitsPerMM/Axes.DX);
    const int32 RY=FMath::CeilToInt(Base.Y*UnitsPerMM/Axes.DY);
    for (int32 X=FMath::Min(A.X,B.X)-RX;X<=FMath::Max(A.X,B.X)+RX;++X)
    for (int32 Y=FMath::Min(A.Y,B.Y)-RY;Y<=FMath::Max(A.Y,B.Y)+RY;++Y)
    {
        const FIntPoint Cell(X,Y);
        if (!Grid->IsCellInBounds(Cell) || (!Grid->IsObscured(Cell) && !Grid->HasStaticBlock(Cell))) continue;
        const FVector P=Axes.Local(Start-Grid->GridToWorld(Cell));
        if (SkaldRoute::Clips(P.X/Base.X,P.Y/Base.Y,V.X/Base.X,V.Y/Base.Y,
            Axes.DX*.5/(Base.X*UnitsPerMM),Axes.DY*.5/(Base.Y*UnitsPerMM))) {
            if (Blocker) *Blocker=FString::Printf(TEXT("surface_%d_%d"),X,Y);
            return false;
        }
    }
    for (const auto& Other:Bodies)
    {
        if (Transit && Other.Ally) continue;
        const FVector P=Axes.Local(Start-Other.Center);
        if (SkaldPrint::Sweeps(Base,Other.Base,{P.X,P.Y},{V.X,V.Y}))
        {
            // Permit escape from pre-existing overlaps in old fixtures.
            if (Transit && From!=To && P.X*V.X+P.Y*V.Y>=0 &&
                !SkaldPrint::Sweeps(Base,Other.Base,{P.X+V.X,P.Y+V.Y},{0,0})) continue;
            if (Blocker) *Blocker=FString::Printf(TEXT("body_%d_%d"),Other.Cell.X,Other.Cell.Y);
            return false;
        }
    }
    return true;
}

static double Separation(const UGridOverlayComponent* Grid, FIntPoint A, FIntPoint B,
                         const SkaldPrint::Card& First, const SkaldPrint::Card& Second)
{
    // Use sampled grid elevations, never animated actor offsets or local render LODs.
    const FVector Delta=FBoardAxes(Grid).Local(CenterOf(Grid,B,FName(UTF8_TO_TCHAR(Second.Id)))-CenterOf(Grid,A,FName(UTF8_TO_TCHAR(First.Id))));
    return SkaldPrint::Gap(SkaldPrint::Footprint(First.Id),SkaldPrint::Footprint(Second.Id),
                          Delta.X,Delta.Y,Delta.Z);
}

double RuneGap(const AFighterPawn* Source,const AFighterPawn* Target,FIntPoint Anchor)
{
    const auto* A=CardFor(Source->GetFighterId());
    const auto* B=CardFor(Target->GetFighterId());
    auto* Board=Source->GetGrid();
    if (!Board || !A || !B || Target->GetGrid()!=Board) return -1.;
    return Separation(Board,Anchor,Target->GetCurrentCell(),*A,*B);
}

bool InContact(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor)
{
    if (!IsValid(Source) || !IsValid(Target)) return false;
    const auto* Grid=Source->GetGrid();
    const auto* A=CardFor(Source->GetFighterId());
    const auto* B=CardFor(Target->GetFighterId());
    const auto Cell=Target->GetCurrentCell();
    return Grid && A && B && Grid->IsCellInBounds(Anchor) && Grid->IsCellInBounds(Cell)
        && SkaldPrint::Contact(Separation(Grid,Anchor,Cell,*A,*B),true)
        && Grid->HasLineOfSight(Anchor,Cell) && Grid->HasLineOfSight(Cell,Anchor);
}

// Model height comes from the imported asset, independent of animation and camera.
static double HeightOf(const AFighterPawn* Pawn)
{
    const UStaticMeshComponent* Mesh=Pawn->DisplayMesh;
    if (Mesh && Mesh->GetStaticMesh())
    {
        const double Height=Mesh->GetStaticMesh()->GetBounds().BoxExtent.Z*2.*FMath::Abs(Mesh->GetComponentTransform().GetScale3D().Z);
        if (Height>0.) return Height;
    }
    return 32.*UnitsPerMM;
}
static bool TerrainLane(const UGridOverlayComponent* Board,FVector A,FVector B,FIntPoint From,FIntPoint To)
{
    const int32 Steps=FMath::Max(2,4*FMath::Max(FMath::Abs(To.X-From.X),FMath::Abs(To.Y-From.Y)));
    for (int32 I=1;I<Steps;++I)
    {
        const FVector P=A+(B-A)*(double(I)/Steps);
        const FIntPoint Cell=Board->WorldToGrid(P);
        if (Cell==From || Cell==To) continue;
        if (!Board->IsCellInBounds(Cell) || Board->IsObscured(Cell) || Board->GetCellHeight(Cell)>P.Z+1.) return false;
    }
    return true;
}
struct FScreenBody
{
    AFighterPawn* Pawn;
    FVector Position;
    double Height;
    SkaldPrint::Base Base;
    bool Risk;
};
static bool Intersects(const FBoardAxes& Axes,const FScreenBody& Body,FVector A,FVector B)
{
    FVector P=Axes.Local(A-Body.Position),V=Axes.Local(B-A);
    double Low=0.,High=1.;
    if (FMath::Abs(V.Z)<1.e-8)
    {
        if (P.Z<0 || P.Z>Body.Height/UnitsPerMM) return false;
    }
    else
    {
        const double T=-P.Z/V.Z,U=(Body.Height/UnitsPerMM-P.Z)/V.Z;
        Low=FMath::Max(0.,FMath::Min(T,U));
        High=FMath::Min(1.,FMath::Max(T,U));
        if (Low>High) return false;
    }
    P+=V*Low; V*=High-Low;
    return SkaldPrint::Sweeps(Body.Base,{0,0},{P.X,P.Y},{V.X,V.Y});
}
static void Survey(FOrder& Order,const AFighterPawn* Source,const AFighterPawn* Target,
                   FIntPoint Anchor,const SkaldPrint::Card& Card,bool Engaged,bool Redirect=false)
{
    const auto* Board=Source->GetGrid();
    const auto Cell=Target->GetCurrentCell();
    const FBoardAxes Axes(Board);
    const FVector A=CenterOf(Board,Anchor,Source->GetFighterId());
    const FVector B=CenterOf(Board,Cell,Target->GetFighterId());
    const FVector Direction=(B-A).GetSafeNormal2D();
    const FVector Across(-Direction.Y,Direction.X,0);
    const double H=HeightOf(Target);
    const auto First=Shape(Source->GetFighterId()),Last=Shape(Target->GetFighterId());
    auto radius=[&](SkaldPrint::Base Base,FVector Axis) {
        return UnitsPerMM/std::max(1.e-8,std::hypot((Axis|Axes.X)/Base.X,(Axis|Axes.Y)/Base.Y));
    };
    const double Width=radius(Last,Across);
    const FVector Eye=A+FVector(0,0,HeightOf(Source)*.8);
    const FVector Start=A+Direction*radius(First,Direction);
    const FVector End=B-Direction*radius(Last,Direction);
    const double MeleeReach=Card.Sidearm.Dice ? Card.Sidearm.Reach : Card.Primary.Reach;
    const bool Elevated=FMath::Abs(A.Z-B.Z)>1.;
    const double Close=SkaldPrint::Gap(First,Last,((B-A)|Axes.X)/UnitsPerMM,((B-A)|Axes.Y)/UnitsPerMM,
        (FMath::Clamp(A.Z,B.Z,B.Z+H)-A.Z)/UnitsPerMM);
    const bool TryMelee=!Redirect && Elevated && (!Card.Primary.Near || Engaged || Close<=MeleeReach+SkaldPrint::Epsilon);
    if (!Redirect && !TryMelee && !Order.Legal()) return;
    if (TryMelee && Close>MeleeReach+SkaldPrint::Epsilon && !Card.Primary.Near)
    {
        Order.Inches=Close;
        return;
    }
    TArray<FScreenBody> Bodies;
    for (TActorIterator<AFighterPawn> It(Board->GetWorld());It;++It)
    {
        if (*It==Source || *It==Target || !It->IsAlive() || It->IsActorBeingDestroyed() || It->GetGrid()!=Board) continue;
        const auto Other=It->GetCurrentCell();
        if (!Board->IsCellInBounds(Other)) continue;
        const FVector P=CenterOf(Board,Other,It->GetFighterId());
        const bool Ally=It->bIsAttacker==Source->bIsAttacker;
        Bodies.Add(FScreenBody{*It,P,HeightOf(*It),Shape(It->GetFighterId()),Ally && !Redirect &&
            !TryMelee && !Order.Melee() && InContact(*It,Target,Other)});
    }
    if (TryMelee)
    {
        double Best=1.e10;
        for (int32 I=0;I<=10;++I)
        {
            const double Z=I==10 ? FMath::Clamp(A.Z,B.Z,B.Z+H) : B.Z+H*I/9.;
            const FVector Point(End.X,End.Y,Z);
            if (!TerrainLane(Board,Start,Point,Anchor,Cell)) continue;
            if (Bodies.ContainsByPredicate([&](const FScreenBody& Body){return Intersects(Axes,Body,Start,Point);})) continue;
            Best=FMath::Min(Best,SkaldPrint::Gap(First,Last,((B-A)|Axes.X)/UnitsPerMM,((B-A)|Axes.Y)/UnitsPerMM,(Z-A.Z)/UnitsPerMM));
        }
        if (Best>MeleeReach && Card.Primary.Near && !Engaged && Order.Legal() && !Order.Melee())
        {
            for (auto& Body:Bodies)
                Body.Risk=Body.Pawn->bIsAttacker==Source->bIsAttacker && InContact(Body.Pawn,Target,Body.Pawn->GetCurrentCell());
        }
        else
        {
            Order.Inches=Best>=1.e10 ? Close : Best;
            Order.Weapon=SkaldPrint::Choose(Card,Order.Inches,Engaged,Best<1.e10,Source->FateRange());
            if (!Order.Legal() || !Order.Melee()) { Order.Weapon.Reason=SkaldPrint::Status::Blocked; return; }
        }
    }
    int32 Visible=0;
    for (int32 Row=0;Row<4;++Row)
    for (int32 Col=0;Col<4;++Col)
    {
        const FVector Aim=B+Across*((Col-1.5)*Width*.5)+FVector(0,0,(Row+.5)*H*.25);
        if (!TerrainLane(Board,Eye,Aim,Anchor,Cell)) continue;
        if (Bodies.ContainsByPredicate([&](const FScreenBody& Body){
            return !Body.Risk && Intersects(Axes,Body,Eye,Aim);
        })) continue;
        ++Visible;
        for (const auto& Body:Bodies)
            if (Body.Risk && Intersects(Axes,Body,Eye,Aim)) Order.Blockers.AddUnique(Body.Pawn);
    }
    Order.Blockers.Sort([](const AFighterPawn& L,const AFighterPawn& R){
        const auto X=L.GetCurrentCell(),Y=R.GetCurrentCell();
        return X.X==Y.X ? X.Y<Y.Y : X.X<Y.X;
    });
    const auto Sight=SkaldPrint::Visibility(Visible,16);
    Order.Cover=Sight==SkaldPrint::Sight::Cover;
    if (Sight==SkaldPrint::Sight::Hidden) Order.Weapon.Reason=SkaldPrint::Status::Blocked;
}

SkaldLion::Attack Modifiers(const AFighterPawn* Source,const AFighterPawn* Target,bool Melee,FIntPoint Anchor)
{
    if (!SkaldChampions::Enabled()) return {};
    const auto* A=CardFor(Source->GetFighterId());
    const auto* B=CardFor(Target->GetFighterId());
    auto* Board=Source->GetGrid();
    if (!A || !B || !Board || Target->GetGrid()!=Board) return {};
    const bool Spell=!Melee && SkaldChampions::Mage(TCHAR_TO_UTF8(*Source->GetFighterId().ToString()));
    bool Support=false;
    if (!Spell && Target->LionId()==1)
    {
        for (TActorIterator<AFighterPawn> It(Board->GetWorld());It;++It)
        {
            if (*It==Target || It->bIsAttacker!=Target->bIsAttacker || !It->IsAlive() ||
                It->IsActorBeingDestroyed() || It->GetGrid()!=Board || It->GetFighterId()!=FName(TEXT("KIN-01"))) continue;
            if (InContact(Target,*It,Target->GetCurrentCell())) { Support=true; break; }
        }
    }
    auto Effects=SkaldLion::Evaluate(Source->LionId(),Target->LionId(),Source->LionFlags,Target->LionFlags,
        Melee,Spell,Source->bIsAttacker!=Target->bIsAttacker,Support,Separation(Board,Anchor,Target->GetCurrentCell(),*A,*B));
    if (Source->bIsAttacker!=Target->bIsAttacker) {
        const int32 Bonus=SkaldOrders::Commit(Source->LionFlags,Melee);
        if (Bonus & SkaldOrders::ExtraDie) ++Effects.Dice;
        if (Bonus & SkaldOrders::Courage) ++Effects.Power;
    }
    Effects.Armour+=SkaldRune::Defence(Target->LionFlags,Source->bIsAttacker!=Target->bIsAttacker)
        -int(bool(Target->LionFlags&SkaldRune::Tusk));
    if (Melee && (Target->LionFlags&SkaldWood::Guard)) ++Effects.Armour;
    if (Melee && Source->bIsAttacker!=Target->bIsAttacker)
        Effects.Dice+=SkaldWood::Dice(Source->LionId(),Source->LionFlags);
    if (Source->LionFlags&SkaldRune::Hammer) --Effects.Power;
    return Effects;
}

bool SupportReach(const AFighterPawn* Source,const AFighterPawn* Target,SkaldOrders::Kind OrderKind)
{
    const auto* A=CardFor(Source->GetFighterId());
    const auto* B=CardFor(Target->GetFighterId());
    auto* Board=Source->GetGrid();
    if (!A || !B || !Board || !Board->IsCellInBounds(Source->GetCurrentCell()) ||
        !Board->IsCellInBounds(Target->GetCurrentCell())) return false;
    const double Gap=Separation(Board,Source->GetCurrentCell(),Target->GetCurrentCell(),*A,*B);
    const auto Other=SkaldOrders::Role(TCHAR_TO_UTF8(*Target->GetFighterId().ToString()));
    if (!SkaldOrders::CanReceive(OrderKind,Other,Target->LionFlags,Gap,true)) return false;
    if (OrderKind==SkaldOrders::Kind::Mend) return RedirectSight(Source,Target)!=SkaldPrint::Sight::Hidden;
    // Inspire is blocked by solid terrain only. Use the same silhouette samples without bodies.
    const FVector Start=CenterOf(Board,Source->GetCurrentCell(),Source->GetFighterId())+FVector(0,0,HeightOf(Source)*.8);
    const FVector End=CenterOf(Board,Target->GetCurrentCell(),Target->GetFighterId());
    const auto Across=FVector::CrossProduct(FVector::UpVector,(End-Start).GetSafeNormal2D());
    const auto Base=Shape(Target->GetFighterId());
    const double Width=FMath::Min(Base.X,Base.Y)*UnitsPerMM;
    for (int32 Row=0;Row<4;++Row)
        for (int32 Col=0;Col<4;++Col)
            if (TerrainLane(Board,Start,End+Across*((Col-1.5)*Width*.5)+FVector(0,0,(Row+.5)*HeightOf(Target)*.25),
                            Source->GetCurrentCell(),Target->GetCurrentCell())) return true;
    return false;
}

SkaldPrint::Sight RedirectSight(const AFighterPawn* Source,const AFighterPawn* Ally)
{
    FOrder Actual;
    if (const auto* Card=CardFor(Source->GetFighterId()))
        Survey(Actual,Source,Ally,Source->GetCurrentCell(),*Card,false,true);
    if (Actual.Weapon.Reason==SkaldPrint::Status::Blocked) return SkaldPrint::Sight::Hidden;
    return (Actual.Cover || (Ally->LionFlags&SkaldWood::Veil)) ? SkaldPrint::Sight::Cover : SkaldPrint::Sight::Open;
}

FOrder Resolve(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor, bool Engaged)
{
    FOrder Order;
    if (!Enabled() || !IsValid(Source) || !IsValid(Target)) return Order;
    const auto* A=CardFor(Source->GetFighterId());
    const auto* B=CardFor(Target->GetFighterId());
    const auto* Grid=Source->GetGrid();
    const auto Cell=Target->GetCurrentCell();
    if (Source==Target || !A || !B || !Grid || Target->GetGrid()!=Grid || !Grid->IsCellInBounds(Anchor) || !Grid->IsCellInBounds(Cell)) return Order;
    Order.Inches=Separation(Grid,Anchor,Cell,*A,*B);
    Order.Measured=true;
    Order.Weapon=SkaldPrint::Choose(*A, Order.Inches,Engaged,true,Source->FateRange());
    Survey(Order,Source,Target,Anchor,*A,Engaged);
    if (Order.Legal() && !Order.Melee() && (Target->LionFlags&SkaldWood::Veil)) Order.Cover=true;
    if (Order.Legal()) Order.Effects=Modifiers(Source,Target,Order.Melee(),Anchor);
    return Order;
}

FOrder Resolve(const AFighterPawn* Source, const AFighterPawn* Target)
{
    if (!Enabled() || !IsValid(Source)) return {};
    return Resolve(Source,Target,Source->GetCurrentCell(),Source->IsEngaged());
}

FFighterStats FOrder::Apply(FFighterStats Stats, FName Id) const
{
    if (!Measured) return Stats;
    const auto* Card=CardFor(Id);
    if (!Card) return Stats;
    const auto& W=Weapon.Profile;
    Stats.AttackRange=W.Reach;
    Stats.Strength=FMath::Max(0,Stats.Strength+Effects.Power);
    Stats.AttackDice+=Effects.Dice;
    Stats.CriticalBonusDamage+=Effects.CriticalBonus;
    if (Weapon.IsSidearm)
    {
        // Preserve ability and equipment deltas without changing persistent stats.
        Stats.Strength=FMath::Max(0,Stats.Strength+W.Power-Card->Primary.Power);
        Stats.AttackDice=FMath::Max(0,Stats.AttackDice+W.Dice-Card->Primary.Dice);
        Stats.AttackDamage=FMath::Max(0,Stats.AttackDamage+W.Wound-Card->Primary.Wound);
        Stats.CriticalBonusDamage=FMath::Max(0,Stats.CriticalBonusDamage+
            (W.Critical-W.Wound)-(Card->Primary.Critical-Card->Primary.Wound));
    }
    return Stats;
}

FString FOrder::Describe() const
{
    if (!Measured) return TEXT("Waiting for battlefield");
    const auto& W=Weapon.Profile;
    const FString Range=W.Near ? FString::Printf(TEXT("%d-%d"), W.Near,W.Reach) : FString::FromInt(W.Reach);
    if (Legal() && (Cover || Blockers.Num()))
        return FString::Printf(TEXT("%.2f in%s%s"),Inches,Blockers.Num() ? TEXT("   Ally risk 1-3") : TEXT(""),
            Cover ? TEXT("   Cover 4+") : TEXT(""));
    const TCHAR* Reason=TEXT("");
    switch (Weapon.Reason)
    {
    case SkaldPrint::Status::TooClose: Reason=TEXT("   Too close"); break;
    case SkaldPrint::Status::TooFar: Reason=TEXT("   Too far"); break;
    case SkaldPrint::Status::Engaged: Reason=TEXT("   Engaged"); break;
    case SkaldPrint::Status::Blocked: Reason=TEXT("   Blocked"); break;
    default: break;
    }
    return FString::Printf(TEXT("%s   %.2f in   /   %s in%s"),UTF8_TO_TCHAR(W.Label), Inches,*Range,Reason);
}

int32 Budget(int32 Inches)
{
    if (!Enabled()) return Inches;
    return FMath::Clamp(Inches,0,MAX_int32/Precision)*Precision;
}

int32 Step(const AFighterPawn* Unit, const UGridOverlayComponent* Grid, FIntPoint From, FIntPoint To, bool Pendant)
{
    if (Enabled() && (!Grid || !Grid->IsCellInBounds(From) || !Grid->IsCellInBounds(To))) return MAX_int32/2;
    const int32 Legacy=Unit->GetMovementStepCost(From,To,Grid);
    if (!Enabled()) return Pendant ? 1 : FMath::Max(1,Legacy);
    const double Inches=FVector::Dist(CenterOf(Grid,From,Unit->GetFighterId()),CenterOf(Grid,To,Unit->GetFighterId()))/(25.4*UnitsPerMM);
    const double Cost=SkaldPrint::TravelCost(Inches,Grid->IsDifficultTerrain(From),
        Grid->IsDifficultTerrain(To),Pendant || Legacy<=1);
    return FMath::Max(1,FMath::RoundToInt(Cost*Precision));
}
}

static TAutoConsoleVariable<int32> CVarSkaldApproachFilter(
    TEXT("skald.ApproachFilter"),1,TEXT("0 exhaustive, 1 conservative range filter, 2 verify filtered results"));

FIntPoint SkaldWar::Approach(AFighterPawn& Unit,const TSet<FIntPoint>* Rejected)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(Skald_Approach);
    const FIntPoint Start=Unit.GetCurrentCell();
    auto* Grid=Unit.GetGrid();
    if (!Grid || !Grid->IsCellInBounds(Start) || !Enabled()) return Start;
    const double SearchStart=FPlatformTime::Seconds();
    const int32 Width=Grid->GetWidth(), Count=Width*Grid->GetLength();
    const auto At=[Width](int32 I){return FIntPoint(I%Width,I/Width);};
    const int32 Origin=Start.Y*Width+Start.X;
    const int32 Limit=Budget(Unit.NormalAllowance());
    const bool Pendant=!!(Unit.ReadyKit() & SkaldKit::Pendant);
    TArray<AFighterPawn*> Enemies;
    for (TActorIterator<AFighterPawn> It(Unit.GetWorld());It;++It)
        if (It->IsAlive() && !It->IsActorBeingDestroyed() && It->bIsAttacker!=Unit.bIsAttacker &&
            It->GetGrid()==Grid && Grid->IsCellInBounds(It->GetCurrentCell())) Enemies.Add(*It);

    // No vertical culling: elevated melee can reach a different point on the model.
    const int32 Filter=CVarSkaldApproachFilter.GetValueOnGameThread();
    const auto* Card=CardFor(Unit.GetFighterId());
    const double Reach=Card ? FMath::Max(Card->Primary.Reach,Card->Sidearm.Reach) : 0;
    const auto Size=Shape(Unit.GetFighterId());
    const double Radius=FMath::Max(Size.X,Size.Y);
    const FBoardAxes Axes(Grid);
    struct FCandidate { AFighterPawn* Pawn; FVector Center; double Radius; };
    TArray<FCandidate> Targets;
    for (auto* Enemy:Enemies) {
        const auto Base=Shape(Enemy->GetFighterId());
        Targets.Add(FCandidate{Enemy,CenterOf(Grid,Enemy->GetCurrentCell(),Enemy->GetFighterId()),
            FMath::Max(Base.X,Base.Y)});
    }
    const auto Own=Unit.GetOccupiedCells();
    const FPlacement Field(Grid,Unit.GetFighterId(),&Unit);
    std::vector<SkaldTrial::Node> Nodes(Count);
    // The synchronous search has a fixed enemy list. Avoid two world actor
    // enumerations per anchor. MeasureMove still verifies the chosen stop.
    const bool StopOnContact=Unit.MustStopOnNewContact();
    int32 StaticBlocked=0, Obscured=0, Occupied=0, RestBlocked=0;
    int32 Vertical=0, Swept=0, Corner=0, Expensive=0;
    FIntPoint FirstGoal(-1,-1);
    int32 PassOnly=0, Stops=0, Contacts=0, Refused=0, LastBlock=-1;
    for (int32 I=0;I<Count;++I) {
        const FIntPoint P=At(I);
        const auto Cells=Unit.GetOccupiedCells(P);
        bool Free=true, Pass=!Cells.IsEmpty();
        for (const auto& C:Cells) {
            if (!Grid->IsCellInBounds(C) || Grid->IsObscured(C)) { ++Obscured; Pass=false; break; }
            if (Grid->IsOccupied(C) && !Own.Contains(C)) {
                Free=false;
                if (!Field.Friendly(C)) {
                    if (Grid->HasStaticBlock(C)) ++StaticBlocked; else ++Occupied;
                    Pass=false;
                    break;
                }
            }
        }
        if (!Pass && I!=Origin) continue;
        auto& N=Nodes[I];
        N.Transit=true;
        const FVector Center=CenterOf(Grid,P,Unit.GetFighterId());
        auto Nearby=[&](const FCandidate& T,double Range) {
            if (!Filter || !Card) return true;
            const FVector Delta=Axes.Local(T.Center-Center);
            return SkaldFoundation::Candidate(Delta.X,Delta.Y,Radius,T.Radius,Range);
        };
        const bool Engaged=Targets.ContainsByPredicate([&](const FCandidate& T) {
            return Nearby(T,1.) && InContact(&Unit,T.Pawn,P);
        });
        if (Filter==2 && !Engaged && Enemies.ContainsByPredicate([&](const AFighterPawn* Target){
            return InContact(&Unit,Target,P); }))
            UE_LOG(LogTemp,Error,TEXT("[ApproachMismatch] missed contact at %s"),*P.ToString());
        N.Contact=I!=Origin && StopOnContact && Engaged;
        if (N.Contact) ++Contacts;
        N.Stop=I==Origin || (Free && Field.Clear(P,P));
        if (!N.Stop) { if (Free) ++RestBlocked; ++PassOnly; continue; }
        ++Stops;
        N.Attack=Targets.ContainsByPredicate([&](const FCandidate& T) {
            return Nearby(T,Reach) && Resolve(&Unit,T.Pawn,P,Engaged).Legal();
        });
        if (Filter==2 && !N.Attack && Enemies.ContainsByPredicate([&](const AFighterPawn* Target){
            return Resolve(&Unit,Target,P,Engaged).Legal(); }))
            UE_LOG(LogTemp,Error,TEXT("[ApproachMismatch] missed attack at %s"),*P.ToString());
        if (N.Attack && FirstGoal.X<0) FirstGoal=P;
    }
    auto Edge=[&](int A,int B,FString* Reason=nullptr) {
        const auto From=At(A), To=At(B);
        if (!Grid->CanTraverseVertical(From,To)) { if (Reason) *Reason=TEXT("vertical"); ++Vertical; return 0; }
        if (!Field.Clear(From,To,true,Reason)) { ++Swept; return 0; }
        if (From.X!=To.X && From.Y!=To.Y) {
            const auto Next=Unit.GetOccupiedCells(To);
            auto Blocked=[&](FIntPoint P) {
                return !Grid->IsCellInBounds(P) || Grid->IsObscured(P) ||
                    (Grid->IsOccupied(P) && !Own.Contains(P) && !Next.Contains(P));
            };
            for (const auto& C:Unit.GetOccupiedCells(From))
                if (Blocked(C+FIntPoint(To.X-From.X,0)) || Blocked(C+FIntPoint(0,To.Y-From.Y))) { if (Reason) *Reason=TEXT("corner"); ++Corner; return 0; }
        }
        const int32 Cost=Step(&Unit,Grid,From,To,Pendant);
        if (Reason) *Reason=Cost>Limit ? TEXT("budget") : TEXT("pass");
        if (Cost>Limit) ++Expensive;
        return Cost;
    };
    auto Verify=[&](int I) {
        if (Rejected && Rejected->Contains(At(I))) { ++Refused; return false; }
        const auto Block=Unit.MeasureMove(At(I),nullptr).Block;
        LastBlock=int32(Block);
        return Block==ESkaldTacticalBlock::None;
    };
    SkaldTrial::Plan Result;
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
    FString Prefix;
    if (FParse::Value(FCommandLine::Get(),TEXT("SkaldRouteDump="),Prefix) && !Prefix.IsEmpty()) {
        // Keep the exact edge queries and preview verdicts. Replaying the
        // planner then needs neither a map nor a running Unreal instance.
        struct FDecision { int32 A,B,Value; };
        TArray<FDecision> Tape;
        auto RecordEdge=[&](int A,int B) {
            const int V=Edge(A,B);
            Tape.Add(FDecision{A,B,V});
            return V;
        };
        auto RecordPreview=[&](int I) {
            const bool V=Verify(I);
            Tape.Add(FDecision{I,-1,int32(V)});
            return V;
        };
        Result=SkaldTrial::Choose(Width,Origin,Limit,Nodes,RecordEdge,RecordPreview);
        if (Result.Destination<0) {
            static uint32 Serial=0;
            const FString File=FString::Printf(TEXT("%s-Approach-%02u.route"),*Prefix,Serial++%16u);
            FString Data=FString::Printf(TEXT("SKALD1 %d %d %d %d %d %lld %lld %d\n"),
                Width,Count,Origin,Limit,Result.Destination,Result.Before,Result.After,Tape.Num());
            for (const auto& N:Nodes)
                Data.AppendChar(TEXT("0123456789abcdef")[int(N.Transit)+2*int(N.Stop)+4*int(N.Attack)+8*int(N.Contact)]);
            Data.AppendChar(TCHAR(10));
            for (const auto& D:Tape) Data.Appendf(TEXT("%d %d %d\n"),D.A,D.B,D.Value);
            // Preserve SKALD1 replay order. Explain the same synchronous board
            // separately, including outgoing steps the reverse flood never asked for.
            FString Report=TEXT("from,to,fromZ,toZ,reason,cost,transit,stop,contact,attack,occupied,static,obscured,scenery\n");
            const int32 OldVertical=Vertical,OldSwept=Swept,OldCorner=Corner,OldExpensive=Expensive;
            auto Explain=[&](int A,int B) {
                FString Reason=TEXT("clearance");
                const int32 Price=Edge(A,B,&Reason);
                const auto P=At(B);
                const auto& N=Nodes[B];
                if (Nodes[A].Contact) Reason=TEXT("contact");
                else if (!N.Transit) Reason=FString(TEXT("no_transit_"))+Reason;
                Report.Appendf(TEXT("%d,%d,%.5f,%.5f,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d\n"),
                    A,B,Grid->GetCellHeight(At(A)),Grid->GetCellHeight(P),*Reason,Price,
                    int32(N.Transit),int32(N.Stop),int32(N.Contact),int32(N.Attack),
                    int32(Grid->IsDynamicallyOccupied(P)),int32(Grid->HasStaticBlock(P)),
                    int32(Grid->IsObscured(P)),int32(Grid->IsScenery(P)));
            };
            for (int32 DY=-1;DY<=1;++DY) for (int32 DX=-1;DX<=1;++DX) {
                const auto P=Start+FIntPoint(DX,DY);
                if ((DX || DY) && Grid->IsCellInBounds(P)) Explain(Origin,P.Y*Width+P.X);
            }
            for (const auto& D:Tape) if (D.B>=0 && D.A!=Origin && (D.Value==0 || D.Value>Limit)) Explain(D.A,D.B);
            Vertical=OldVertical; Swept=OldSwept; Corner=OldCorner; Expensive=OldExpensive;
            FString Roster=TEXT("profile,x,y,attacker,alive,footprint\n");
            for (TActorIterator<AFighterPawn> It(Unit.GetWorld());It;++It) {
                if (It->GetGrid()!=Grid) continue;
                const auto P=It->GetCurrentCell();
                Roster.Appendf(TEXT("%s,%d,%d,%d,%d,%d\n"),*It->GetFighterId().ToString(),P.X,P.Y,
                    int32(It->bIsAttacker),int32(It->IsAlive()),It->GetFootprintSideLength());
            }
            FFileHelper::SaveStringToFile(Report,*(File+TEXT(".edges.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            FFileHelper::SaveStringToFile(Roster,*(File+TEXT(".bodies.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            if (FFileHelper::SaveStringToFile(Data,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            {
                UE_LOG(LogTemp,Display,TEXT("[TrialRecord] Unit=%s Width=%d Height=%d Start=%d Budget=%d File=%s"),
                    *Unit.GetName(),Width,Grid->GetLength(),Origin,Limit,*File);
                for (const auto* Target:Enemies)
                    UE_LOG(LogTemp,Display,TEXT("[TrialTarget] Unit=%s Profile=%s Anchor=%s"),
                        *Target->GetName(),*Target->GetFighterId().ToString(),*Target->GetCurrentCell().ToString());
            }
        }
    } else
#endif
    {
        Result=SkaldTrial::Choose(Width,Origin,Limit,Nodes,Edge,Verify);
    }
    if (Result.Destination<0 && Result.Before!=0) {
        UE_LOG(LogTemp,Display,TEXT("[ApproachBlocks] Unit=%s FirstGoal=%s Static=%d ObscuredOrBounds=%d Occupied=%d RestClearance=%d Vertical=%d Sweep=%d Corner=%d OverBudget=%d"),
            *Unit.GetName(),*FirstGoal.ToString(),StaticBlocked,Obscured,Occupied,RestBlocked,Vertical,Swept,Corner,Expensive);
    }
    const double SearchMs=(FPlatformTime::Seconds()-SearchStart)*1000.;
    const auto To=Result.Destination<0 ? Start : At(Result.Destination);
    UE_LOG(LogTemp,Display,TEXT("[TrialRoute] Driver=%d Map=%s Unit=%s Profile=%s From=%s To=%s AP=%d Budget=%d Enemies=%d Stops=%d TransitOnly=%d Contacts=%d Goals=%d Before=%lld After=%lld Accessible=%d Checked=%d Rejected=%d Block=%d TotalMs=%.3f"),
        int32(Rejected!=nullptr),*Grid->GetWorld()->GetMapName(),*Unit.GetName(),*Unit.GetFighterId().ToString(),
        *Start.ToString(),*To.ToString(),Unit.ActionsRemaining,Limit,Enemies.Num(),Stops,PassOnly,Contacts,
        Result.Goals,Result.Before,Result.After,Result.Accessible,Result.Checked,Refused,LastBlock,SearchMs);
    return To;
}
