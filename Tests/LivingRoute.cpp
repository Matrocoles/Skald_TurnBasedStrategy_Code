#include "../Source/Skald/LivingRoute.h"
#include "../Source/Skald/PlaytestPolicy.h"
#include <cassert>
#include <random>
#include <climits>
struct Cell { int X,Y; };
int main() {
    for(int mask=0;mask<16;++mask)
        assert(SkaldPlaytest::DevelopmentDefault(mask&1,mask&2,mask&4,mask&8)==(mask==1));

    using SkaldRoute::Clips;
    assert(!Clips(-3,2,6,0,1,1)); // exact tangent
    assert(Clips(-3,1.99,6,0,1,1));
    assert(Clips(1,2.2,1.2,-1.2,1,1)); // both endpoints clear
    assert(!Clips(1,2.5,1.5,-1.5,1,1));
    assert(Clips(0,-4,0,8,2,1));
    assert(Clips(.25,.25,0,0,1,1));
    assert(!Clips(3,0,0,0,1,1));
    // Compare directed terrain graphs against exhaustive cost relaxation.
    // A terminal contact may be reached but cannot be expanded.
    std::mt19937 rng(300);
    for(int trial=0;trial<1200;++trial) {
        constexpr int N=25;
        int edges[N][N]={},best[N],actual[N],prev[N]={};
        const int budget=1+rng()%18, contact=1+rng()%(N-1);
        for(int i=0;i<N;i++) {
            best[i]=actual[i]=INT_MAX;
            for(int j=0;j<N;j++)
                if(i!=j && rng()%6==0) edges[i][j]=1+rng()%8;
        }
        best[0]=0;
        for(int k=0;k<N;k++)
            for(int i=0;i<N;i++) if(i!=contact && best[i]<=budget)
                for(int j=0;j<N;j++) if(edges[i][j] && best[i]+edges[i][j]<=budget)
                    best[j]=std::min(best[j],best[i]+edges[i][j]);
        auto expand=[&](Cell cell,auto candidate,auto relax) {
            int i=cell.Y*5+cell.X;
            if(i==contact) return;
            for(int j=0;j<N;j++)
                if(candidate(Cell{j%5,j/5}) && relax(Cell{j%5,j/5},edges[i][j])) prev[j]=i;
            assert(!relax(Cell{0,0},INT_MAX));
        };
        SkaldRoute::Search(Cell{0,0},budget,expand,[&](Cell cell,int cost){
            int i=cell.Y*5+cell.X;
            assert(actual[i]==INT_MAX);
            actual[i]=cost;
            return false;
        });
        for(int target=0;target<N;target++) {
            assert(best[target]==actual[target]);
            bool found=SkaldRoute::Search(Cell{0,0},budget,expand,[&](Cell cell,int cost){
                if(cell.Y*5+cell.X!=target) return false;
                assert(cost==best[target]);
                int sum=0;
                for(int i=target;i;i=prev[i]) {
                    assert(prev[i]!=contact && edges[prev[i]][i]>0);
                    sum+=edges[prev[i]][i];
                    assert(sum<=budget);
                }
                assert(sum==cost);
                return true;
            });
            assert(found==(best[target]!=INT_MAX));
        }
    }
    assert(SkaldRoute::Seconds(0,600)==0 && SkaldRoute::Seconds(100,0)==0);
    assert(SkaldRoute::Seconds(125,600)<.2f && SkaldRoute::Seconds(2000,600)==.82f);
    assert(SkaldRoute::Ease(0)==0 && SkaldRoute::Ease(1)==1);
    for(int i=1;i<=1000;++i)
        assert(SkaldRoute::Ease(i*.001f)>=SkaldRoute::Ease((i-1)*.001f));
}
