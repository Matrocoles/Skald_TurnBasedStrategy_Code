#include "../Source/Skald/CampaignSea.h"
#include <cassert>
#include <cstdio>
#include <climits>
int main() {
    using namespace SkaldSea;
    using namespace SkaldTotalWar;
    int Ocean=0, Sea=0, Land=0;
    for (auto Link : Links) {
        auto A=Cards[Link.A].Name, B=Cards[Link.B].Name;
        auto Kind=Classify(A,B);
        assert(Kind==Classify(B,A));
        if (Link.Kind==ERoute::Ocean) { assert(Kind==Route::Ocean); ++Ocean; }
        else if (Link.Kind==ERoute::Sea) { assert(Kind==Route::Passage); ++Sea; }
        else { assert(Kind==Route::Inland); ++Land; }
    }
    assert(Ocean==1 && Sea==10 && Land==73);
    assert(Classify("Frayton","Killbrooke")==Route::Ocean);
    assert(Classify("Sunder Isle","Forgotten Coast")==Route::Passage);
    assert(Required(INT_MAX)==107374183);
    for (int P=1;P<=120;++P) {
        for (int B=0;B<=8;++B) {
            assert(Immediate(Route::Passage,P,B)==(P<=20*B));
            assert(!Immediate(Route::Ocean,P,B));
            assert(Immediate(Route::Inland,P,B));
        }
        for (int D=1;D<=10;++D) {
            int Expected[]={0,4,4,3,3,2,2,1,1,0,0};
            int Lost=Loss(D,P);
            assert(Lost==(P<Expected[D]?P:Expected[D]));
            assert(Loss(D,P,true)==(Lost<P?Lost+1:Lost));
            assert(!Loss(D,P,false,true));
            SkaldWorks::Stock Hold;
            Hold.Qty[SkaldWorks::Boat]=Required(P);
            if (P>1) Hold.Qty[SkaldWorks::Single]=1;
            Hold.Qty[SkaldWorks::Tower]=P-Required(P)-(P>1);
            auto Kept=Salvage(Hold,P-Lost);
            assert(Kept.Fits(P-Lost));
            assert(Kept.Qty[SkaldWorks::Boat]>=Required(P-Lost));
            if (P-Lost>=20) assert(Kept.CanAssault(P-Lost));
            for (int I=0;I<SkaldWorks::Count;++I) assert(Kept.Qty[I]<=Hold.Qty[I]);
        }
    }
    std::puts("84 routes, 1080 capacity cases and 1200 attrition/escort cases passed");
}
