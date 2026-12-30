#include "../Source/Skald/FreeBattlefield.h"
#include <cassert>
#include <iostream>
#include <limits>

int main() {
    using namespace SkaldFree;
    Board field{{250,220},{}};
    const Base foot=SkaldPrint::Footprint("RUN-01");
    const Base oval=SkaldPrint::Footprint("IRN-08");
    const Point start{.437,-.782};
    for (auto card:SkaldPrint::Cards) {
        const auto shape=SkaldPrint::Footprint(card.Id);
        for (int yaw=0;yaw<360;++yaw) {
            const double a=yaw*3.141592653589793/180.;
            const Point heading{std::cos(a),std::sin(a)};
            for(double inches:{2.37,3.0,3.00001}) {
                const auto target=Add(start,Scale(heading,inches*Inch));
                const Route r=field.Plan(shape,start,target,3.);
                assert(r.Legal()==(inches<=3.));
                if (!r.Legal()) continue;
                assert(r.Path.size()==2 && Distance(target,r.Path.back())==0 && std::abs(r.MM-inches*Inch)<1.e-9);
            }
        }
    }
    field.Grade={.12,-.07};
    auto climb=field.Plan(foot,{0,0},{76.2,0},3.);
    assert(climb.Legal() && field.Height(climb.Path.back())>9 && climb.MM==76.2);
    assert(!field.Plan(foot,start,start,3.).Legal());
    assert(!field.Plan(foot,start,{std::numeric_limits<double>::quiet_NaN(),0},3.).Legal());
    assert(!field.Plan(foot,start,{0,220},20.).Legal());
    const Point a{-35,0},c{35,0};
    for (auto kind:{Kind::Wall,Kind::Unsupported,Kind::Ally,Kind::Enemy}) {
        const bool body=kind==Kind::Ally || kind==Kind::Enemy;
        field.Solids={{kind,{0,0},body?foot:Base{.002,1}}};
        assert(!field.Clear(foot,a,c) && !field.Plan(foot,a,c,3.).Legal());
        auto route=field.Plan(foot,a,c,5.);
        assert(route.Legal() && route.MM>70 && route.MM<127);
        double total=0;
        for (size_t i=1;i<route.Path.size();++i) {
            assert(field.Clear(foot,route.Path[i-1],route.Path[i]));
            total+=Distance(route.Path[i-1],route.Path[i]);
        }
        assert(std::abs(total-route.MM)<1.e-8);
        // Pause on an order, then have authority stop it on the last
        // straight segment. The destination chord is still obstructed.
        Turn paused{a,31,2,1,true};
        const Request order{a,c,31};
        assert(!Commit(field,foot,5.,paused,2,order).Legal());
        paused.Interrupted=false;
        const auto stop=Commit(field,foot,5.,paused,2,order,total-1.);
        assert(stop.Legal() && paused.Actions==0 && paused.Revision==32);
        assert(std::abs(stop.MM-(total-1.))<1.e-9);
        assert(std::abs(Distance(paused.Position,c)-1.)<1.e-9);
        assert(!field.Clear(foot,a,paused.Position));
        assert(!Commit(field,foot,5.,paused,2,order,total-1.).Legal());
        assert(!field.Plan(foot,a,{0,0},5.).Legal());
    }
    field.Solids={{Kind::Wall,{0,119},{1,102}},{Kind::Wall,{0,-119},{1,102}}};
    assert(field.Plan(foot,a,c,3.).Legal());
    assert(!field.Plan(oval,{-60,0},{60,0},10.).Legal());
    assert(!field.Plan(SkaldPrint::Footprint("KIN-09"),a,c,10.).Legal());
    field.Solids={{Kind::Wall,{0,0},{.01,220}}};
    assert(!field.Plan(foot,a,c,100.).Legal());
    field.Solids={{Kind::Ally,{0,0},oval}};
    assert(!field.Clear(foot,{-90,36.99},{90,36.99}));
    assert(field.Clear(foot,{-90,37},{90,37}));
    field.Solids.clear();
    Turn live{a,12,1,1,false};
    const Request req{a,c,12};
    assert(!Commit(field,foot,3.,live,0,req).Legal());
    assert(!Commit(field,foot,3.,live,1,{a,c,11}).Legal());
    assert(!Commit(field,foot,3.,live,1,{{0,0},c,12}).Legal());
    live.Interrupted=true;
    assert(!Commit(field,foot,3.,live,1,req).Legal());
    live.Interrupted=false;
    auto preview=field.Plan(foot,a,c,3.);
    field.Solids={{Kind::Enemy,{0,0},foot}};
    assert(!Commit(field,foot,3.,live,1,req).Legal());
    assert(live.Actions==1 && live.Revision==12);
    field.Solids.clear();
    auto result=Commit(field,foot,3.,live,1,req);
    assert(result.Legal() && result.MM==preview.MM && live.Actions==0 && live.Revision==13);
    assert(!Commit(field,foot,3.,live,1,req).Legal());
    assert(!Commit(field,foot,3.,live,1,{c,a,13}).Legal());
    std::cout<<"Free Battlefield: 44 profiles x 360 bearings x 3 distances, grade, sweep, detour, passage and command checks passed\n";
}
