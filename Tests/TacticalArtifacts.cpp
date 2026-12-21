#include "../Source/Skald/TacticalArtifacts.h"
#include <cassert>
#include <iostream>
#include <vector>

struct Face { bool bHit; int Damage; };
using namespace SkaldKit;
static bool OneOrNone(int V) { return !V || Single(V); }
static bool Legal(int V) {
    return OneOrNone(V & SkaldRelics::Major) && OneOrNone(V & Attack)
        && OneOrNone(V & Power) && OneOrNone(V & Armour) && OneOrNone(V & Move);
}
int main() {
    int Count=0;
    for (int Held=0; Held<=SkaldRelics::All; ++Held) {
        assert(Refresh(Held)==(Held&Amulet));
        assert(Recover(Held,SkaldRelics::All^Held)==0);
        for (int Active=Held;; Active=(Active-1)&Held) {
            if (Legal(Active)) for (int I=0; I<10; ++I) {
                const int Flag=Bit(I), After=Equip(Active,Flag);
                assert(Legal(After) && (After&Flag) && !(After&~(Held|Flag)));
                assert((After&~Conflicts(Flag))==(Active&~Conflicts(Flag)));
                ++Count;
            }
            if (!Active) break;
        }
    }
    assert(Equip(Heart|Gloves|Ring|Boots,Crown)==(Crown|Ring|Boots));
    assert(Dice(Crown)==2 && Dice(Gloves)==1 && Dice(Amulet)==1);
    assert(Strength(Blade)==2 && Strength(Ring)==1);
    assert(Defence(Veil,false)==2 && Defence(Veil,true)==1 && Defence(Heart,true)==2);
    assert(Contact(0) && Contact(1) && !Contact(-1) && !Contact(2));
    for (bool Full : {false,true}) for(bool Melee : {false,true}) {
        for(int Weapon : {0,Ring,Blade}) for(int GuardItem : {0,Heart,Plate}) {
            for(int Hits=0; Hits<=6; ++Hits) {
                std::vector<Face> Results{{false,0}};
                int Total=0;
                for(int I=0; I<Hits; ++I) {
                    Results.push_back({true,I+1});
                    Total+=I+1;
                }
                const int Spent=ResolveWounds(Results,Weapon,GuardItem,Melee,Full);
                if (Full && Hits) Total+=Weapon==Ring ? 2 : Weapon==Blade ? Hits : 0;
                assert(bool(Spent&Ring)==(Weapon==Ring && Full && Hits));
                if (Total>1 && GuardItem==Heart && Full) Total=Total>2 ? Total-2 : 1;
                if (Total>1 && GuardItem==Plate && Melee) --Total;
                for(auto F : Results) { assert(F.Damage>=0); Total-=F.Damage; }
                assert(!Results.front().Damage && !Total);
            }
        }
    }
    for(int Threshold : {3,4}) for(bool BootsReady : {false,true})
    for(int A=1; A<=6; ++A) for(int B=1; B<=6; ++B) for(int C=1; C<=6; ++C) {
        int Values[]={A,B,C}, N=0;
        bool Used=false;
        const bool Passed=CheckExit(2,Threshold,BootsReady,Used,[&](){ assert(N<3); return Values[N++]; });
        assert(Used==(BootsReady && (A<Threshold || B<Threshold)) && N==2+Used);
        const bool Expected = BootsReady ? ((A>=Threshold)+(B>=Threshold)+(C>=Threshold)>=2 && (A>=Threshold || B>=Threshold))
                                         : A>=Threshold && B>=Threshold;
        assert(Passed==Expected);
    }
    // A single reroll cannot rescue two failed checks against three enemies.
    int ThreeChecks[]{1,6,2,6}, Next=0;
    bool BootsSpent=false;
    assert(!CheckExit(3,4,true,BootsSpent,[&](){ return ThreeChecks[Next++]; }) && BootsSpent && Next==4);
    std::cout<<Count<<" legal loadout transitions and tactical resolution checks passed\n";
}
