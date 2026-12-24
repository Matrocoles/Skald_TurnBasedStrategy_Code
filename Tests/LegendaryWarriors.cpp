#include "../Source/Skald/CampaignLegends.h"
#include <cassert>
#include <algorithm>
#include <vector>
#include <string>
#include <cctype>
using namespace SkaldLegend;
struct Id {
    int Value=0;
    bool IsValid() const { return Value>0; }
    bool IsNone() const { return !IsValid(); }
    bool operator==(Id B) const { return Value==B.Value; }
    bool operator!=(Id B) const { return !(*this==B); }
};
struct Name {
    std::string Value;
    Name TrimStartAndEnd() const {return *this;}
    std::string ToLower() const {auto S=Value;for(char& C:S) C=char(std::tolower((unsigned char)C));return S;}
    bool IsEmpty() const {return Value.empty();}
};
enum class Side { None, Red, Blue };
struct Member {
    Id Identity, Profile{1}, LastEngagement;
    Side Faction=Side::None;
    Name WarriorName;
    int HP=1, Maximum=10, Marker=0, Cost=2, Site=7, Titles=0, Slain=0, Survived=0;
    int PersonalKills=0, ReactionKills=0, VictimKit=0, Deeds=0, Kit=0;
    bool bSlewBeast=false, bSlewLegend=false, bGuard=false, bAtSea=false, bArchived=false;
};
struct List:std::vector<Member> {
    Member& Emplace_GetRef() {emplace_back();return back();}
};
struct R { int Site,Marker,Cost; bool bGuard,bAtSea,bArchived; };
static void CheckBudgets() {
  for (int G=0;G<=10;++G) for(int L=0;L<=G;++L) for(int C=1;C<=10;++C) {
    int D=SkaldLegend::Displaced(G,L,C);
    if(L+C>10) {assert(D==-1);continue;}
    assert(D>=0 && D<=G-L && G+C-D==std::min(G+C,10));
  }
  for(int A=1;A<=5;++A) for(int B=1;B<=5;++B) for(int U=0;U<=30;++U) {
    std::vector<R> Team={{1,1,A,false,false,false},{1,2,B,false,false,false}};
    for (int Mask=0;Mask<8;++Mask) for (int N=1;N<=A+B+U+1;++N) {
       int K=((Mask&1)?A:0)+((Mask&2)?B:0);
       assert(SkaldLegend::CanSend(Team,1,false,A+B+U,N,Mask)==(Mask<4&&N>=K&&N<=U+K));
    }
    for(auto& V:Team)V.bAtSea=true;
    for(int Loss=0;Loss<=U+A+B+1;++Loss) {
      auto Fleet=Team;
      int Start=U+A+B,Points=Start;
      std::vector<int> Picks;
      if(Loss>U) Picks.push_back(2);
      if(Loss>U+B) Picks.push_back(1);
      assert(SkaldLegend::Attrition(Fleet,1,Points,Loss,Picks));
      assert(Points==std::max(0,Start-Loss));
      assert(SkaldLegend::Reserved(Fleet,1,false,true)<=Points);
    }
  }
}

int main() {
    CheckBudgets();
    Member A;
    for(auto C:{Cause::Artillery,Cause::Structure,Cause::Fall,Cause::Hazard,Cause::Abstract})
        Credit(A,C,true,true,true,1);
    Credit(A,Cause::Attack,false,true,true,1);
    assert(!A.PersonalKills && !A.VictimKit && !A.bSlewBeast);
    Credit(A,Cause::Reaction,true,true,true,8);
    Credit(A,Cause::Reaction,true,false,false,0);
    Credit(A,Cause::Secondary,true,false,false,0);
    A.Kit=8;
    assert(Earned(A,true,true,true,true,10,20)==255);
    assert(!Earned(A,false,true,true,true,10,20));
    assert(!Earned(A,true,false,true,true,10,20));
    A.HP=0;
    assert(!Earned(A,true,true,true,true,10,20));
    A.Kit=4; A.HP=1;
    assert(Earned(A,true,true,false,false,10,20)==(Bloodhand|Beastslayer|Legendslayer|Sentinel));
    Begin(A);
    assert(Earned(A,true,true,true,false,10,19)==Deathless);
    assert(!Earned(A,true,true,false,false,10,20));
    Credit(A,Cause::Charge,true,false,false,0);
    Credit(A,Cause::Ability,true,false,false,0);
    assert(A.PersonalKills==2 && A.ReactionKills==0);
    List Records,Report;
    for(int I=1;I<=6;++I) {
        A.Identity={I}; A.Deeds=Deathless; A.WarriorName.Value="A"+std::to_string(I);
        Report.push_back(A);
    }
    List Picks=Report;
    assert(!Settle(Records,Report,Picks,Id{1},Side::Red) && Records.empty());
    Picks.pop_back();
    assert(Settle(Records,Report,Picks,Id{1},Side::Red) && Records.size()==5);
    assert(!FreeMarker(Records) && Reserved(Records,7,false,false)==10);
    assert(!Settle(Records,Report,Picks,Id{1},Side::Red));
    for(int I=0;I<5;++I) Report[I].Marker=I+1;
    Report[0].HP=0; Report[1].Deeds=Bloodhand;
    Picks.clear(); Picks.push_back(Report.back());
    Picks[0].WarriorName.Value="a1";
    assert(!Settle(Records,Report,Picks,Id{2},Side::Red) && !Records[0].bArchived);
    Picks[0]=Report.back();
    assert(Settle(Records,Report,Picks,Id{2},Side::Red));
    assert(Records[0].bArchived && Records.back().Marker==1 && Records.back().Titles==Deathless);
    assert(Records[1].Titles==(Bloodhand|Deathless) && Records[1].Survived==2);
    assert(CanSend(Records,7,false,12,2,0));
    assert(!CanSend(Records,7,false,12,3,0));
    assert(!CanSend(Records,7,false,12,1,1));
    assert(CanSend(Records,7,false,12,4,1));
    assert(!CanSend(Records,7,false,12,4,32));
    assert(Displaced(10,0,4)==4 && Displaced(8,5,4)==2 && Displaced(8,8,4)==-1);
    Records.clear(); A.bAtSea=true; A.Cost=5; A.Marker=1; Records.push_back(A);
    int Points=8;
    assert(!Attrition(Records,7,Points,4,std::vector<int>{}) && Points==8);
    assert(!Attrition(Records,7,Points,4,std::vector<int>{1,1}) && !Records[0].bArchived);
    assert(Attrition(Records,7,Points,4,std::vector<int>{1}) && Points==4 && Records[0].bArchived);
}
