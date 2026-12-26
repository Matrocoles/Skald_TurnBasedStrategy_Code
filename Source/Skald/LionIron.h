#pragma once
#include <string_view>
#include <cmath>

// Volume III. Replicate the readiness flags, keep path accumulation on authority.
namespace SkaldLion
{
enum Flag : int { Used=1, Broken=2, TravelReady=4 };
constexpr int Tile(std::string_view key)
{
    if (key.size()!=6 || key[3]!='-' || key[4]<'0' || key[4]>'1' || key[5]<'0' || key[5]>'9') return -1;
    const int id=(key[4]-'0')*10+key[5]-'0';
    if (id<1 || id>11) return -1;
    return key.substr(0,3)=="KIN" ? id : key.substr(0,3)=="IRN" ? 12+id : -1;
}
constexpr bool Live(int id)
{
    return id==5 || id==6 || id==18 || id==19 || id==20 || id==10 || id==11 || id==22 || id==23 || id==1 || id==2 || id==3 || id==7 || id==17 || id==4 || id==8 || id==9 || (id>=13 && id<=16) || id==21;
}
constexpr bool Ready(int id,double inches)
{
    return (id==8 && inches>=3.-1.e-6) || (id==9 && inches>=4.-1.e-6);
}
constexpr bool Regenerate(int id,int flags,int hp,int maximum)
{
    return id==21 && !(flags&Used) && hp>0 && hp<maximum && hp<50;
}
struct Attack
{
    int Power=0, Armour=0, Dice=0, CriticalBonus=0;
    bool Challenge=false, Travel=false, FirstNormal=false, Savage=false;
};
// IDs here are already gated by awards. A locked target can still be Broken.
constexpr Attack Evaluate(int source,int victim,int sourceFlags,int victimFlags,
                          bool melee,bool spell,bool enemy,bool support,double gap)
{
    Attack a;
    a.Challenge=enemy && melee && victim==13 && !(victimFlags&Used);
    a.Power=int(source==15 && !melee && !spell && gap>=0 && gap<=6.+1.e-6)-int(a.Challenge);
    a.Armour=int(victim==1 && support && !spell)-int(bool(victimFlags&Broken));
    a.Travel=melee && (source==8 || source==9) && (sourceFlags&TravelReady) && !(sourceFlags&Used);
    a.Dice=int(a.Travel && source==9);
    a.FirstNormal=a.Travel && source==8;
    a.Savage=melee && source==14;
    a.CriticalBonus=int(melee && source==16);
    return a;
}
constexpr bool Breaks(int id,bool melee,bool enemy,int hits,int hp)
{
    return id==4 && melee && enemy && hits>=2 && hp>0;
}
template<class Pool>
void FinalFaces(Pool& faces,bool savage,bool firstNormal,int criticalDamage)
{
    for (auto& face:faces)
    {
        if (savage && face.RollValue==5)
        {
            face.bHit=true;
            face.bCritical=true;
            face.Damage=criticalDamage;
        }
        if (firstNormal && face.bHit && !face.bCritical && face.RollValue!=6)
        {
            ++face.Damage;
            firstNormal=false;
        }
    }
}
}
