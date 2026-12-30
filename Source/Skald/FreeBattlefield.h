#pragma once
#include "MeasuredField.h"
#include "LivingRoute.h"
#include <optional>

// Board-local printed millimetres. No camera, pawn yaw, pitch or cell index.
namespace SkaldFree {
using SkaldPrint::Point;
using SkaldPrint::Base;
constexpr double Inch=25.4, UnitsPerMM=4., Tolerance=1.e-6;
inline Point Add(Point a,Point b) { return {a.X+b.X,a.Y+b.Y}; }
inline Point Sub(Point a,Point b) { return {a.X-b.X,a.Y-b.Y}; }
inline Point Scale(Point a,double k) { return {a.X*k,a.Y*k}; }
inline double Length(Point a) { return std::hypot(a.X,a.Y); }
inline double Distance(Point a,Point b) { return Length(Sub(a,b)); }
inline bool Finite(Point a) { return std::isfinite(a.X) && std::isfinite(a.Y); }

enum class Kind { Wall, Unsupported, Ally, Enemy };
struct Obstacle {
    Kind Type;
    Point Centre;
    Base Radius;
    bool Body() const { return Type==Kind::Ally || Type==Kind::Enemy; }
    bool Crosses(Base moving,Point a,Point v) const {
        const Point p=Sub(a,Centre);
        if (Body()) return SkaldPrint::Sweeps(moving,Radius,p,v);
        return SkaldRoute::Clips(p.X/moving.X,p.Y/moving.Y,v.X/moving.X,v.Y/moving.Y,
                                  Radius.X/moving.X,Radius.Y/moving.Y);
    }
    double Support(Base moving,Point n) const {
        const auto ellipse=[n](Base r){return std::hypot(n.X*r.X,n.Y*r.Y);};
        return ellipse(moving)+(Body()?ellipse(Radius):std::abs(n.X)*Radius.X+std::abs(n.Y)*Radius.Y);
    }
};
struct Route {
    std::vector<Point> Path;
    double MM=0;
    bool Legal() const { return Path.size()>1; }
    // A reaction may stop partway along a legal segment. Preserve the
    // original path prefix, never replace a detour with the endpoint chord.
    bool StopAfter(double distance) {
        if (!Legal() || !(distance>Tolerance && distance<=MM)) return false;
        if (distance==MM) return true;
        double remaining=distance;
        for (size_t i=1;i<Path.size();++i) {
            const double d=Distance(Path[i-1],Path[i]);
            if (remaining<=d) {
                Path[i]=Add(Path[i-1],Scale(Sub(Path[i],Path[i-1]),remaining/d));
                Path.resize(i+1);
                MM=distance;
                return true;
            }
            remaining-=d;
        }
        return false;
    }
};
struct Board {
    Point Half;
    std::vector<Obstacle> Solids;
    // Affine support patch. Non-walkable faces and holes are separate obstacles.
    Point Grade{};
    double Height(Point p) const { return SkaldPrint::Dot(Grade,p); }
    bool Inside(Base b,Point p) const {
        return Finite(p) && b.X>0 && b.Y>0 &&
            std::abs(p.X)+b.X<=Half.X && std::abs(p.Y)+b.Y<=Half.Y;
    }
    bool Clear(Base b,Point a,Point c) const {
        if (!Inside(b,a) || !Inside(b,c)) return false;
        for (const auto& o:Solids) if (o.Crosses(b,a,Sub(c,a))) return false;
        return true;
    }

    // Outer support-line intersections approximate curved arcs, never the
    // collision test. Each edge, including both arbitrary end legs, is swept.
    Route Detour(Base b,Point start,Point end,double limit,int sides) const {
        std::vector<Point> nodes{start,end};
        const double angle=6.283185307179586/sides;
        for (const auto& o:Solids) {
            Point n{1,0};
            double h=o.Support(b,n);
            for (int i=1;i<=sides;++i) {
                const Point m{std::cos(i*angle),std::sin(i*angle)};
                const double k=o.Support(b,m), det=n.X*m.Y-n.Y*m.X;
                const Point v=Add(o.Centre,{(h*m.Y-k*n.Y)/det,(n.X*k-m.X*h)/det});
                n=m;
                h=k;
                if (Distance(start,v)+Distance(v,end)<=limit && Clear(b,v,v)) nodes.push_back(v);
            }
        }
        const auto count=nodes.size();
        std::vector<double> cost(count,limit+1.);
        std::vector<size_t> parent(count,count);
        std::vector<bool> done(count,false);
        cost[0]=0;
        for (;;) {
            size_t at=count;
            double best=limit+1.;
            for (size_t i=0;i<count;++i) {
                if (done[i] || cost[i]>limit) continue;
                const double estimate=cost[i]+Distance(nodes[i],end);
                if (estimate<best) { best=estimate; at=i; }
            }
            if (at==count || best>limit) return {};
            if (at==1) break;
            done[at]=true;
            for (size_t i=1;i<count;++i) {
                if (done[i]) continue;
                const double next=cost[at]+Distance(nodes[at],nodes[i]);
                if (next>=cost[i] || next+Distance(nodes[i],end)>limit || !Clear(b,nodes[at],nodes[i])) continue;
                cost[i]=next;
                parent[i]=at;
            }
        }
        Route route;
        for (size_t i=1;i!=count;i=parent[i]) route.Path.push_back(nodes[i]);
        std::reverse(route.Path.begin(),route.Path.end());
        route.MM=cost[1];
        return route;
    }

    Route Plan(Base b,Point start,Point end,double inches) const {
        const double direct=Distance(start,end), limit=inches*Inch+Tolerance;
        if (!std::isfinite(limit) || !(direct>Tolerance && direct<=limit) ||
            !Clear(b,start,start) || !Clear(b,end,end)) return {};
        if (Clear(b,start,end)) return {{start,end},direct};
        for (int sides:{32,64,128}) {
            auto trial=Detour(b,start,end,limit,sides);
            if (trial.Legal()) return trial;
        }
        return {};
    }
};

struct Turn {
    Point Position;
    int Revision, Owner, Actions;
    bool Interrupted;
};
struct Request {
    Point From,To;
    int Revision;
};
// Caller identity, geometry, profile and action budget come from authority.
inline Route Commit(const Board& board,Base base,double inches,Turn& turn,int caller,Request cmd,
                    std::optional<double> authorityStopMM=std::nullopt) {
    if (turn.Interrupted || caller!=turn.Owner || turn.Actions<=0 || cmd.Revision!=turn.Revision ||
        !Finite(cmd.From) || Distance(cmd.From,turn.Position)>Tolerance) return {};
    auto route=board.Plan(base,turn.Position,cmd.To,inches);
    if (route.Legal()) {
        if (authorityStopMM && !route.StopAfter(*authorityStopMM)) return {};
        turn.Position=route.Path.back();
        --turn.Actions;
        ++turn.Revision;
    }
    return route;
}
}
