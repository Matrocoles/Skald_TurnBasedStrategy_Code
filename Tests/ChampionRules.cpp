#include "../Source/Skald/ChampionRules.h"
#include "../Source/Skald/PrintedCombat.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace SkaldChampions;

int main()
{
    std::set<std::string_view> ids;
    int mages=0;
    for (const auto& p:Profiles)
    {
        const auto* card=SkaldPrint::Find(p.Id);
        assert(ids.insert(p.Id).second && *p.Name && *p.Limit && *p.Rules && card);
        mages+=Mage(p.Id);
        Battle battle;
        Fighter a,b;
        Action pool;
        Allocation hit;
        hit.Before=4;hit.After=2;hit.Dice=hit.Hits=2;hit.NaturalSix=true;
        hit.Spell=true;hit.Gap=hit.PrintedRange=card->Primary.Reach;
        pool.Record(battle,a,b,p.Id,hit);pool.ClosePool(a);
        assert(!a.Unlocked() && !a.Spend(Window::Round));
        assert(a.Finish()==(FirstBlood|CriticalStrike|Precision|(Mage(p.Id)?ArcaneFocus:0)));
        assert(!a.Finish() && a.Spend(Window::Round));
        hit.After=0;
        pool.Record(battle,b,a,p.Id,hit);pool.ClosePool(b);
        assert((b.Finish()&(FirstBlood|KillShot))==KillShot);
    }
    assert(ids.size()==44 && mages==4 && !Mage("BAD-07"));
    for (auto kind:{Origin::Full,Origin::Reaction,Origin::Secondary,Origin::Charge,
                    Origin::AbilityDamage,Origin::DirectArtillery,Origin::SplashArtillery,Origin::Falling,Origin::Structure})
    for (bool enemy:{false,true}) for (bool stop:{false,true}) for(int after:{0,1,2})
    {
        Battle battle;
        Fighter a,b;
        Action pool;
        Allocation hit;
        hit.Kind=kind;hit.Before=2;hit.After=after;hit.Enemy=enemy;hit.Stopped=stop;
        hit.NaturalSix=true;hit.Dice=hit.Hits=1;
        pool.Record(battle,a,b,"KIN-01",hit);pool.ClosePool(a);
        int attacker=a.Finish(),victim=b.Finish();
        bool weapon=kind==Origin::Full||kind==Origin::Secondary||kind==Origin::Reaction;
        bool damage=weapon||kind==Origin::AbilityDamage||kind==Origin::Charge;
        bool allowed=enemy&&!stop;
        assert(bool(attacker&FirstBlood)==(allowed&&damage&&after<2));
        assert(bool(attacker&KillShot)==(allowed&&damage&&after==0));
        assert(bool(attacker&CriticalStrike)==(allowed&&weapon));
        assert(bool(attacker&Precision)==(allowed&&kind==Origin::Full));
        assert(bool(victim&Survive)==(allowed&&after==2&&(weapon||kind==Origin::DirectArtillery)));
    }
    Battle battle;
    Fighter a,b,c;
    Action pool;
    Allocation hit;
    hit.Before=hit.After=5;hit.Dice=hit.Hits=2;
    hit.Spell=true;hit.PrintedRange=7;hit.Gap=6;
    pool.Record(battle,a,b,"OME-07",hit);
    hit.Stopped=true;
    pool.Record(battle,a,c,"OME-07",hit);pool.ClosePool(a);
    assert(!a.Finish() && b.Finish()==Survive && !c.Finish() && !battle.Claimed);
    hit.Stopped=false;hit.Hits=0;
    pool.Record(battle,a,c,"OME-07",hit);pool.ClosePool(a);
    assert(!a.Finish() && c.Finish()==Survive);
    a.Objective(false,true,0);a.Objective(true,false,1);a.Objective(true,true,3.01);
    assert(!a.Finish());
    a.Objective(true,true,3);assert(a.Finish()==HoldLine);
    for(auto fate:{BloodMoon,Awakening})
    {
        Fighter f;
        assert(f.Fate(fate) && !f.Unlocked() && !f.Fate(fate));
        assert(f.Finish()==fate && !(f.Earned&Feats) && !f.Fate(fate));
        for(auto w:{Window::Action,Window::Activation,Window::Round,Window::Battle})
            assert(f.Spend(w) && !f.Spend(w));
        f.Refresh(Window::Action);
        assert(f.Spend(Window::Action,2) && f.Spend(Window::Action,2) && !f.Spend(Window::Action,2));
        f.Refresh(Window::Activation);
        assert(f.Spend(Window::Activation) && !f.Spend(Window::Round));
        f.Refresh(Window::Round);
        assert(f.Spend(Window::Round) && !f.Spend(Window::Battle));
        f.Pending|=KillShot;f.Finish();assert(!f.Spend(Window::Round));
    }
    std::cout<<"44 profiles, 108 event combinations, split pools, delayed unlocks, limits and Fate cases passed\n";
}
