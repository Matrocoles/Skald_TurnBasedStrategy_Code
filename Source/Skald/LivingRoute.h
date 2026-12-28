#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <vector>

namespace SkaldRoute {
// Costs are integer movement ticks. Equal costs retain discovery order, so a
// hover, server order and reaction scan agree even on symmetrical detours.
template<class Cell, class Expand, class Visit>
bool Search(Cell start, int limit, Expand expand, Visit visit) {
    struct Less {
        bool operator()(const Cell& a,const Cell& b) const {
            return a.X!=b.X ? a.X<b.X : a.Y<b.Y;
        }
    };
    struct Node {
        Cell at;
        int spent, serial;
        bool operator<(const Node& other) const {
            return spent!=other.spent ? spent>other.spent : serial>other.serial;
        }
    };
    if (limit<0) return false;
    std::priority_queue<Node> open;
    std::map<Cell,int,Less> best;
    int serial=0;
    best.emplace(start,0);
    open.push({start,0,serial++});
    while (!open.empty()) {
        const Node n=open.top();
        open.pop();
        if (best.find(n.at)->second!=n.spent) continue;
        if (visit(n.at,n.spent)) return true;
        if (n.spent==limit) continue;
        // Positive edges cannot improve a cheaper or equally priced cell.
        // Skip costly terrain and miniature sweeps on these back edges.
        auto candidate=[&](Cell next) {
            const auto it=best.find(next);
            return it==best.end() || it->second>n.spent;
        };
        expand(n.at,candidate,[&](Cell next,int cost) {
            if (cost<=0 || cost>limit-n.spent) return false;
            const int total=n.spent+cost;
            auto it=best.emplace(next,total);
            if (!it.second && it.first->second<=total) return false;
            it.first->second=total;
            open.push({next,total,serial++});
            return true;
        });
    }
    return false;
}

// Unit disk versus a blocked rectangle. Coordinates are divided by the
// moving ellipse radii. The nearest pair occurs at an endpoint, a rectangle
// corner, or a crossing of one of its sides. Tangent bases are legal.
inline bool Clips(double x,double y,double dx,double dy,double hx,double hy) {
    constexpr double threshold=1.-1.e-8;
    auto inside=[=](double u,double v) {
        const double a=std::max(0.,std::abs(u)-hx);
        const double b=std::max(0.,std::abs(v)-hy);
        return a*a+b*b<threshold;
    };
    if (inside(x,y) || inside(x+dx,y+dy)) return true;
    const double squared=dx*dx+dy*dy;
    if (squared==0.) return false;
    for (double i:{-hx,hx}) {
        if (dx!=0.) {
            const double t=(i-x)/dx;
            if (t>0. && t<1. && inside(i,y+t*dy)) return true;
        }
        for (double j:{-hy,hy}) {
            const double t=((i-x)*dx+(j-y)*dy)/squared;
            if (t>0. && t<1. && inside(x+t*dx,y+t*dy)) return true;
        }
    }
    for (double j:{-hy,hy}) if (dy!=0.) {
        const double t=(j-y)/dy;
        if (t>0. && t<1. && inside(x+t*dx,j)) return true;
    }
    return false;
}

// Speed is cosmetic. The route, costs and interrupt anchors stay unchanged.
inline float Seconds(float distance,float speed) {
    return speed>0.f && distance>0.f ? std::clamp(distance/(1.65f*speed),.12f,.82f) : 0.f;
}
inline float Ease(float t) {
    t=std::clamp(t,0.f,1.f);
    return t + .55f*t*(1.f-t)*(2.f*t-1.f);
}
}
