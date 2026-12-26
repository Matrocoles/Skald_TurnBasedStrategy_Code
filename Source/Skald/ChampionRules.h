#pragma once
#include <cmath>
#include <string_view>

// Volume I §§10–10.9. All mutable state belongs to one battle.
namespace SkaldChampions
{
bool Enabled();
struct Profile { const char* Id; const char* Name; const char* Limit; const char* Rules; };
inline constexpr Profile Profiles[] = {
#include "ChampionCards.inl"
};
inline const Profile* Find(std::string_view id)
{
    for (const auto& row:Profiles) if (id==row.Id) return &row;
    return nullptr;
}
inline bool Mage(std::string_view id)
{
    return id.size()==6 && id.substr(3)=="-07" && Find(id);
}
enum Award : int
{
    FirstBlood=1, KillShot=2, CriticalStrike=4, Survive=8, HoldLine=16,
    Precision=32, ArcaneFocus=64, BloodMoon=128, Awakening=256
};
inline constexpr int Feats=127;
inline constexpr const char* Names[]={"First Blood","Kill Shot","Critical Strike",
    "Survive the Blow","Hold the Line","Precision","Arcane Focus","Blood Moon","Ancestral Awakening"};
enum class Origin { Full, Secondary, Reaction, Charge, AbilityDamage, DirectArtillery,
                    SplashArtillery, Falling, Structure };
enum class Window { Action, Activation, Round, Battle };
struct Fighter
{
    int Earned=0, Pending=0;
    int Spent[4]={};
    bool Unlocked() const { return Earned!=0; }
    void Refresh(Window scope) { Spent[static_cast<int>(scope)]=0; }
    bool Spend(Window scope,int maximum=1)
    {
        auto& count=Spent[static_cast<int>(scope)];
        if (!Unlocked() || count>=maximum) return false;
        ++count;
        return true;
    }
    void Objective(bool capitalToken,bool eligibleSurface,double inches)
    {
        if (capitalToken && eligibleSurface && inches>=0 && inches<=3.+1.e-6) Pending|=HoldLine;
    }
    bool Fate(Award event)
    {
        if (Unlocked() || Pending || (event!=BloodMoon && event!=Awakening)) return false;
        Pending=event;
        return true;
    }
    int Finish()
    {
        const int added=Pending & ~Earned;
        Earned|=Pending;
        Pending=0;
        return added;
    }
};
struct Allocation
{
    Origin Kind=Origin::Full;
    bool Enemy=true, Stopped=false, NaturalSix=false, Spell=false;
    int Dice=0, Hits=0, Before=0, After=0;
    double Gap=0;
    int PrintedRange=0;
};
struct Battle { bool Claimed=false; };
struct Action
{
    // One instance per personal action. Supply every Frenzy allocation before
    // closing it. Separate reaction/secondary actions have independent pools.
    bool Complete=true;
    int FullDice=0;
    void Record(Battle& battle,Fighter& source,Fighter& victim,std::string_view id,const Allocation& a)
    {
        const bool full=a.Kind==Origin::Full;
        const bool personal=full || a.Kind==Origin::Reaction || a.Kind==Origin::Secondary;
        const bool rolled=!a.Stopped && a.Dice>0 && a.Hits>=0 && a.Hits<=a.Dice;
        if (full)
        {
            Complete &= a.Enemy && rolled && a.Hits==a.Dice;
            if (rolled) FullDice+=a.Dice;
        }
        if (!a.Enemy || a.Stopped || a.Before<=0 || a.After<0 || &source==&victim) return;
        if (rolled && a.After==a.Before && (personal || a.Kind==Origin::DirectArtillery))
            victim.Pending|=Survive;
        if (personal && !rolled) return;
        if (!personal && a.Kind!=Origin::Charge && a.Kind!=Origin::AbilityDamage) return;
        if (a.After<a.Before)
        {
            if (!battle.Claimed) { battle.Claimed=true; source.Pending|=FirstBlood; }
            if (a.After==0) source.Pending|=KillShot;
        }
        if (personal && a.NaturalSix) source.Pending|=CriticalStrike;
        if (personal && a.Spell && Mage(id) && a.Hits>0 && a.PrintedRange>0 &&
            std::abs(a.Gap-a.PrintedRange)<=1.e-6) source.Pending|=ArcaneFocus;
    }
    void ClosePool(Fighter& source)
    {
        if (Complete && FullDice>0) source.Pending|=Precision;
        *this=Action{};
    }
};
}
