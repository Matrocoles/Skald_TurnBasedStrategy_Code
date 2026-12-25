#pragma once
#include "GridBattleManager.h"
#include "PrintedCombat.h"

class AFighterPawn;
class UGridOverlayComponent;
namespace SkaldWar
{
    bool Enabled();
    struct FOrder
    {
        bool Measured = false;
        double Inches = 0;
        SkaldPrint::Choice Weapon{};
        FFighterStats Apply(FFighterStats Stats, FName Id) const;
        FString Describe() const;
        bool Legal() const { return Measured && Weapon.Reason==SkaldPrint::Status::Legal; }
        bool Melee() const { return Weapon.Profile.Near==0; }
    };
    FOrder Resolve(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor, bool Engaged);
    FOrder Resolve(const AFighterPawn* Source, const AFighterPawn* Target);
    bool InContact(const AFighterPawn* Source, const AFighterPawn* Target, const FIntPoint& Anchor);
    constexpr int32 Precision=10000;
    int32 Budget(int32 Inches);
    int32 Step(const AFighterPawn* Unit, const UGridOverlayComponent* Grid, FIntPoint From, FIntPoint To, bool Pendant);
}
