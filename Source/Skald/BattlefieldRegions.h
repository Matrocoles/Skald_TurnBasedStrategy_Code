#pragma once
#include <algorithm>
#include <vector>

namespace SkaldField {
struct Area {
    int Left=0, Right=0;
    int Capacity() const { return std::min(Left,Right); }
};
struct Regions {
    int Width=0;
    std::vector<int> Labels;
    std::vector<Area> Areas;
    int Selected=-1;
    bool Preferred(int i) const {
        return Selected>=0 && i>=0 && i<int(Labels.size()) && Labels[i]==Selected;
    }
};

// Conservative static graph of reversible steps between legal rest positions.
template<class Cross>
Regions Survey(int width,const std::vector<unsigned char>& cells,Cross cross, std::vector<int>* links=nullptr) {
    Regions out;
    const int count=int(cells.size());
    if (links) links->assign(count,0);
    if (width<2 || !count || count%width) return out;
    out.Width=width;
    out.Labels.assign(count,-1);
    std::vector<int> queue;
    for (int i=0;i<count;++i) {
        if (!cells[i] || out.Labels[i]>=0) continue;
        const int label=int(out.Areas.size());
        Area area;
        queue.clear();
        queue.push_back(i);
        out.Labels[i]=label;
        for (int k=0;k<int(queue.size());++k) {
            const int a=queue[k], x=a%width;
            if (x<width/2) ++area.Left;
            if (x>=width-width/2) ++area.Right;
            for (int y=-1;y<=1;++y) for (int dx=-1;dx<=1;++dx) {
                if ((!dx && !y) || x+dx<0 || x+dx>=width) continue;
                const int b=a+y*width+dx;
                if (b<0 || b>=count || !cells[b]) continue;
                // A diagnostic pass needs all links, including non-tree edges.
                if (out.Labels[b]>=0 && (!links || a>b)) continue;
                if (dx && y && (!cells[a+dx] || !cells[a+y*width])) continue;
                if (!cross(a,b) || !cross(b,a)) continue;
                if (links) {
                    const int bit=(y+1)*3+dx+1;
                    (*links)[a]|=1<<bit;
                    (*links)[b]|=1<<(8-bit);
                }
                if (out.Labels[b]>=0) continue;
                out.Labels[b]=label;
                queue.push_back(b);
            }
        }
        out.Areas.push_back(area);
    }
    return out;
}

// Require all base sizes to share an anchor, favoring balanced half-board capacity.
inline int Select(std::vector<Regions>& fields) {
    if (fields.empty()) return -1;
    const int count=int(fields.front().Labels.size());
    for (auto& field:fields) field.Selected=-1;
    for (const auto& field:fields)
        if (int(field.Labels.size())!=count || field.Width!=fields.front().Width) return -1;
    int best=-1, bestCapacity=0;
    for (int i=0;i<count;++i) {
        int capacity=count;
        for (const auto& field:fields) {
            const int id=field.Labels[i];
            if (id<0) {capacity=0; break;}
            capacity=std::min(capacity,field.Areas[id].Capacity());
        }
        if (capacity>bestCapacity) {best=i;bestCapacity=capacity;}
    }
    if (best>=0) for (auto& field:fields) field.Selected=field.Labels[best];
    return best;
}
}
