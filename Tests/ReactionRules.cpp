#include "../Source/Skald/ReactionRules.h"
#include "../Source/Skald/ChampionRules.h"
#include "../Source/Skald/BattleOrders.h"
#include "../Source/Skald/PrintedCombat.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace SkaldReact;
    for (int id=-1;id<=23;++id) {
        for (int bits=0;bits<32;++bits) {
            const bool actual=Entry(id,bits&1,bits&2,bits&4,bits&8,bits&16);
            assert(actual==((id==6 || id==18) && bits==22));
        }
        for (int bits=0;bits<16;++bits) {
            const auto effect=Follow(id,bits&1,bits&2,bits&4,bits&8);
            assert((effect==Kind::Sweep)==(id==5 && (bits&3)==3));
            assert((effect==Kind::Splash)==(id==19 && (bits&13)==12));
            assert(Recipient(bits&1,bits&2,bits&4,bits&8)==(bits==11));
        }
    }
    for (auto key:{"KIN-05","KIN-06","IRN-06"}) {
        const auto id=SkaldLion::Tile(key);
        const auto* profile=SkaldPrint::Find(key);
        assert(profile && profile->Primary.Power==(id==18?5:4));
        for (int bonus=-1;bonus<=2;++bonus) {
            const auto die=Weapon(id,profile->Primary.Power+bonus);
            for (int arm=1;arm<=9;++arm) for (int face=1;face<=6;++face) {
                const int threshold=4+(arm>die.Power)-(arm<die.Power);
                assert(die.Wounds(face,arm)==(face==6?(id==18?5:4):face>=threshold?(id==18?3:2):0));
            }
        }
    }
    using namespace SkaldChampions;
    for (auto type:{Origin::Secondary,Origin::Reaction,Origin::AbilityDamage}) {
        for (int hp:{1,2,4}) for (int damage:{0,1,2,3}) for (bool ward:{false,true}) {
            Fighter a,b;
            Battle battle;
            Action pool;
            Allocation hit;
            const bool splash=type==Origin::AbilityDamage;
            hit.Kind=type;
            hit.Dice=hit.Hits=!splash;
            hit.NaturalSix=!splash;
            hit.Before=hp;
            hit.After=std::max(0,hp-Mitigate(damage,ward));
            pool.Record(battle,a,b,"IRN-07",hit);
            pool.ClosePool(a);
            assert(!a.Unlocked());
            a.Finish(); b.Finish();
            assert(bool(a.Earned&FirstBlood)==(damage>int(ward)));
            assert(bool(a.Earned&KillShot)==(damage>=hp+int(ward)));
            assert(bool(a.Earned&CriticalStrike)==!splash);
            assert(!(a.Earned&Precision));
            assert(bool(b.Earned&Survive)==(!splash && damage<=int(ward)));
        }
    }
    using namespace SkaldOrders;
    assert(EarnFury(0,true,true,false)==0);
    assert(EarnFury(FurySpent,true,true,true)==FurySpent);
    assert(EarnFury(FuryReady,true,true,true)==FuryReady);
    std::cout<<"Reaction and splash rules passed\n";
}
