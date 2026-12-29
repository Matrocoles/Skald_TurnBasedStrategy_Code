#pragma once
#include <algorithm>
#include <array>
#include <functional>
#include <queue>
#include <tuple>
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
Plan Choose(int width,int start,int budget,const std::vector<Node>& cells,CostFn cost,VerifyFn acceptCell,
            bool requireLandings=true) {
    Plan plan;
    const int count=static_cast<int>(cells.size());
    if (width<=0 || start<0 || start>=count || count%width || budget<=0) return plan;
    using Item=std::pair<long long,int>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> queue;
    std::vector<long long> remaining(count,-1), spent(count,-1);
    // Reuse the directed costs already validated against the world. Do not
    // perform additional sweeps or issue preview commands while looking ahead.
    struct Incoming { std::array<std::pair<int,int>,8> steps; int size=0; };
    std::vector<Incoming> incoming;
    if (requireLandings && std::any_of(cells.begin(),cells.end(),[](const Node& n) {
        return n.Transit && !n.Stop;
    })) incoming.resize(count);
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
                if (reverse && !incoming.empty()) {
                    auto& in=incoming[to];
                    in.steps[in.size++]={from,step};
                }
                if (distance[j]>=0 && distance[j]<=d+step) continue;
                distance[j]=d+step;
                queue.emplace(d+step,j);
            }
        }
    };
    flood(true,remaining);
    if (remaining[start]>0 && !incoming.empty()) {
        // A short geometric route through a formation can require stopping on
        // an ally. Track the distance to the next legal landing as well as the
        // total distance. A longer route can reach a landing sooner.
        using Label=std::tuple<long long,int,int>;
        std::priority_queue<Label,std::vector<Label>,std::greater<Label>> open;
        std::vector<long long> feasible(count,-1);
        std::vector<int> shortestSpan(count,-1);
        for (int i=0;i<count;++i) if (remaining[i]==0) open.emplace(0,0,i);
        while (!open.empty()) {
            const auto [total,span,to]=open.top();
            open.pop();
            // Labels arrive in cost order. Only a shorter uninterrupted span
            // can improve on an earlier label at a transit-only anchor.
            if (shortestSpan[to]>=0 && shortestSpan[to]<=span) continue;
            shortestSpan[to]=span;
            if (cells[to].Stop) feasible[to]=total;
            const auto& in=incoming[to];
            for (int j=0;j<in.size;++j) {
                const auto [from,step]=in.steps[j];
                if (step>budget-span) continue;
                const int nextSpan=cells[from].Stop ? 0 : span+step;
                if (shortestSpan[from]<0 || shortestSpan[from]>nextSpan)
                    open.emplace(total+step,nextSpan,from);
            }
        }
        // If the entire front is temporarily occupied, retain the existing
        // legal approach towards it. Never relax the current move validator.
        if (feasible[start]>=0) remaining.swap(feasible);
    }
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
