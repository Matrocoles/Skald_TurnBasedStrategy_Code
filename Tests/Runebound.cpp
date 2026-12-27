#include "../Source/Skald/TacticalArtifacts.h"
#include "../Source/Skald/Runebound.h"
#include "../Source/Skald/ChampionRules.h"
#include "../Source/Skald/ReactionRules.h"
#include "../Source/Skald/BattleOrders.h"
#include "../Source/Skald/PrintedCombat.h"
#include <cassert>
#include <iostream>
#include <array>
#include <set>

struct Die { bool bHit,bCritical; int Damage; };
int main() {
    using namespace SkaldRune;
    std::set<int> runes;
    for (const auto& card:SkaldChampions::Profiles) {
        const int n=Id(card.Id);
        if (n<0) { assert(Profile(card.Id)==SkaldLion::Tile(card.Id)); continue; }
        assert(n>=25 && n<=35 && runes.insert(n).second && SkaldPrint::Find(card.Id));
    }
    assert(runes.size()==11 && Id("RUN-00")==-1 && Id("RUN-12")==-1 && Id("RUN-0x")==-1);
    assert(Enter(3.1,3.) && !Enter(3.,2.) && !Enter(4.,3.001) && !Enter(4.,-1.));
    assert(Anchor(27,0,false) && !Anchor(27,SkaldClash::Moved,false) && !Anchor(27,1,false) && !Anchor(27,0,true));
    for(int mask=0;mask<256;++mask) {
        const int flags=mask<<15;
        for(bool enemy:{true,false}) {
            assert(Defence(flags,enemy)==int(bool(mask&1))+int(bool(mask&2))+int(bool(mask&8)&&enemy));
            assert(!(Spend(flags,enemy)&(Stance|Aegis)));
            assert(bool(Spend(flags,enemy)&Call)==(!enemy && bool(mask&8)));
            assert((Spend(flags,enemy)&Stone)==(flags&Stone));
            for(int damage=0;damage<=12;++damage) {
                assert(CanReduce(25,flags,enemy,damage)==(enemy && damage>=2 && !(mask&64)));
                assert(!CanReduce(-1,flags,enemy,damage));
            }
        }
    }
    for(int normal=0;normal<=4;++normal) for(int critical=0;critical<=4;++critical) {
        std::array<Die,9> dice{};
        for(int i=0;i<critical;++i) dice[i]={true,true,2};
        for(int i=0;i<normal;++i) dice[i+critical]={true,false,1};
        auto sum=[&](){int damage=0;for(const auto& d:dice)damage+=d.Damage;return damage;};
        const int hits=normal+critical,base=sum();
        Improve(dice,26,false,0);
        assert(sum()==base);
        Improve(dice,26,true,0);
        assert(sum()==base+int(hits>=2 && normal));
        assert(Wardstone(dice)==bool(hits));
        assert(sum()==base-int(!normal && critical));
        for (int bonus:{1,2}) {
            auto copy=dice;
            Improve(dice,bonus==1?27:33,true,bonus);
            assert(sum()==base-int(!normal && critical)+(normal?bonus:0));
            dice=copy;
        }
        assert(Debuff(30,0,hits,true,true,true)==(hits>=2?Hammer:0));
        assert(Debuff(32,4,hits,true,true,true)==(hits?Tusk:0));
        assert(!Debuff(32,5,hits,true,true,true) && !Debuff(32,0,hits,true,true,true));
        assert(!Debuff(30,4,hits,true,true,false) && !Debuff(30,4,hits,true,false,true));
    }
    assert(SkaldOrders::Enhancement(35,1)==Call);
    std::array<Die,1> one{{{true,false,1}}};
    SkaldKit::ApplyHitBonuses(one,SkaldKit::Blade,true);
    assert(one[0].Damage==2 && Wardstone(one) && one[0].Damage==1);
    assert(!SkaldKit::ResolveWounds(one,0,SkaldKit::Plate,true,true));
    const auto axe=SkaldReact::Weapon(29,5);
    assert(axe.Wounds(3,4)==2 && axe.Wounds(6,4)==5 && !axe.Wounds(3,5));
    std::cout<<"Runebound profiles, declaration, defence, damage and expiry masks passed\n";
}
