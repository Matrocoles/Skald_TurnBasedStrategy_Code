#include "../Source/Skald/BattlefieldFoundation.h"
#include "../Source/Skald/BattlefieldRegions.h"
#include "../Source/Skald/PrintedCombat.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <random>

int main() {
    using namespace SkaldFoundation;
    assert(!Size(-1,1) && !Size(0,2) && !Size(8193,1) && !Size(2147483647,2));
    std::vector<unsigned char> bytes(Size(48,48));
    assert(bytes.size()==11520);
    for(int i=0;i<2304;++i) {
        const float z=(i-1177)*.2719f;
        Pack(bytes.data()+i*Stride,z,static_cast<unsigned char>(i%32));
        assert(Height(bytes.data()+i*Stride)==z && bytes[i*Stride+4]==i%32);
    }
    assert(Valid(bytes.data(),11520,48,48));
    assert(!Valid(bytes.data(),11519,48,48));
    Pack(bytes.data(),std::numeric_limits<float>::quiet_NaN(),0);
    assert(!Valid(bytes.data(),11520,48,48));
    Pack(bytes.data(),0,Ground);
    assert(Valid(bytes.data(),11520,48,48) && !(bytes[4]&Rough));
    Pack(bytes.data(),0,Ground|Rough);
    assert(Valid(bytes.data(),11520,48,48) && (bytes[4]&Ground));
    Pack(bytes.data(),0,32);
    assert(!Valid(bytes.data(),11520,48,48));
    // Near-threshold guest sample must be replaced, never accepted via epsilon.
    assert(124.09f<=125.f);
    Pack(bytes.data(),125.09f,Scenery);
    assert(Height(bytes.data())>125.f);
    // Synthetic Forest Camp-shaped island. Preserve all 13 stands. Prove
    // a genuine accessible grade, not a larger movement budget, connects it.
    std::vector<unsigned char> floor(2304,1);
    std::vector<float> z(2304);
    for(int y=24;y<=28;++y)
        for(int x=y<26?45:y<28?44:43;x<=(y<28?46:45);++x) z[48*y+x]=128.69f;
    auto grade=[&](int a,int b){return std::abs(z[a]-z[b])<=125.f;};
    const auto shelf=SkaldField::Survey(48,floor,grade);
    const int defender=26*48+47, goal=25*48+46;
    assert(shelf.Labels[goal]!=shelf.Labels[defender]);
    assert(std::count(shelf.Labels.begin(),shelf.Labels.end(),shelf.Labels[goal])==13);
    z[24*48+46]=64.f;
    const auto bridge=SkaldField::Survey(48,floor,grade);
    assert(bridge.Labels[goal]==bridge.Labels[defender]);

    std::mt19937 rng(321);
    int tested=0, skipped=0;
    for(const auto& a:SkaldPrint::Cards) for(const auto& b:SkaldPrint::Cards) {
        const auto A=SkaldPrint::Footprint(a.Id), B=SkaldPrint::Footprint(b.Id);
        const int reach=std::max(a.Primary.Reach,a.Sidearm.Reach);
        for(int n=0;n<48;++n) {
            const double dx=int(rng()%801)-400,dy=int(rng()%801)-400;
            const double gap=SkaldPrint::Gap(A,B,dx,dy,0.);
            for(int inches:{1,reach}) {
                const bool keep=Candidate(dx,dy,std::max(A.X,A.Y),std::max(B.X,B.Y),inches);
                assert(keep || gap>inches+SkaldPrint::Epsilon);
                ++tested;
                if(!keep) ++skipped;
            }
        }
    }
    assert(Candidate(57.4,0,16,16,1));
    assert(tested==44*44*48*2 && skipped>0);
    std::cout<<tested<<" bounds checked, "<<skipped<<" safely excluded on synthetic input\n";
}
