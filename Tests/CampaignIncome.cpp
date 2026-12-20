#include "../Source/Skald/CampaignIncome.h"
#include "../Source/Skald/TotalWarRules.h"
#include <cassert>
#include <iostream>

int main() {
  using namespace SkaldCampaign;
  // Every combination of fully controlled realms.
  for (int mask=0;mask<64;++mask) {
    Holdings control;
    int expected=0;
    constexpr int printed[] = {4,4,3,5,3,3};
    for (int i=0;i<6;++i) if (mask & (1<<i)) expected+=printed[i];
    for (const auto &site : SkaldTotalWar::Cards)
      if (mask & (1<<(site.Realm-1))) control.Add(site.Realm,site.Capital);
    assert(control.Bonus()==expected);
    assert(control.Award(true)==(mask ? 7+expected : 0));
    assert(control.Award(false)==(mask ? control.Count/3+expected : 0));
  }
  Holdings example;
  for (auto site : SkaldTotalWar::Cards)
    if (site.Realm==1 || site.Realm==5) example.Add(site.Realm,site.Capital);
  example.Add(2,false);
  example.Add(2,false);
  assert(example.Count==15 && example.Award(false)==12 && example.Award(true)==14);
  Holdings lost;
  for (int i=0;i<17;++i) lost.Add(0,false);
  assert(lost.Award(true)==0 && lost.Award(false)==0);
  for (int a=0;a<=10;++a) for (int b=0;b<=10;++b) for (int points=0;points<=36;++points) {
    int used=Limit(points,a,a+b);
    assert(used>=0 && used<=points);
    assert(used==(b>0 && a<points ? a : points));
  }
  assert(Deficit(11)==0 && Deficit(7)==3);
  assert(CanTarget(1,1,false) && CanTarget(1,2,true) && !CanTarget(1,2,false) && CanTarget(2,2,false));
  std::cout<<"Campaign income, garrisons and first-turn limits passed.\n";
}
