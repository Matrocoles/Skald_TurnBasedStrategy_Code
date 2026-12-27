#include "../Source/Skald/Omenwood.h"
#include "../Source/Skald/ChampionRules.h"
#include "../Source/Skald/BattleOrders.h"
#include "../Source/Skald/ReactionRules.h"
#include "../Source/Skald/PrintedCombat.h"
#include <array>
#include <cassert>
#include <set>
#include <iostream>
struct Die { bool bHit; };
int main() {
    using namespace SkaldWood;
    std::set<int> seen;
    for (const auto& card:SkaldChampions::Profiles) {
        const int id=Id(card.Id);
        if (id<0) { assert(Profile(card.Id)==SkaldRune::Profile(card.Id)); continue; }
        assert(seen.insert(id).second && SkaldPrint::Find(card.Id));
        assert(Agile(id)==(id!=45));
    }
    assert(seen.size()==11 && Id("OME-0x")==-1 && Id("OME-12")==-1 && Id("OME-00")==-1);
    for(int f=0;f<256;++f) {
        const int flags=f<<23;
        for(int base=1;base<=16;++base) {
            const int slow=(flags&Roots)?2:0;
            assert(Allowance(base,flags,true)==std::max(1,base-slow+((flags&Wind)?2:0)));
            assert(Allowance(base,flags,false)==std::max(1,base-slow));
        }
        assert(!(Finish(Start(flags))&(Roots|Wind|Guard|Momentum)));
        assert(!(Travel(37,flags,true,1,1,false)&(Roots|Wind)));
        assert((Travel(37,flags,false,1,1,false)&Wind)==(flags&Wind));
        assert(Travel(37,flags,true,0,0,false)==flags);
    }
    assert(Travel(37,0,true,1,1,false)&Guard);
    assert(!Travel(37,0,false,1,1,false));
    assert(!Ready(38,Travel(-1,0,true,1,1,false)));
    for(int id:{38,41,44}) for(int half=1;half<=12;++half) {
        const double path=.5*half;
        const int flags=Travel(id,0,false,path,path,id==44);
        assert(Ready(id,flags)==(id!=44 || half>=8));
        assert(Dice(id,flags)==int(id!=41 && (id!=44 || half>=8)));
        assert(!Ready(id,flags|SkaldLion::Used));
    }
    assert(Dice(44,Travel(44,0,true,4,4,true))==2);
    assert(Dice(44,Travel(44,0,true,2,4,true))==1);
    assert(Dice(-1,Travel(-1,0,true,3,3,true))==1);
    const int mountedReady=Travel(-1,0,true,3,3,true);
    const int mountedSpent=SpendMomentum(mountedReady);
    assert(Dice(-1,mountedSpent)==0);
    assert(Dice(-1,Travel(-1,Finish(mountedSpent),true,3,3,true))==0);
    assert(Dice(-1,Travel(-1,mountedSpent&Persistent,true,3,3,true))==1);
    assert(!Dice(-1,Travel(-1,0,true,2,4,true)));
    assert(Aim(39,0,false) && !Aim(39,8,false) && !Aim(39,1,false) && !Aim(39,0,true));
    for(int bits=0;bits<32;++bits)
        assert(Counter(40,bits&1,bits&2,bits&4,bits&8,bits&16)==(bits==22));
    assert(SkaldReact::Weapon(40,4).Wounds(6,9)==4 && SkaldReact::Weapon(42,5).Wounds(6,8)==5);
    assert(SkaldOrders::Enhancement(47,1)==Song);
    for(int mask=0;mask<16;++mask) for(int glove=-1;glove<4;++glove) {
        std::array<Die,4> dice{};
        for(int i=0;i<4;++i) dice[i].bHit=(mask>>i)&1;
        SkaldClash::Pool precision,song;
        precision.Rerolled=song.Rerolled=glove;
        const int first=precision.NextFailure(dice);
        song.SecondReroll=first;
        for(int next=song.NextFailure(dice);next>=0;next=song.NextFailure(dice))
            assert(next!=glove && next!=first && !dice[next].bHit);
    }
    std::cout<<"Omenwood: 11 profiles, movement and expiry, hit rerolls, counter and weapon checks passed\n";
}
