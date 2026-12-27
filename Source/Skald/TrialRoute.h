#pragma once
#include <algorithm>
#include <functional>
#include <queue>
#include <utility>
#include <vector>

namespace SkaldTrial {
struct Node {
    bool Transit=false, Stop=false, Attack=false, Contact=false;
};
struct Plan {
    int Destination=-1, Goals=0, Accessible=0, Checked=0;
    long long Before=-1, After=-1;
};

// Reverse distance to any attack position and forward distance this action.
// Occupied allied anchors may connect edges but never end a move.
template<class CostFn, class VerifyFn>
Plan Choose(int width,int start,int budget,const std::vector<Node>& cells,CostFn cost,VerifyFn acceptCell) {
    Plan plan;
    const int count=static_cast<int>(cells.size());
    if (width<=0 || start<0 || start>=count || count%width || budget<=0) return plan;
    using Item=std::pair<long long,int>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> queue;
    std::vector<long long> remaining(count,-1), spent(count,-1);
    for (int i=0;i<count;++i) {
        if (!cells[i].Stop || !cells[i].Attack) continue;
        ++plan.Goals;
        remaining[i]=0;
        queue.emplace(0,i);
    }
    auto flood=[&](bool reverse, std::vector<long long>& distance) {
        while (!queue.empty()) {
            const auto [d,i]=queue.top();
            queue.pop();
            if (d!=distance[i]) continue;
            for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx) {
                if ((!dx && !dy) || i%width+dx<0 || i%width+dx>=width) continue;
                const int j=i+dy*width+dx;
                if (j<0 || j>=count || !cells[j].Transit) continue;
                const int from=reverse ? j : i, to=reverse ? i : j;
                if (cells[from].Contact) continue;
                const int step=cost(from,to);
                if (step<=0 || step>budget || (!reverse && d+step>budget)) continue;
                if (distance[j]>=0 && distance[j]<=d+step) continue;
                distance[j]=d+step;
                queue.emplace(d+step,j);
            }
        }
    };
    flood(true,remaining);
    plan.Before=remaining[start];
    if (plan.Before<=0) return plan;
    spent[start]=0;
    queue.emplace(0,start);
    flood(false,spent);
    std::vector<int> candidates;
    for (int i=0;i<count;++i) {
        if (spent[i]<=0 || !cells[i].Stop) continue;
        ++plan.Accessible;
        if (remaining[i]>=0 && remaining[i]<plan.Before) candidates.push_back(i);
    }
    std::sort(candidates.begin(),candidates.end(),[&](int a,int b) {
        if (remaining[a]!=remaining[b]) return remaining[a]<remaining[b];
        if (spent[a]!=spent[b]) return spent[a]<spent[b];
        return a<b;
    });
    for (int i:candidates) {
        ++plan.Checked;
        if (!acceptCell(i)) continue;
        plan.Destination=i;
        plan.After=remaining[i];
        break;
    }
    return plan;
}
}
