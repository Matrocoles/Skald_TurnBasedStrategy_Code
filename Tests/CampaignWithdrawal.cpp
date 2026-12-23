#include "../Source/Skald/CampaignWithdrawal.h"
#include "../Source/Skald/CampaignSea.h"
#include "../Source/Skald/CampaignWarband.h"
#include <cassert>
#include <climits>
#include <iostream>
int main() {
    using namespace SkaldExit;
    static_assert(Allowed(true,false,true,false,false,true,false,true,1));
    static_assert(!Allowed(false,false,true,false,false,true,false,true,1));
    static_assert(Allowed(false,true,true,false,false,true,false,true,1));
    static_assert(!Allowed(false,true,true,true,false,true,false,true,1));
    static_assert(!Allowed(true,true,false,false,false,true,false,true,1));
    static_assert(!Allowed(false,false,false,false,true,true,false,true,1));
    static_assert(!Allowed(true,false,false,false,false,true,true,true,2));
    static_assert(!Allowed(true,false,false,false,false,true,false,false,2));
    static_assert(!Allowed(true,false,false,false,false,true,false,true,0));
    static_assert(!Allowed(true,false,false,false,false,false,false,true,2));
    static_assert(!Fits(INT_MAX,1,INT_MAX) && !Fits(0,0,10) && !Fits(1,-1,5));
    static_assert(Losses(12,4,5)==3 && Losses(12,0,12)==0 && Losses(12,4,9)==-1);
    for (int x=-1;x<=19;++x) for (int y=-1;y<=11;++y) {
        const bool horizontal=(y==0 || y==10) && x>=0 && x<19;
        const bool vertical=(x==0 || x==18) && y>=0 && y<11;
        assert(Edge(x,y,19,11)==(horizontal||vertical));
    }
    for (int n=1;n<=120;++n) {
        for(int spent=0;spent<=n;++spent) for(int cost=1;cost<=5;++cost)
            assert(Fits(cost,spent,n)==(spent+cost<=n));
        for (int held=0;held<=n;++held) for(int out=0;out<=n-held;++out)
            assert(Losses(n,held,out)+held+out==n);
        SkaldWorks::Stock cargo;
        cargo.Qty[SkaldWorks::Boat]=6;
        cargo.Qty[SkaldWorks::Ladders]=3;
        cargo.Qty[SkaldWorks::Ram]=2;
        const auto before=cargo;
        const auto fleet=SkaldSea::ReturnCargo(cargo,n);
        assert(fleet.Fits(n) && fleet.Qty[SkaldWorks::Boat]>=SkaldSea::Required(n));
        for(int k=0;k<SkaldWorks::Count;++k)
            assert(fleet.Qty[k]+cargo.Qty[k]==before.Qty[k] && cargo.Qty[k]>=0);
    }
    struct Unit {int Site,Cost,HP; bool bHold;};
    std::vector<Unit> army{{3,4,1,false},{3,1,0,false},{4,5,3,false}};
    assert(SkaldMarch::ReserveFor(army,3,4,1)==1);
    assert(SkaldMarch::ReserveFor(army,3,5,1)==0);
    assert(SkaldMarch::ReserveFor(army,3,12,10)==2);
    std::vector<int> order;
    assert(SkaldMarch::Select(army,3,4,0,order)==4);
    assert(SkaldMarch::Select(army,3,5,0,order)==0);
    SkaldWorks::Stock one;
    one.Qty[SkaldWorks::Boat]=1;
    assert(!SkaldSea::CanReturn(one,21));
    assert(SkaldSea::ReturnCargo(one,21).Qty[SkaldWorks::Boat]==0 && one.Qty[SkaldWorks::Boat]==1);
    std::cout<<"Withdrawal, losses and fleet conservation passed\n";
}
