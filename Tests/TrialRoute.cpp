#include <random>
#include <cstdlib>
#include "../Source/Skald/TrialRoute.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

// The captured callbacks are observations, never instructions to the engine.
// Reject diverging query order as well as mismatched final decisions.
static bool ReplayApproach(std::istream& input) {
    std::string version, packed;
    int width,count,start,budget,expected,queries;
    long long before,after;
    if (!(input>>version>>width>>count>>start>>budget>>expected>>before>>after>>queries>>packed)
        || (version!="SKALD1" && version!="SKALD2") || width<1 || count<1 || count>1000000 || count%width
        || start<0 || start>=count || budget<0 || queries<0 || queries>20*count
        || packed.size()!=static_cast<size_t>(count)) return false;
    std::vector<SkaldTrial::Node> nodes;
    for (char c:packed) {
        const auto bits=std::string("0123456789abcdef").find(c);
        if (bits==std::string::npos) return false;
        nodes.push_back({bool(bits&1),bool(bits&2),bool(bits&4),bool(bits&8)});
    }
    bool good=true;
    auto read=[&](int a,int b) {
        int x,y,v;
        if (!good || queries--<=0 || !(input>>x>>y>>v) || x!=a || y!=b || v<0 || (b==-1 && v>1)) {
            good=false;
            return 0;
        }
        return v;
    };
    const auto result=SkaldTrial::Choose(width,start,budget,nodes,read,[&](int i){return read(i,-1)!=0;},version=="SKALD2");
    std::string extra;
    return good && queries==0 && !(input>>extra) && result.Destination==expected &&
        result.Before==before && result.After==after;
}

