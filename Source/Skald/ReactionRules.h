#pragma once
#include "LionIron.h"

namespace SkaldReact {
enum class Kind { Idle, Entry, Sweep, Splash, Aegis, Counter };
constexpr bool Entry(int id,int flags,bool standing,bool freeBefore,bool oldContact,bool newContact) {
    return (id==6 || id==18) && !(flags&SkaldLion::Used) && standing && freeBefore && !oldContact && newContact;
}
constexpr Kind Follow(int id,bool melee,bool enemy,bool spell,int criticals) {
    if (id==5 && melee && enemy) return Kind::Sweep;
    if (id==19 && !melee && spell && criticals>0) return Kind::Splash;
    return Kind::Idle;
}
constexpr bool Recipient(bool living,bool enemy,bool primary,bool contact) {
    return living && enemy && !primary && contact;
}
struct Strike {
    int Power=0,Normal=0,Critical=0;
    constexpr int Required(int armour) const { return Power>armour ? 3 : Power==armour ? 4 : 5; }
    constexpr int Wounds(int face,int armour) const {
        return face==6 ? Critical : face>=Required(armour) && face<6 ? Normal : 0;
    }
};
constexpr Strike Weapon(int id,int power) {
    return id==40 ? Strike{power,2,4} : id==42 ? Strike{power,2,5} : id==29 ? Strike{power,2,5} : id==18 ? Strike{power,3,5} : (id==5 || id==6) ? Strike{power,2,4} : Strike{};
}
constexpr int Mitigate(int damage,bool ward) {
    return damage>0 ? damage-int(ward) : 0;
}
}
