#pragma once
#include <map>
#include <vector>
#include <algorithm>

namespace SkaldMarch {
// Local preview data only. A transit anchor can be a parent without being
// an eligible destination (e.g. crossing a friendly fighter).
template<class Cell> class Field {
    struct Less {
        bool operator()(const Cell& a,const Cell& b) const {
            return a.X!=b.X ? a.X<b.X : a.Y<b.Y;
        }
    };
    struct Step { Cell parent; int spent; };
    std::map<Cell,Step,Less> links;
public:
    void Improve(Cell to,Cell from) { links.insert_or_assign(to,Step{from,-1}); }
    void Allow(Cell to,int cost) {
        auto it=links.find(to);
        if (it!=links.end()) it->second.spent=cost;
    }
    int Cost(Cell to) const {
        auto it=links.find(to);
        return it==links.end() ? -1 : it->second.spent;
    }
    template<class Append>
    bool Trace(Cell origin,Cell at,Append append) const {
        if (Cost(at)<0) return false;
        std::vector<Cell> reverse;
        Less less;
        while (less(origin,at) || less(at,origin)) {
            auto it=links.find(at);
            if (it==links.end() || reverse.size()>=links.size()) return false;
            reverse.push_back(at);
            at=it->second.parent;
        }
        append(origin);
        for (auto it=reverse.rbegin();it!=reverse.rend();++it) append(*it);
        return true;
    }
};

template<class Cell> struct Options {
    Field<Cell> ordinary, pendant;
    const Field<Cell>* Select(Cell at,bool& usePendant) const {
        usePendant=false;
        if (ordinary.Cost(at)>=0) return &ordinary;
        if (pendant.Cost(at)<0) return nullptr;
        usePendant=true;
        return &pendant;
    }
};
}
