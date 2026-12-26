#include "../Source/Skald/LionIron.h"
#include "../Source/Skald/ChampionRules.h"
#include "../Source/Skald/PrintedCombat.h"
#include "../Source/Skald/TacticalArtifacts.h"
#include <array>
#include <cassert>
#include <iostream>
#include <set>

struct Face { int RollValue; bool bHit,bCritical; int Damage; };
int main()
{
    using namespace SkaldLion;
    std::set<int> tiles;
    int count=0;
    for (auto& profile:SkaldChampions::Profiles) {
        const int id=Tile(profile.Id);
        if (id<0) continue;
        assert(SkaldPrint::Find(profile.Id));
        assert(tiles.insert(id).second && id>0 && id<24 && id!=12);
        count+=Live(id);
    }
    assert(tiles.size()==22 && count==13);
    assert(Tile("KIN-00")==-1 && Tile("IRN-12")==-1 && Tile("")==-1);
    assert(Tile("KIN-01")==1 && Tile("IRN-01")==13);
    for (int source:{-1,1,4,8,9,14,15,16,21})
    for (int victim:{-1,1,13})
    for (int sf=0;sf<8;sf++)
    for (int vf=0;vf<8;vf++)
    for (int mode=0;mode<3;mode++)
    for (bool enemy:{true,false})
    for (bool support:{true,false})
    for (double gap:{1.,6.,6.001}) {
        const auto a=Evaluate(source,victim,sf,vf,mode==0,mode==2,enemy,support,gap);
        assert(a.Challenge==(mode==0 && victim==13 && enemy && !(vf&Used)));
        assert(a.Power==(a.Challenge?-1:source==15 && mode==1 && gap<=6 ? 1:0));
        assert(a.Armour+int(bool(vf&Broken))==int(victim==1 && support && mode!=2));
        const bool move=(sf&TravelReady) && !(sf&Used) && mode==0;
        assert(a.FirstNormal==(source==8 && move));
        assert(a.Dice==int(source==9 && move));
        assert(a.Travel==(a.FirstNormal || a.Dice));
        assert(a.CriticalBonus==int(source==16 && mode==0));
        assert(a.Savage==(source==14 && mode==0));
    }
    assert(!Ready(8,2.999) && Ready(8,3) && !Ready(9,3.999) && Ready(9,4));
    assert(!Breaks(4,true,true,1,1) && Breaks(4,true,true,2,1));
    assert(!Breaks(-1,true,true,2,1) && !Breaks(4,true,false,2,1) && !Breaks(4,true,true,2,0));
    assert(Regenerate(21,0,49,50) && !Regenerate(21,0,50,50) && !Regenerate(21,0,0,50));
    assert(!Regenerate(21,Used,4,50) && !Regenerate(-1,0,4,50));
    Face pool[]={{2,false,false,0},{6,true,true,5},{3,true,false,2},{4,true,false,2}};
    FinalFaces(pool,false,true,5);
    assert(pool[1].Damage==5 && pool[2].Damage==3 && pool[3].Damage==2);
    SkaldKit::ResolveWounds(pool,SkaldKit::Blade,0,true,true);
    assert(pool[0].Damage==0 && pool[1].Damage==6 && pool[2].Damage==4 && pool[3].Damage==3);
    Face axe[]={{5,false,false,0},{5,true,false,1}};
    FinalFaces(axe,true,false,2);
    for (const auto& f:axe) assert(f.bHit && f.bCritical && f.Damage==2 && f.RollValue==5);
    SkaldChampions::Battle battle;
    SkaldChampions::Fighter attacker,victim;
    SkaldChampions::Action action;
    SkaldChampions::Allocation hit;
    hit.Before=5; hit.After=1; hit.Dice=hit.Hits=2;
    hit.NaturalSix=axe[0].RollValue==6 || axe[1].RollValue==6;
    action.Record(battle,attacker,victim,"IRN-02",hit);
    action.ClosePool(attacker);
    assert(!attacker.Unlocked());
    assert(attacker.Finish()==(SkaldChampions::Precision|SkaldChampions::FirstBlood));
    std::cout<<"Lion and Iron passed\n";
}
