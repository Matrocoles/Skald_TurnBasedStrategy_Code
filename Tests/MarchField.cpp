#include "../Source/Skald/LivingRoute.h"
#include "../Source/Skald/MarchField.h"
#include <cassert>
#include <random>
#include <iostream>

namespace {
struct Cell {
    int X,Y;
    bool operator==(Cell b) const {return X==b.X && Y==b.Y;}
};
constexpr int W=9, Count=W*W;
Cell at(int n) { return {n%W,n/W}; }
int index(Cell c) {return c.Y*W+c.X;}
enum Ground { Normal, Rough, Friendly, Contact, Rock };
using Table=SkaldMarch::Field<Cell>;

struct Board {
    Ground cells[Count]{};
    int searches=0;
    int run(bool pendant,Table* capture,int target,std::vector<Cell>& route) {
        ++searches;
        int cost=-1;
        Cell prev[Count]{};
        auto expand=[&](Cell source,auto candidate,auto relax) {
            if(cells[index(source)]==Contact) return;
            for(Cell d: {Cell{1,0},{-1,0},{0,1},{0,-1}}) {
                Cell to{source.X+d.X,source.Y+d.Y};
                if(to.X<0 || to.Y<0 || to.X>=W || to.Y>=W || !candidate(to)) continue;
                Ground g=cells[index(to)];
                if(g==Rock) continue;
                if(relax(to,(!pendant && g==Rough)?2:1)) {
                    prev[index(to)]=source;
                    if(capture) capture->Improve(to,source);
                }
            }
        };
        SkaldRoute::Search(at(40),7,expand,[&](Cell to,int spent) {
            if(index(to)==40 || cells[index(to)]==Friendly) return false;
            if(capture) capture->Allow(to,spent);
            if(index(to)!=target) return false;
            cost=spent;
            for(Cell c=to;index(c)!=40;c=prev[index(c)]) route.push_back(c);
            route.push_back(at(40));
            std::reverse(route.begin(),route.end());
            return true;
        });
        return cost;
    }
};
}
int main() {
    std::mt19937 rng(310);
    int checks=0, assisted=0,reachable=0;
    for(int trial=0;trial<500;++trial) {
        Board b;
        for(auto& g:b.cells) g=Ground(rng()%5);
        b.cells[40]=Normal;
        const bool ready=(trial%2)==1;
        SkaldMarch::Options<Cell> cached;
        std::vector<Cell> empty;
        b.run(false,&cached.ordinary,-1,empty);
        if(ready) b.run(true,&cached.pendant,-1,empty);
        const int builds=b.searches;
        for(int i=0;i<Count;++i) {
            std::vector<Cell> path,expected;
            bool used=false;
            const auto* tree=cached.Select(at(i),used);
            assert(b.searches==builds);
            Board reference=b;
            int cost=reference.run(false,nullptr,i,expected);
            bool need=cost<0 && ready;
            if(need) cost=reference.run(true,nullptr,i,expected);
            ++checks;
            assert(bool(tree)==(cost>=0));
            assert(used==(need && cost>=0));
            if(!tree) continue;
            ++reachable;
            if(used) ++assisted;
            assert(tree->Cost(at(i))==cost);
            assert(tree->Trace(at(40),at(i),[&](Cell c){path.push_back(c);}));
            assert(path==expected);
        }
    }
    assert(assisted>0);
    Table corrupt;
    corrupt.Improve(at(2),at(1));
    corrupt.Allow(at(2),2);
    auto fail=[](Cell){assert(false);};
    assert(!corrupt.Trace(at(0),at(2),fail));
    corrupt.Improve(at(1),at(2));
    assert(!corrupt.Trace(at(0),at(2),fail));
    std::cout<<checks<<" comparisons, "<<reachable<<" legal, "<<assisted<<" pendant-only\n";
}
