#include "../Source/Skald/TotalWarRules.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <vector>

int main() {
  using namespace SkaldTotalWar;
  std::set<std::string> names, capitals;
  std::vector<int> special, normal;
  int perRealm[7]{};
  for (int i=0;i<42;++i) {
    const auto &card = Cards[i];
    assert(names.insert(card.Name).second && card.Realm>=1 && card.Realm<=6);
    (card.Capital ? special : normal).push_back(i);
    if (card.Capital) {
      capitals.insert(card.Name);
      ++perRealm[card.Realm];
    }
  }
  assert((capitals == std::set<std::string>{"Howling Veil","Achre","Sugira","Volcridge","Dawnmere","Revel"}));
  for (int i=1;i<=6;++i) assert(perRealm[i]==1);
  int routes[4]{};
  std::set<std::pair<int,int>> seen;
  bool reachable[42]{true};
  for (auto link : Links) {
    assert(link.A>=0 && link.A<link.B && link.B<42);
    assert(seen.emplace(link.A,link.B).second);
    ++routes[static_cast<int>(link.Kind)];
    if (link.Kind==ERoute::Ocean)
      assert(std::string(Cards[link.A].Name)=="Frayton" && std::string(Cards[link.B].Name)=="Killbrooke");
  }
  assert(routes[0]==71 && routes[1]==2 && routes[2]==10 && routes[3]==1);
  for (int pass=0;pass<42;++pass)
    for (auto link : Links)
      if (link.Kind!=ERoute::Ocean && (reachable[link.A] || reachable[link.B]))
        reachable[link.A]=reachable[link.B]=true;
  for (bool connected : reachable) assert(connected);
  for (int a=1;a<=6;++a) for (int b=1;b<=6;++b) {
    int winner=WinnerIndex(a,b);
    if (a==b) assert(winner==-1);
    else {
      assert(FirstIndex(winner,true)==(a>b?0:1));
      assert(FirstIndex(winner,false)==(a>b?1:0));
    }
  }
  assert(!LegalBatch(0,69) && !LegalBatch(6,69) && !LegalBatch(5,4) && !LegalBatch(1,0));
  assert(Mobile(9,true)==0 && Mobile(10,true)==0 && Mobile(11,true)==1);
  assert(Mobile(1,false)==0 && Mobile(11,false)==10);
  std::mt19937 rng(105);
  for (int trial=0;trial<1000;++trial) {
    std::shuffle(special.begin(),special.end(),rng);
    std::shuffle(normal.begin(),normal.end(),rng);
    auto deck=special;
    deck.insert(deck.end(),normal.begin(),normal.end());
    int total[2]{}, caps[2]{}, left[2]{Reserve,Reserve};
    for (int i=0;i<42;++i) {
      ++total[i%2];
      caps[i%2]+=Cards[deck[i]].Capital;
    }
    assert(total[0]==21 && total[1]==21 && caps[0]==3 && caps[1]==3);
    int side=trial%2, batches=0;
    while (left[0] || left[1]) {
      int count=BatchLimit(left[side]);
      if (trial>=2) count=1+rng()%count;
      assert(LegalBatch(count,left[side]));
      left[side]-=count;
      total[side]+=count;
      ++batches;
      if (left[1-side]) side=1-side;
    }
    if (trial<2) assert(batches==28);
    for (int s=0;s<2;++s) assert(total[s]==90 && total[s]+caps[s]*Garrison==120);
  }
  std::cout<<"Atlas, 36 roll pairs and 1000 modeled openings passed.\n";
}
