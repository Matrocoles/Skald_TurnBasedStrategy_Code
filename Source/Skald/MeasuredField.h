#pragma once
#include "PrintedCombat.h"

namespace SkaldPrint
{
struct Point { double X,Y; };
inline double Dot(Point a, Point b) { return a.X*b.X+a.Y*b.Y; }
inline Point Nearest(Point p, Point v)
{
    const double length=Dot(v,v);
    const double t=length>0 ? std::clamp(-Dot(p,v)/length,0.,1.) : 0.;
    return {p.X+t*v.X,p.Y+t*v.Y};
}
// Segment from p to p+v relative to a stationary base. Tangency is legal.
// Equal ovals sum to a scaled oval. Mixed pairs use the distance from the
// segment to the filled ellipse, compared against the circular radius.
inline bool Sweeps(Base a, Base b, Point p, Point v)
{
    if (a.X==a.Y && b.X!=b.Y) std::swap(a,b);
    Point q=Nearest(p,v);
    if (Dot(q,q)>=(a.X+b.X)*(a.X+b.X)) return false;
    if (a.X==a.Y || b.X!=b.Y)
    {
        const double x=a.X+b.X,y=a.Y+b.Y;
        q=Nearest({p.X/x,p.Y/y},{v.X/x,v.Y/y});
        return Dot(q,q)<1.-1e-10;
    }
    auto inside=[&](Point c) {
        return Gap(a,{0,0},c.X,c.Y,0)*25.4 < b.X-Epsilon;
    };
    if (inside(q) || inside(p) || inside({p.X+v.X,p.Y+v.Y})) return true;
    if (Dot(v,v)==0) return false;
    // Interior minimum has a common normal perpendicular to travel.
    const double h=std::hypot(a.X*v.Y,a.Y*v.X);
    const double sign=p.X*v.Y-p.Y*v.X>=0 ? 1. : -1.;
    const Point offset{p.X-sign*a.X*a.X*v.Y/h,p.Y+sign*a.Y*a.Y*v.X/h};
    const Point d=Nearest(offset,v);
    return Dot(d,d)<(b.X-Epsilon)*(b.X-Epsilon);
}
inline double Center(double cell,double pitch,double radius,double extent)
{
    return std::clamp((cell+.5)*pitch,radius,std::max(radius,extent-radius));
}
enum class Sight { Open, Cover, Hidden };
inline Sight Visibility(int visible,int samples)
{
    if (visible<=0) return Sight::Hidden;
    return 2*visible<=samples ? Sight::Cover : Sight::Open;
}
inline int SelectionDie(int count)
{
    return count<=1 ? 0 : count<=6 ? 6 : count<=10 ? 10 : count<=20 ? 20 : count;
}
struct Checks {
    int Index=-1, Friendly=0, Cover=0;
    bool Concealed=false;
    bool StopsAttack() const { return Concealed || (Cover && Cover<4); }
};
template<typename Roll,typename TargetSight>
Checks ResolveChecks(int count,Roll roll,TargetSight sight)
{
    Checks checks;
    if (count>0)
    {
        int chosen=1;
        if (count>1) do { chosen=roll(SelectionDie(count)); } while (chosen>count);
        checks.Friendly=roll(6);
        if (checks.Friendly<=3) checks.Index=chosen-1;
    }
    const Sight actual=sight(checks.Index);
    checks.Concealed=actual==Sight::Hidden;
    if (actual==Sight::Cover) checks.Cover=roll(6);
    return checks;
}
}
