#include "../Source/Skald/BattlefieldRegions.h"
#include <cassert>
#include <random>

int main() {
    std::mt19937 random(322);
    for (int trial=0;trial<1000;++trial) {
        const int width=2+int(random()%12), n=width*(2+int(random()%10));
        std::vector<unsigned char> freeCells(n);
        for (auto& cell:freeCells) cell=random()%4!=0;
        auto pass=[trial](int a,int b){return (trial+3*a+5*b)%13!=0;};
        std::vector<int> links;
        const auto plain=SkaldField::Survey(width,freeCells,pass);
        const auto detailed=SkaldField::Survey(width,freeCells,pass,&links);
        assert(detailed.Labels==plain.Labels);
        for (int a=0;a<n;++a) {
            int mask=0;
            for (int b=0;b<n;++b) {
                const int dx=b%width-a%width, dy=b/width-a/width;
                if (a==b || dx<-1 || dx>1 || dy<-1 || dy>1) continue;
                if (!freeCells[a] || !freeCells[b] || !pass(a,b) || !pass(b,a)) continue;
                if (!freeCells[b/width*width+a%width] || !freeCells[a/width*width+b%width]) continue;
                mask|=1<<(4+3*dy+dx);
            }
            assert(links[a]==mask);
        }
    }
}
