#include "../Source/Skald/BattlefieldRegions.h"
#include "../Source/Skald/PlaytestPolicy.h"
#include <cassert>
#include <cstdlib>
#include <random>
int main() {
    using namespace SkaldField;
    for (int flags=0;flags<64;++flags)
        assert(SkaldPlaytest::AutoEnable(flags&1,flags&2,flags&4,flags&8,flags&16,flags&32)==(flags==33));
    auto open=[](int,int){return true;};
    auto infantry=Survey(5,{1,0,1,1,1, 0,1,1,1,1, 1,1,1,1,1},open);
    std::vector<Regions> fields{infantry};
    assert(Select(fields)>0 && !fields[0].Preferred(0) && fields[0].Preferred(14));
    fields={Survey(4,{1,1,0,0, 0,0,1,1},open)};
    assert(Select(fields)==-1); // cannot cut corners or wrap across rows
    fields={Survey(4,{1,1,1,1},[](int a,int b){return !(a==2 && b==1);})};
    assert(Select(fields)==-1); // asymmetric height transition
    fields={Survey(5,{1,1,1,1,1, 0,0,0,0,0, 1,1,1,1,1},open),
            Survey(5,{0,0,0,0,0, 0,0,0,0,0, 1,1,1,1,1},open)};
    assert(Select(fields)==10 && !fields[0].Preferred(0));
    fields[0]=Survey(5,{1,1,1,1,1, 0,0,0,0,0, 0,0,0,0,0},open);
    assert(Select(fields)==-1 && !fields[1].Preferred(10));
    fields={Survey(5,{1,1,1,1,1, 0,0,0,0,0, 1,1,1,1,1, 1,1,1,1,1},open)};
    assert(Select(fields)==10);
    std::mt19937 rng(852);
    for (int run=0;run<1000;++run) {
        std::vector<unsigned char> cells(36);
        for (auto& c:cells) c=rng()%3!=0;
        fields={Survey(6,cells,open)};
        int pivot=Select(fields);
        // Four-direction flood is an independent connectivity reference
        // because each permitted diagonal also has a two-step detour.
        for (int i=0;i<36;++i) if (cells[i]) {
            bool seen[36]={};
            seen[i]=true;
            for (int k=0;k<36;++k) for (int a=0;a<36;++a) if (seen[a])
                for (int b:{a+1,a-1,a+6,a-6})
                    if (b>=0 && b<36 && cells[b] && std::abs(a%6-b%6)<=1) seen[b]=true;
            for (int b=0;b<36;++b)
                assert(seen[b]==(fields[0].Labels[i]==fields[0].Labels[b]));
        }
        if (pivot>=0) assert(fields[0].Areas[fields[0].Selected].Capacity()>0);
    }
}
