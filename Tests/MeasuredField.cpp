#include "../Source/Skald/MeasuredField.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace SkaldPrint;
int main()
{
    for(const auto& first:Cards) for(const auto& second:Cards)
    {
        const Base a=Footprint(first.Id), b=Footprint(second.Id);
        assert(!Sweeps(a,b,{a.X+b.X,0},{0,0}));
        assert(Sweeps(a,b,{a.X+b.X-.001,0},{0,0}));
        assert(!Sweeps(a,b,{-100,a.Y+b.Y},{200,0}));
        assert(Sweeps(a,b,{-100,a.Y+b.Y-.001},{200,0}));
        assert(Sweeps(a,b,{-120,-35},{240,70}));
        for(double pitch:{25.,31.25})
        {
            bool approach=false;
            for(int x=0;x<=4;++x) for(int y=0;y<=4;++y)
            {
                Point p{x*pitch,y*pitch};
                if(Sweeps(a,b,p,{0,0})) continue;
                if(Contact(Gap(a,b,p.X,p.Y,0),true)) approach=true;
            }
            assert(approach);
        }
    }
    const Base foot{16,16}, horse{37.5,21};
    assert(Sweeps(foot,foot,{31.25,0},{0,0}));
    assert(!Sweeps(foot,foot,{31.25,31.25},{0,0}));
    assert(Sweeps(horse,foot,{0,35},{0,0}));
    assert(!Sweeps(horse,foot,{0,37},{0,0}));
    assert(Center(0,100,150,2000)==150 && Center(19,100,150,2000)==1850);
    assert(Visibility(0,16)==Sight::Hidden && Visibility(1,16)==Sight::Cover);
    assert(Visibility(8,16)==Sight::Cover && Visibility(9,16)==Sight::Open);
    for(int count:{0,1,2,6,7,10,11,20,21})
    for(int friendly=1;friendly<=6;++friendly) for(int cover=1;cover<=6;++cover)
    {
        std::vector<int> faces;
        const int sides=SelectionDie(count);
        if(sides>count) faces.push_back(sides);
        if(count>1) faces.push_back(count);
        if(count) faces.push_back(friendly);
        int expected=count && friendly<=3 ? count-1 : -1;
        faces.push_back(cover);
        unsigned i=0;
        auto r=ResolveChecks(count,[&](int die){
            int f=faces.at(i++);
            assert(die==(i<=faces.size()-1-(count>0) ? sides:6) && f<=die);
            return f;
        },[&](int actual){assert(actual==expected);return Sight::Cover;});
        assert(i==faces.size() && r.Index==expected && r.Cover==cover && r.Friendly==(count?friendly:0));
        assert(r.StopsAttack()==(cover<4));
    }
    auto no=ResolveChecks(0,[](int){assert(false);return 1;},[](int){return Sight::Open;});
    assert(!no.Cover && !no.Friendly && no.Index==-1);
    int rolled=0;
    const auto concealed=ResolveChecks(1,[&](int sides){assert(sides==6);++rolled;return 1;},
        [](int index){assert(index==0);return Sight::Hidden;});
    assert(rolled==1 && concealed.StopsAttack() && !concealed.Cover);
    std::cout<<"1936 base pairs at two pitches and 324 action sequences passed\n";
}
