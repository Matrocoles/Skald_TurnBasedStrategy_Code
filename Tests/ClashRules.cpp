#include "../Source/Skald/ClashRules.h"
#include <cassert>
#include <vector>
#include <iostream>
struct Face {bool bHit,bCritical; int Damage;};
int main() {
    using namespace SkaldClash;
    for (int flags=0; flags<64; ++flags) {
        const bool ready=!(flags & SkaldLion::Used);
        assert((Declare(3,flags,false)==Choice::Volley)==(ready && !(flags&Moved)));
        assert((Declare(17,flags,true)==Choice::Momentum)==(ready && (flags&NormalMove)));
        assert(Declare(3,flags,true)==Choice::None && Declare(17,flags,false)==Choice::None);
        assert(Declare(-1,flags,true)==Choice::None);
    }
    for (int mask=0;mask<256;++mask) {
        std::vector<Face> dice;
        int crits=0, damage=0;
        for (int i=0;i<8;++i) {
            bool crit=(mask&(1<<i))!=0;
            dice.push_back({crit,crit,crit?2:0});
            crits+=crit;
            damage+=crit?2:0;
        }
        Pool p;
        while (p.NextCritical(dice)) ++p.Added;
        assert(p.Added==(crits>2?2:crits));
        const int miss=p.Failure(dice);
        if (miss>=0) {
            p.Rerolled=miss;
            assert(p.Failure(dice)!=miss);
            assert((p.Failure(dice)<0)==(crits==7));
        } else assert(crits==8);
        assert(Ward(dice)==(damage>0));
        int total=0;
        for (auto& d:dice) { assert(d.Damage>=0); total+=d.Damage; }
        assert(total==(damage?damage-1:0));
    }
    Pool flow;
    std::vector<Face> dice={{true,true,2}};
    for (int i=0;i<2;++i) {
        assert(flow.NextCritical(dice));
        ++flow.Added;
        dice.push_back({true,true,2});
    }
    assert(!flow.NextCritical(dice));
    Pool passed;
    assert(passed.NextCritical(dice));
    assert(passed.NextCritical(dice) && passed.Added==0);
    std::vector<Face> misses(3,{false,false,0});
    passed.Rerolled=1;
    assert(passed.NextFailure(misses)==0);
    assert(passed.NextFailure(misses)==2);
    assert(passed.NextFailure(misses)==-1);
    misses.push_back({false,false,0});
    assert(passed.NextFailure(misses)==3);
    std::cout<<"Clash checks passed: 64 declaration states, 256 pools, recursive cap and pass\n";
}
