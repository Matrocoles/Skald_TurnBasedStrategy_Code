#pragma once
#include "CampaignArtifacts.h"

// Volume I 14. Index order is the campaign discovery table.
namespace SkaldKit {
using SkaldRelics::Bit;
constexpr int Crown=1, Blade=2, Heart=4, Gloves=8, Veil=16,
    Pendant=32, Ring=64, Plate=128, Boots=256, Amulet=512;
constexpr int Attack=Crown|Gloves|Amulet, Power=Blade|Ring,
    Armour=Heart|Veil|Plate, Move=Pendant|Boots;
constexpr int Optional=Crown|Heart|Gloves|Pendant|Ring|Plate|Boots|Amulet;
constexpr bool Single(int Flag) {
    return SkaldRelics::Valid(Flag) && Flag && !(Flag & (Flag-1));
}
constexpr int Conflicts(int Flag) {
    return ((Flag & SkaldRelics::Major) ? SkaldRelics::Major : 0) |
        ((Flag & Attack) ? Attack : (Flag & Power) ? Power : (Flag & Armour) ? Armour : Move);
}
constexpr int Equip(int Current, int Flag) {
    return Single(Flag) ? (Current & ~Conflicts(Flag)) | Flag : Current;
}
constexpr int Dice(int Active) { return Active&Crown ? 2 : (Active&Attack ? 1 : 0); }
constexpr int Strength(int Active) { return Active&Blade ? 2 : (Active&Ring ? 1 : 0); }
constexpr int Defence(int Active, bool Melee) {
    return Active&Heart ? 2 : Active&Veil ? (Melee ? 1 : 2) : Active&Plate ? 1 : 0;
}
constexpr int Refresh(int Spent) { return Spent & Amulet; }
constexpr int Guard(int Ready, bool Melee, int Damage) {
    return Damage<=1 ? 0 : Ready&Heart ? (Damage==2 ? 1 : 2) : (Melee && (Ready&Plate)) ? 1 : 0;
}
constexpr bool Contact(int Steps) { return Steps>=0 && Steps<=1; }
constexpr int Recover(int Origin, int Expedition) { return Origin & Expedition; }
}

namespace SkaldKit {
// The grid has no per-hit armour soak. Preserve hit/critical identity while
// distributing a total reduction across the final damage packets.
template <class Outcomes>
int ApplyHitBonuses(Outcomes& Faces, int Offence, bool Full) {
    int Used=0;
    for (auto& Face : Faces) {
        if (!Face.bHit) continue;
        if (Full && (Offence & Blade)) ++Face.Damage;
        if (Full && (Offence & Ring) && !(Used & Ring)) {
            Face.Damage+=2;
            Used|=Ring;
        }
    }
    return Used;
}

template <class Outcomes>
int ResolveWounds(Outcomes& Faces, int Offence, int DefenceReady, bool Melee, bool Full) {
    int Used=ApplyHitBonuses(Faces,Offence,Full);
    int Total=0;
    for (const auto& Face:Faces) if (Face.bHit) Total+=Face.Damage;
    const int Defenders = DefenceReady & (Plate | (Full ? Heart : 0));
    int Reduction = Guard(Defenders,Melee,Total);
    if (Reduction) {
        Used |= Defenders & Heart ? Heart : Plate;
        for (auto& Face : Faces) {
            const int Take = Reduction < Face.Damage ? Reduction : Face.Damage;
            Face.Damage-=Take;
            Reduction-=Take;
        }
    }
    return Used;
}
template<class Roll>
bool CheckExit(int Count, int Required, bool BootsReady, bool& Used, Roll Die) {
    Used=false;
    bool Pass=true;
    for(int I=0; I<Count; ++I) {
        int Face=Die();
        if (Face<Required && BootsReady && !Used) {
            Face=Die();
            Used=true;
        }
        if (Face<Required) Pass=false;
    }
    return Pass && Count>0;
}
}
