#include "../Source/Skald/CampaignFate.h"
#include "../Source/Skald/CampaignArtifacts.h"
#include "../Source/Skald/CampaignSea.h"
#include <cassert>
#include <vector>
#include <random>
#include <iostream>
struct Entry { bool bFateBonus=false; };
int main() {
    using namespace SkaldFate;
    std::mt19937 Rng(102);
    auto Pick=[&](int N){ return std::uniform_int_distribution<int>(0,N-1)(Rng); };
    for (int Trial=0; Trial<100; ++Trial) {
        std::vector<int> Seen;
        for (int I=0; I<90; ++I) {
            auto Saved=Seen;
            auto Copy=Rng;
            int Card=Draw(Seen,I,Pick);
            Rng=Copy;
            assert(Draw(Saved,I,Pick)==Card);
            Seen.push_back(Card);
            assert(Valid(Seen));
        }
    }
    assert(!Valid(std::vector<int>{0}) && !Valid(std::vector<int>{31}));
    assert(!Valid(std::vector<int>{7,7}));
    std::vector<int> Deck;
    for (int I=1; I<=30; ++I) Deck.push_back(I);
    assert(Draw(Deck,30,Pick,30)==30);
    Deck.push_back(30);
    assert(Valid(Deck) && Draw(Deck,31,Pick,30)!=30);
    for (int C=0; C<=30; ++C) {
        for (auto Kind : {Order::Build,Order::Ladders,Order::Search,Order::Move}) {
            const bool Extra=C==29 || (C==13 && (Kind==Order::Build || Kind==Order::Ladders)) ||
                (C==18 && Kind==Order::Ladders) || (C==26 && Kind==Order::Search) ||
                (C==14 && Kind==Order::Move);
            std::vector<Entry> Orders(3);
            assert(Remaining(C,Orders,Kind)==int(Extra));
            if (Extra) {
                Orders.insert(Orders.begin(),{true});
                assert(Remaining(C,Orders,Order::Any)==0);
                assert(Remaining(C,Orders,Kind)==0);
            }
        }
    }
    assert(Income(5,1,false)==0 && Income(5,4,false)==2);
    assert(Income(11,3,true)==5 && Income(11,3,false)==3);
    assert(Income(4,0,false)==2 && Income(15,3,false)==6);
    assert(Loyalty(7)==-1 && Loyalty(8)==1 && Loyalty(10)==0);
    for (int D=1; D<=10; ++D) {
        assert(SkaldSea::Loss(D,10,true)==SkaldSea::Loss(D,10)+1);
        assert(SkaldSea::Loss(D,1,true)==1 && SkaldSea::Loss(D,10,false,true)==0);
    }
    assert(SkaldRelics::Value(1023,true)==46);
    for (int D=1; D<=4; ++D) for (bool Bonus : {true,false}) {
        auto R=SkaldRelics::Search(0,[D](int S){ return S==4 ? D : 1; },Bonus);
        assert((R.Index>=0)==(D==4 || (Bonus && D==3)));
    }
    std::cout<<"Campaign Fate tests passed\n";
}
