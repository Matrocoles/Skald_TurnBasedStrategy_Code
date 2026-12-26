#include "../Source/Skald/BattleOrders.h"
#include "../Source/Skald/PrintedCombat.h"
#include <cassert>
#include <iostream>
using namespace SkaldOrders;
struct Die {int RollValue; bool bHit,bCritical; int Damage;};
int main(){
    int healers=0,musicians=0;
    for (auto& card:SkaldPrint::Cards) {
        healers+=Role(card.Id)==Kind::Mend;
        musicians+=Role(card.Id)==Kind::Inspire;
    }
    assert(healers==4 && musicians==4 && Role("OLD-10")==Kind::None);
    for (int hp=0;hp<=21;hp++) for(int roll=1;roll<=6;roll++) {
        assert(Heal(10,false,roll,hp,21)==(hp?std::min(21-hp,roll+(hp<=10?2:0)):0));
        assert(Heal(22,true,roll,hp,21)==(hp?std::min(21-hp,roll+3):0));
        assert(Heal(-1,false,roll,hp,21)==(hp?std::min(21-hp,roll):0));
    }
    assert(Heal(10,false,1,10,20)==3 && Heal(10,false,1,11,20)==1);
    assert(!Enhancement(22,2) && Enhancement(22,3) && !Enhancement(-1,5));
    for(int flags=0;flags<32768;++flags) {
        assert(CanReceive(Kind::Mend,Kind::Inspire,flags,3.,true)==!(flags&Mended));
        assert(CanReceive(Kind::Inspire,Kind::Mend,flags,3.,true)==!(flags&Inspired));
        assert(!CanReceive(Kind::Inspire,Kind::Inspire,flags,2.,true));
        assert(!CanReceive(Kind::Mend,Kind::None,flags,3.001,true));
        assert(!CanReceive(Kind::Inspire,Kind::None,flags,1.,false));
        assert(Commit(flags,false)==(flags&ExtraDie));
        assert(Commit(flags,true)==(flags&(ExtraDie|Courage|Rhythm)));
        assert(EarnFury(flags,true,true,true)==((flags&FurySpent)?flags:flags|FuryReady));
        assert(EarnFury(flags,true,true,false)==flags && EarnFury(flags,true,false,true)==flags);
        assert(EarnPursuit(flags,-1,true,true)==flags);
        assert(EarnPursuit(flags,20,true,false)==flags);
    }
    int flags=Inspired|ExtraDie|Courage;
    flags&=~Commit(flags,false);
    assert(flags==(Inspired|Courage));
    flags&=~Commit(flags,true);
    assert(flags==Inspired && !CanReceive(Kind::Inspire,Kind::None,flags,1.,true));
    int p=EarnPursuit(0,20,true,true);
    assert((p&Pursuit) && !(EarnPursuit(p&~Pursuit,20,true,true)&Pursuit));
    assert(!(EarnFury(FurySpent,true,true,true)&FuryReady));
    assert(((p|FuryReady)&~Activation)==SkaldLion::Used);
    Die pool[]={{1,false,false,0},{6,true,true,5},{3,true,false,2},{4,true,false,2},{5,true,false,2}};
    EnhanceHits(pool,true,true);
    assert(pool[0].Damage==0 && pool[1].Damage==5 && pool[2].Damage==4 && pool[3].Damage==3 && pool[4].Damage==2);
    std::cout<<"Battle Orders passed: 8 support profiles, 32768 flag combinations, 132 healing cases and hit order\n";
}
