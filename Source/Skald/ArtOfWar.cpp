#include "ArtOfWar.h"
#include "FighterPawn.h"
#include "FourArmies.h"
#include "GridOverlayComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace SkaldWar
{
// U02.8.1 trial import scale of 4 cm per printed mm. One Unreal unit is one cm.
constexpr double UnitsPerMM=4.0;
bool Enabled()
{
    static const bool Active=SkaldArmies::Enabled() &&
        FParse::Param(FCommandLine::Get(), TEXT("SkaldArtOfWar"));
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

static double Separation(const UGridOverlayComponent* Grid, FIntPoint A, FIntPoint B,
                         const SkaldPrint::Card& First, const SkaldPrint::Card& Second)
{
    // Use sampled grid elevations, never animated actor offsets or local render LODs.
    const FVector Delta=(Grid->GridToWorld(B)-Grid->GridToWorld(A))/UnitsPerMM;
    return SkaldPrint::Gap(SkaldPrint::Footprint(First.Id),SkaldPrint::Footprint(Second.Id),
                          Delta.X,Delta.Y,Delta.Z);
}

bool InContact(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor)
{
    const auto* Grid=Source->GetGrid();
    const auto* A=CardFor(Source->GetFighterId());
    const auto* B=CardFor(Target->GetFighterId());
    const auto Cell=Target->GetCurrentCell();
    return Grid && A && B && Grid->IsCellInBounds(Anchor) && Grid->IsCellInBounds(Cell)
        && SkaldPrint::Contact(Separation(Grid,Anchor,Cell,*A,*B),true)
        && Grid->HasLineOfSight(Anchor,Cell) && Grid->HasLineOfSight(Cell,Anchor);
}

FOrder Resolve(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor, bool Engaged)
{
    FOrder Order;
    if (!Enabled() || !IsValid(Source) || !IsValid(Target)) return Order;
    const auto* A=CardFor(Source->GetFighterId());
    const auto* B=CardFor(Target->GetFighterId());
    const auto* Grid=Source->GetGrid();
    const auto Cell=Target->GetCurrentCell();
    if (!A || !B || !Grid || !Grid->IsCellInBounds(Anchor) || !Grid->IsCellInBounds(Cell)) return Order;
    Order.Inches=Separation(Grid,Anchor,Cell,*A,*B);
    Order.Measured=true;
    Order.Weapon=SkaldPrint::Choose(*A, Order.Inches,Engaged,Grid->HasLineOfSight(Anchor,Cell),Source->FateRange());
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
    const double Inches=FVector::Dist(Grid->GridToWorld(From),Grid->GridToWorld(To))/(25.4*UnitsPerMM);
    const double Cost=SkaldPrint::TravelCost(Inches,Grid->IsDifficultTerrain(From),
        Grid->IsDifficultTerrain(To),Pendant || Legacy<=1);
    return FMath::Max(1,FMath::RoundToInt(Cost*Precision));
}
}