int main(int argc,char** argv) {
    if (argc>1) {
        for (int i=1;i<argc;++i) {
            std::ifstream file(argv[i]);
            if (!ReplayApproach(file)) {
                std::cerr<<"Missing, corrupt or divergent route "<<argv[i]<<'\n';
                return 1;
            }
            std::cout<<"Reproduced "<<argv[i]<<'\n';
        }
        return 0;
    }
    // Two cells. An affordable attack position fails the movement preview.
    const std::string record="SKALD1 2 2 0 1 -1 1 -1 5\n37\n0 1 1\n1 0 1\n0 1 1\n1 0 1\n1 -1 0\n";
    std::istringstream valid(record), shortFile(record.substr(0,30)), trailing(record+"9");
    assert(ReplayApproach(valid));
    assert(!ReplayApproach(shortFile));
    assert(!ReplayApproach(trailing));

    using namespace SkaldTrial;
    const Node open{true,true,false,false}, ally{true,false,false,false}, goal{true,true,true,true};
    auto step=[](int,int){return 1;};
    auto ok=[](int){return true;};
    // The direct path needs three steps without a landing. Only the longer
    // flank works on a two-step budget. No ally may be used as a destination.
    const std::vector<Node> flank{open,ally,ally,goal, open,{},{},open, open,open,open,open};
    auto axis=[](int a,int b){return std::abs(a-b)==1 || std::abs(a-b)==4 ? 1 : 0;};
    assert(Choose(4,0,2,flank,axis,ok,false).Destination==-1);
    const auto around=Choose(4,0,2,flank,axis,ok);
    assert(around.Before==7 && around.Destination==8 && around.After==5);
    assert(Choose(4,0,3,flank,axis,ok).Destination==3);
    std::vector<Node> line{open,ally,open,open,goal};
    assert(Choose(5,0,1,line,step,ok).Destination==-1);
    assert(Choose(5,0,2,line,step,ok).Destination==2);
    auto retry=Choose(5,0,3,line,step,[](int i){return i!=3;});
    assert(retry.Destination==2 && retry.Checked==2);
    assert(Choose(5,0,4,line,step,ok).Destination==4);
    line[2].Contact=true;
    assert(Choose(5,0,4,line,step,ok).Before==-1);
    line[2]=open;
    auto uphill=[](int a,int b){return a<b ? 2 : 1;};
    assert(Choose(5,0,4,line,uphill,ok).Before==8);
    assert(Choose(5,0,4,line,uphill,ok).Destination==2);
    assert(Choose(5,0,1,line,uphill,ok).Before==-1);
    std::vector<Node> maze{open,{},goal, open,{},open, open,open,open};
    auto cardinal=[](int a,int b){return (a-b==1 || b-a==1 || a-b==3 || b-a==3) ? 1 : 0;};
    auto detour=Choose(3,0,2,maze,cardinal,ok);
    assert(detour.Before==6 && detour.Destination==6);
    maze[3]=goal;
    assert(Choose(3,0,2,maze,cardinal,ok).Destination==3);
    assert(Choose(3,3,2,maze,cardinal,ok).Destination==-1);
    maze[3]={};
    assert(Choose(3,0,3,maze,cardinal,ok).Destination==-1);
    assert(Choose(3,0,1,{open,{},goal},step,ok).Before==-1);
    assert(Choose(3,0,0,maze,step,ok).Destination==-1);
    // Independent all-pairs oracle on directed weighted boards.
    std::mt19937 rng(852);
    for (int trial=0;trial<1000;++trial) {
        constexpr int n=16, inf=1000000;
        const int budget=1+int(rng()%8);
        std::vector<Node> board(n,open);
        for (int i=1;i<n;++i) {
            if (rng()%6==0) board[i]={};
            else if (rng()%7==0) board[i]=ally;
            else if (rng()%5==0) board[i]=goal;
            else if (rng()%8==0) board[i].Contact=true;
        }
        int edge[n][n]={}, dist[n][n]={};
        for (int i=0;i<n;++i) for (int j=0;j<n;++j) {
            dist[i][j]=i==j ? 0 : inf;
            if (i==j || std::abs(i/4-j/4)>1 || std::abs(i%4-j%4)>1) continue;
            edge[i][j]=int(rng()%6);
            if (board[i].Transit && board[j].Transit && !board[i].Contact &&
                edge[i][j]>0 && edge[i][j]<=budget) dist[i][j]=edge[i][j];
        }
        for (int k=0;k<n;++k) for (auto& row:dist) for (int j=0;j<n;++j)
            row[j]=std::min(row[j],row[k]+dist[k][j]);
        auto nearest=[&](int i) {
            int best=inf;
            for (int j=0;j<n;++j) if (board[j].Attack) best=std::min(best,dist[i][j]);
            return best;
        };
        auto permit=[trial](int i){return (i+trial)%4!=0;};
        int expected=-1;
        for (int i=1;i<n;++i) {
            if (!permit(i) || !board[i].Stop || dist[0][i]>budget || nearest(i)>=nearest(0)) continue;
            if (expected<0 || nearest(i)<nearest(expected) ||
                (nearest(i)==nearest(expected) && dist[0][i]<dist[0][expected])) expected=i;
        }
        const auto result=Choose(4,0,budget,board,[&](int i,int j){return edge[i][j];},permit,false);
        assert(result.Destination==expected);
        assert(result.Before==(nearest(0)==inf ? -1 : nearest(0)));
        // Independent action graph: only legal landings can join moves.
        int actions[n][n];
        for (int i=0;i<n;++i) for (int j=0;j<n;++j)
            actions[i][j]=board[i].Stop && board[j].Stop && dist[i][j]<=budget ? dist[i][j] : inf;
        for (int k=0;k<n;++k) for (auto& row:actions) for (int j=0;j<n;++j)
            row[j]=std::min(row[j],row[k]+actions[k][j]);
        auto reachable=[&](int i) {
            int best=inf;
            for (int j=0;j<n;++j) if (board[j].Attack) best=std::min(best,actions[i][j]);
            return best;
        };
        int best=expected;
        if (reachable(0)<inf) {
            best=-1;
            for (int i=1;i<n;++i) {
                if (!permit(i) || dist[0][i]>budget || reachable(i)>=reachable(0)) continue;
                if (best<0 || reachable(i)<reachable(best) ||
                    (reachable(i)==reachable(best) && dist[0][i]<dist[0][best])) best=i;
            }
        }
        const auto landed=Choose(4,0,budget,board,[&](int i,int j){return edge[i][j];},permit);
        assert(landed.Destination==best);
        assert(landed.Before==(reachable(0)<inf ? reachable(0) : result.Before));
    }
}
