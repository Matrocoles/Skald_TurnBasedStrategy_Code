#include "../Source/Skald/CampaignWarband.h"
#include <cassert>
#include <iostream>
#include <random>
#include <climits>
#include <set>
struct Row {int Site, HP, Cost; bool bHold;};
int main() {
    using namespace SkaldMarch;
    static_assert(Recover(7,15,4)==13 && Recover(14,15,10)==15);
    static_assert(Recover(0,15,10)==0 && Recover(1,INT_MAX,10)==INT_MAX);
    static_assert(!Eligible(0,15,true) && !Eligible(7,15,false) && !Eligible(15,15,true));
    static_assert(Eligible(7,15,true) && Recover(1,7,1)==1);
    for (int Max=1; Max<=140; ++Max)
        for (int HP=0; HP<=Max; ++HP)
            for (int D=1; D<=10; ++D)
                assert(Recover(HP,Max,D)==(HP ? std::min(Max,HP+Max*D/10) : 0));
    std::mt19937 Rng(103);
    int Checks=0;
    for (int Trial=0; Trial<1000; ++Trial) {
        std::vector<Row> Army;
        int Total=0;
        for (int I=0; I<9; ++I) {
            Row R{1+int(Rng()%5==0),int(Rng()%8),1+int(Rng()%5),Rng()%5==0};
            Army.push_back(R);
            if (R.Site==1 && R.HP) Total+=R.Cost;
        }
        std::set<int> Amounts;
        for (int Mask=0; Mask<512; ++Mask) {
            int Paid=0;
            for (int I=0; I<9; ++I)
                if ((Mask & (1<<I)) && Army[I].Site==1 && Army[I].HP && !Army[I].bHold)
                    Paid+=Army[I].Cost;
            Amounts.insert(Paid);
        }
        for (int Budget=1; Budget<=46; ++Budget) for (int Reserve : {1,10}) for (bool Exact : {false,true}) {
            std::vector<int> Picks;
            int Got=Select(Army,1,Budget,Reserve,Picks,Exact), Best=0;
            for (int N : Amounts) if (N<=Budget && N<=Total-Reserve && (!Exact || N==Budget)) Best=N;
            assert(Got==Best);
            std::set<int> Unique;
            int Sum=0;
            for (int I : Picks) {
                assert(Unique.insert(I).second && Army[I].Site==1 && Army[I].HP && !Army[I].bHold);
                Sum+=Army[I].Cost;
            }
            assert(Sum==Got);
            ++Checks;
        }
    }
    std::cout<<Checks<<" warband orders verified against exhaustive selection\n";
}
