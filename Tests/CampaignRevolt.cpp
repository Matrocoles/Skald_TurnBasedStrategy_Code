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
    // Compare the assignment with every possible subset for 3,125 five-fighter rosters.
    for (int code=0; code<3125; ++code) {
        List<Fighter> roster;
        int value=code;
        for (int i=0;i<5;++i) { roster.Add({{1+value%5}}); value/=5; }
        bool possible[11]={};
        for (int mask=0;mask<32;++mask) {
            int sum=0;
            for (int i=0;i<5;++i) if (mask & (1<<i)) sum+=roster[i].Stats.ArmyCost;
            if (sum<=10) possible[sum]=true;
        }
        for (int guard=0;guard<=10;++guard) {
            List<int> picks;
            assert(AssignGarrison(roster,guard,picks)==possible[guard]);
            int used=0, cost=0;
            for (int i:picks) {
                assert(i>=0 && i<5 && !(used & (1<<i)));
                used|=1<<i;
                cost+=roster[i].Stats.ArmyCost;
            }
            assert(cost==(possible[guard]?guard:0));
        }
    }
    List<Fighter> defs;
    defs.Add({{4}}); defs.Add({{3}});
    List<int> split;
    assert(!FieldArmy(defs,12,10,split) && split.empty());
    assert(FieldArmy(defs,14,10,split));
    List<int> selected;
    assert(!FullRoster(defs,5,selected) && selected.empty());
    assert(FullRoster(defs,6,selected) && selected.size()==2 && selected[0]==1 && selected[1]==1);
    std::cout << "Revolts: 1920 check combinations, recapture, boards, growth and roster checks passed.\n";
}
