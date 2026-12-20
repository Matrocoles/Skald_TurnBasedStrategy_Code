#include "../Source/Skald/CampaignRevolt.h"
#include <cassert>
#include <climits>
#include <iostream>
#include <vector>

struct State { bool bNeutral, bNewNeutral; };
template<class T> struct List : std::vector<T> {
    int Num() const { return static_cast<int>(this->size()); }
    void Init(T x, int n) { this->assign(n,x); }
    void Add(T x) { this->push_back(x); }
};
struct Fighter { struct { int ArmyCost; } Stats; };

int main() {
    using namespace SkaldRevolt;
    for (int points=1; points<=40; ++points) {
        assert(Strength(points)==(points+1)/2);
        for (int flags=0; flags<8; ++flags) {
            int adj = Modifier(points, flags&1, flags&2, flags&4);
            for (int die=1; die<=6; ++die) {
                int threshold=2;
                if (points<4) ++threshold;
                if (points>5) --threshold;
                if (flags&1) --threshold;
                if (flags&2) ++threshold;
                if (flags&4) --threshold;
                assert(Rises(die,adj)==(die<=threshold));
            }
        }
    }
    assert(Strength(INT_MAX)==INT_MAX/2+1);
    assert(Rises(1,-2) && !Rises(6,3));
    assert(!Rises(2,Modifier(4,true,false,false)));
    assert(Rises(2,Modifier(4,false,false,false)));
    assert(Exempt(true,7,1,7,2));
    assert(!Exempt(false,7,1,7,2) && !Exempt(true,7,1,8,2));
    assert(!Exempt(true,7,1,7,3) && !Exempt(true,7,0,7,1));
    for (int i=1; i<=6; ++i) {
        assert(Battlefield(true,i)==Board::Town);
        assert(int(Battlefield(false,i))==(i<=2 ? 0 : i<=4 ? 1 : i-3));
    }
    assert(Resolve(2,0).Neutral && Resolve(2,0).Remaining==2);
    assert(Resolve(0,0).Neutral && Resolve(0,0).Remaining==0);
    assert(!Resolve(0,7).Neutral && Resolve(0,7).Remaining==7);
    State neutral{true,true};
    int units=0;
    EndNeutralTurn(neutral,units,INT_MAX);
    assert(units==0 && !neutral.bNewNeutral);
    for (int n=1;n<=6;++n) {
        EndNeutralTurn(neutral,units,INT_MAX);
        assert(units==n);
    }
    neutral.bNeutral=false;
    EndNeutralTurn(neutral,units,INT_MAX);
    assert(units==6);
    List<Fighter> defs;
    defs.Add({{4}}); defs.Add({{3}});
    List<int> selected;
    assert(!FullRoster(defs,5,selected) && selected.empty());
    assert(FullRoster(defs,6,selected) && selected.size()==2 && selected[0]==1 && selected[1]==1);
    std::cout << "Revolts: 1920 check combinations, recapture, boards, growth and roster checks passed.\n";
}
