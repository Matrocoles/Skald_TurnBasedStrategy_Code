#pragma once
#include "BattleOrders.h"
#include "GridBattleManager.h"
#include "MeasuredField.h"
#include "LionIron.h"

class AFighterPawn;
class UGridOverlayComponent;
namespace SkaldWar
{
    bool Enabled();
    FIntPoint Approach(AFighterPawn& Unit,const TSet<FIntPoint>* Rejected);
    double RuneGap(const AFighterPawn* Source,const AFighterPawn* Target,FIntPoint Anchor);
    bool SupportReach(const AFighterPawn* Source,const AFighterPawn* Target,SkaldOrders::Kind OrderKind);
    FVector CenterOf(const UGridOverlayComponent* Grid,FIntPoint Cell,FName Id);
    void LandingOutline(const UGridOverlayComponent* Grid,FIntPoint Cell,FName Id,TArray<FVector>& Out);
    bool AtEdge(const UGridOverlayComponent* Grid,FName Id,FIntPoint Cell);
    struct FPlacement
    {
        FPlacement(const UGridOverlayComponent* Board,FName Id,const AFighterPawn* Moving,bool StaticOnly=false);
        bool Clear(FIntPoint From,FIntPoint To,bool Transit=false,FString* Blocker=nullptr) const;
        bool Friendly(FIntPoint Cell) const;
        void Reserve(FName Id,FIntPoint Cell);
        void Select(FName Id) { Profile=Id; }
    private:
        struct FBody { FVector Center; SkaldPrint::Base Base; bool Ally; FIntPoint Cell; };
        const UGridOverlayComponent* Grid;
        FName Profile;
        TArray<FBody> Bodies;
    };
    struct FOrder
    {
        SkaldLion::Attack Effects{};
        bool Measured = false;
        FFighterStats Guard(FFighterStats Stats) const
        {
            Stats.Defence=FMath::Max(Effects.Armour < 0 ? 1 : 0,Stats.Defence+Effects.Armour);
            return Stats;
        }
        bool Cover = false;
        TArray<AFighterPawn*> Blockers;
        double TargetChance() const { return (Cover ? .5 : 1.)*(Blockers.Num() ? .5 : 1.); }
        double Inches = 0;
        SkaldPrint::Choice Weapon{};
        FFighterStats Apply(FFighterStats Stats, FName Id) const;
        FString Describe() const;
        bool Legal() const { return Measured && Weapon.Reason==SkaldPrint::Status::Legal; }
        bool Melee() const { return Weapon.Profile.Near==0; }
    };
    FOrder Resolve(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor, bool Engaged);
    FOrder Resolve(const AFighterPawn* Source, const AFighterPawn* Target);
    SkaldLion::Attack Modifiers(const AFighterPawn* Source,const AFighterPawn* Target,bool Melee,FIntPoint Anchor);
    SkaldPrint::Sight RedirectSight(const AFighterPawn* Source,const AFighterPawn* Ally);
    bool InContact(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor);
    constexpr int32 Precision=10000;
    int32 Budget(int32 Inches);
    int32 Step(const AFighterPawn* Unit, const UGridOverlayComponent* Grid, FIntPoint From, FIntPoint To, bool Pendant);
}
