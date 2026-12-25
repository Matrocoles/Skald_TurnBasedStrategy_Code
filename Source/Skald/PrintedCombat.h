#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>

namespace SkaldPrint
{
struct Weapon
{
    const char* Label;
    int Power, Dice, Near, Reach, Wound, Critical;
};
struct Card
{
    const char* Id;
    Weapon Primary, Sidearm;
};
inline constexpr Card Cards[] = {
#include "PrintedWeapons.inl"
};
inline const Card* Find(std::string_view id)
{
    for (const auto& card : Cards) if (id == card.Id) return &card;
    return nullptr;
}

// Volume I sections 1 and 3.1. Radii in mm. Pilot ovals share a board axis.
struct Base { double X, Y; };
inline Base Footprint(std::string_view id)
{
    if (id.size() == 6 && id.substr(3) == "-08") return {37.5,21};
    if (id=="KIN-09" || id=="IRN-09") return {30,30};
    if (id=="RUN-09") return {20,20};
    if (id=="OME-09") return {35,35};
    return {16,16};
}
inline double Gap(Base a, Base b, double dx, double dy, double dz)
{
    // The maximum separating projection of two filled convex footprints is
    // their planar distance. Both ovals have mirror symmetry on each axis.
    double planar = std::hypot(dx,dy)-a.X-b.X;
    if (a.X!=a.Y || b.X!=b.Y)
    {
        auto separation = [&](double angle) {
            double x=std::cos(angle), y=std::sin(angle);
            return std::abs(dx)*x + std::abs(dy)*y -
                std::hypot(a.X*x,a.Y*y) - std::hypot(b.X*x,b.Y*y);
        };
        double lo=0, hi=1.5707963267948966;
        // The support-function gap is strictly concave wherever positive.
        // Include axis endpoints for exact head-on and side-on contact.
        planar=std::max(separation(lo),separation(hi));
        for (int i=0;i<48;++i)
        {
            double l=(2*lo+hi)/3, r=(lo+2*hi)/3;
            if (separation(l)<separation(r)) lo=l; else hi=r;
        }
        planar=std::max(planar,separation((lo+hi)*0.5));
    }
    return std::hypot(std::max(0.0,planar),dz)/25.4;
}
inline constexpr double Epsilon=0.000001;
inline bool Contact(double inches, bool clear) { return clear && inches<=1+Epsilon; }
enum class Status { Legal, TooClose, TooFar, Blocked, Engaged };
struct Choice { Weapon Profile; Status Reason; bool IsSidearm; };
inline Choice Choose(const Card& card, double inches, bool engaged, bool clear, int maxRange)
{
    const bool dual=card.Sidearm.Dice>0;
    const bool side=dual && (engaged || inches<=card.Sidearm.Reach+Epsilon);
    Weapon w=side ? card.Sidearm : card.Primary;
    if (!side) w.Reach=std::min(w.Reach,maxRange);
    Status reason=Status::Legal;
    if (inches+Epsilon<w.Near) reason=Status::TooClose;
    else if (inches>w.Reach+Epsilon) reason=side && engaged ? Status::Engaged : Status::TooFar;
    else if (!clear) reason=Status::Blocked;
    return {w,reason,side};
}
// Each grid step traverses half the departing cell and half the arriving cell.
inline double TravelCost(double inches, bool fromRough, bool toRough, bool ignore)
{
    return ignore ? inches : inches*(1.0+0.5*(int(fromRough)+int(toRough)));
}
}
