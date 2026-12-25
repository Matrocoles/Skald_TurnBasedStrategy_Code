#include "../Source/Skald/PrintedCombat.h"
#include <cassert>
#include <set>
#include <iostream>
using namespace SkaldPrint;
static void near(double actual,double expected){assert(std::abs(actual-expected)<1e-6);}
int main()
{
    std::set<std::string_view> ids;
    int sidearms=0;
    for (const auto& card: Cards)
    {
        assert(ids.insert(card.Id).second);
        auto& p=card.Primary;
        assert(p.Critical>p.Wound && p.Power>0 && p.Dice>0);
        assert(Choose(card,p.Reach,false,true,p.Reach).Reason==Status::Legal);
        assert(Choose(card,p.Reach+0.001,false,true,p.Reach).Reason==Status::TooFar);
        assert(Choose(card,p.Reach,false,false,p.Reach).Reason==Status::Blocked);
        if (p.Near) {
            ++sidearms;
            auto m=Choose(card,1,true,true,6);
            assert(m.IsSidearm && m.Reason==Status::Legal && m.Profile.Reach==1);
            assert(Choose(card,1,false,true,6).IsSidearm);
            assert(Choose(card,1.1,false,true,6).Reason==Status::TooClose);
            assert(Choose(card,p.Near-0.001,false,true,6).Reason==Status::TooClose);
            assert(Choose(card,p.Near,false,true,6).Reason==Status::Legal);
            assert(Choose(card,p.Near,true,true,6).Reason==Status::Engaged);
            if (p.Reach>6) assert(Choose(card,6.1,false,true,6).Reason==Status::TooFar);
        }
        for (const auto& other: Cards)
        {
            Base a=Footprint(card.Id), b=Footprint(other.Id);
            near(Gap(a,b,a.X+b.X+25.4,0,0),1);
            near(Gap(a,b,0,a.Y+b.Y+25.4,0),1);
            near(Gap(a,b,0,0,25.4),1);
            near(Gap(a,b,0,0,0),0);
            near(Gap(a,b,63,48,7),Gap(b,a,-63,-48,-7));
            // Construct an exact off-axis closest pair from a shared support normal.
            auto normal=[](Base f){return std::hypot(.6*f.X,.8*f.Y);};
            double x=.6*(a.X*a.X/normal(a)+b.X*b.X/normal(b)+15.24);
            double y=.8*(a.Y*a.Y/normal(a)+b.Y*b.Y/normal(b)+15.24);
            near(Gap(a,b,x,y,20.32),1);
        }
    }
    assert(ids.size()==44 && sidearms==8 && !Find("UNKNOWN"));
    assert(Find("OME-03")->Primary.Reach==15 && Find("IRN-07")->Sidearm.Power==4);
    assert(Footprint("KIN-01").X==16 && Footprint("IRN-08").X==37.5 && Footprint("RUN-08").Y==21);
    assert(Footprint("RUN-09").X==20 && Footprint("OME-09").Y==35 && Footprint("KIN-09").X==30);
    assert(Contact(1,true) && !Contact(1,false) && !Contact(1.001,true));
    assert(Choose(*Find("KIN-06"),3,true,true,3).Reason==Status::Legal);
    near(TravelCost(1,false,true,false),1.5);
    near(TravelCost(2,true,true,false),4);
    near(TravelCost(2,true,true,true),2);
    // The shipped grid Blueprint uses 100 cm between cells and the imported
    // tabletop meshes use 4 cm per printed millimetre.
    const Base foot=Footprint("KIN-03");
    const double step=100.0/4.0;
    const auto& archer=*Find("KIN-03");
    const auto& mage=*Find("KIN-07");
    const auto& spear=*Find("KIN-06");
    assert(Contact(Gap(foot,foot,step,step,0),true));
    assert(!Contact(Gap(foot,foot,step,step,26),true));
    assert(Choose(archer,Gap(foot,foot,step,step,0),false,true,6).IsSidearm);
    assert(Choose(mage,Gap(foot,foot,step,0,0),true,true,6).IsSidearm);
    assert(Choose(archer,Gap(foot,foot,step*4,0,0),false,true,6).Reason==Status::TooClose);
    assert(Choose(archer,Gap(foot,foot,step*5,0,0),false,true,6).Reason==Status::Legal);
    assert(Choose(archer,Gap(foot,foot,step*8,0,0),false,true,6).Reason==Status::TooFar);
    const double spearGap=Gap(foot,foot,step*3,0,0);
    assert(!Contact(spearGap,true) && Choose(spear,spearGap,false,true,3).Reason==Status::Legal);
    // Argoth uses an instance override of 125 cm. Contact and ranged legal
    // bands are still reachable on that grid, at different cell counts.
    const double argothStep=125.0/4.0;
    assert(Contact(Gap(foot,foot,argothStep,argothStep,0),true));
    assert(!Contact(Gap(foot,foot,argothStep*2,0,0),true));
    assert(Choose(archer,Gap(foot,foot,argothStep*3,0,0),false,true,6).Reason==Status::TooClose);
    assert(Choose(archer,Gap(foot,foot,argothStep*4,0,0),false,true,6).Reason==Status::Legal);
    assert(Choose(archer,Gap(foot,foot,argothStep*6,0,0),false,true,6).Reason==Status::TooFar);
    std::cout << "44 cards, 52 weapons, 1936 base pairs passed\n";
}
