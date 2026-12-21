#include "../Source/Skald/CampaignArtifacts.h"
#include <cassert>
#include <iostream>
#include <vector>

using namespace SkaldRelics;
struct Order {
    int TerritoryID, Points, BeforeArrival=-1, SearchDie=0, Discovery=0;
    struct Manifest { int Artifacts=0; } Cargo{};
};
struct Actions : std::vector<Order> { int Num() const { return static_cast<int>(size()); } };

int main() {
    for (int Seen=0; Seen<=All; ++Seen) {
        assert(Value(Seen)+Value(All^Seen)==36);
        for (int I=0; I<10; ++I) {
            if (Seen & Bit(I)) continue;
            for (int R=1; R<=10; ++R) {
                if ((R<=3)!=(I<3)) continue;
                for (int T=1; T<=(I<3?6:7); ++T) {
                    if ((I<3?(T-1)/2:T+2)!=I) continue;
                    int Calls=0;
                    const auto Hit=Search(Seen,[&](int Sides) {
                        ++Calls;
                        assert(Calls<=3 && Sides==(Calls==1?4:Calls==2?10:I<3?6:10));
                        return Calls==1?4:Calls==2?R:T;
                    });
                    assert(Hit.Index==I && Hit.Rerolls==0 && Calls==3);
                }
            }
        }
    }
    assert(Search(All,[](int){ assert(false); return 1; }).Die==0);
    for (int D=1; D<4; ++D) {
        auto Miss=Search(0,[D](int Sides){assert(Sides==4); return D;});
        assert(Miss.Die==D && Miss.Index==-1 && !Miss.Rarity);
    }
    int N=0;
    const int Rolls[]={4,1,4,8,9,10,1,7};
    auto Final=Search(All^Bit(9),[&](int){assert(N<8); return Rolls[N++];});
    assert(Final.Index==9 && Final.Rerolls==5);
    N=0;
    auto LastMajor=Search(All^Bit(1),[&](int) {
        const int Dice[]={4,10,3,2,6,4};
        assert(N<6);
        return Dice[N++];
    });
    assert(LastMajor.Index==1 && LastMajor.Rerolls==3);
    Actions H;
    auto Test=[&](int Army, int Used=0, bool Capital=false, int Seen=0) {
        return Check(H,1,Army,Capital,Used,Seen);
    };
    assert(Test(4)==Reason::Weak && Test(5,1)==Reason::Ready);
    assert(Test(6,2)==Reason::Spent && Test(6,0,true)==Reason::Capital);
    assert(Test(6,0,false,All)==Reason::Exhausted);
    H.push_back({1,2,3});
    H.push_back({1,2,5});
    assert(Test(7)==Reason::Reinforced);
    H[0].BeforeArrival=4;
    assert(Test(8)==Reason::Ready);
    H.push_back({1,0,-1,2});
    assert(Test(8)==Reason::NoActions && Outgoing(H,1,7)==3);
    H.erase(H.begin(),H.begin()+2);
    assert(Outgoing(H,1,4)==1 && Outgoing(H,1,3)==0 && Outgoing(H,2,4)==4);
    H.push_back({1,0,-1,4,2});
    H.push_back({2,1,6,0,0,{8}});
    assert(Locked(H)==10 && !CanCarry(15,Locked(H),2) && !CanCarry(15,Locked(H),8));
    assert(CanCarry(15,Locked(H),5) && !CanCarry(15,0,16) && !CanCarry(All,0,-1));
    H.clear();
    assert(CanCarry(15,Locked(H),15));
    H.push_back({1,3});
    assert(Test(6)==Reason::Reinforced && Test(7)==Reason::Ready);
    std::cout<<"Artifact pool (1024 masks), rerolls, search and movement passed\n";
}
