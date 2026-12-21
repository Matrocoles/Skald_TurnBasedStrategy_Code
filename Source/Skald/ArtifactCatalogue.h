#pragma once
#include "CoreMinimal.h"
#include "SkaldTypes.h"
#include "CampaignArtifacts.h"

namespace SkaldRelics {
struct Entry { const TCHAR* Title; const TCHAR* Bonus; const TCHAR* Ability; };
inline const Entry Catalogue[] = {
    {TEXT("Crown of Frost's Dominion"), TEXT("ATK   /   +2 attack dice per eligible full Attack"),
     TEXT("Dominion: once per round, one other friendly fighter within 3 in gains +1 attack die on an eligible full Attack.")},
    {TEXT("Sundering Blade"), TEXT("POW   /   +2 Power"),
     TEXT("Sundering Strike: +1 HP damage per successful hit during a full personal Attack, including critical hits.")},
    {TEXT("Heart of Wynstorm"), TEXT("ARM   /   +2 Armour"),
     TEXT("Unbreakable Heart: once per round, reduce total damage from one enemy full Attack by 2 HP, minimum 1 if damage would otherwise be inflicted.")},
    {TEXT("Gauntlets of the Shattered Peak"), TEXT("ATK   /   +1 attack die per eligible full Attack"),
     TEXT("Once per round, reroll one failed melee attack die.")},
    {TEXT("Desert's Whisper"), TEXT("ARM   /   +1 Armour"),
     TEXT("Additional +1 Armour against personal ranged and spell attacks.")},
    {TEXT("Fallbrink Pendant"), TEXT("MOV   /   +2 in Movement"),
     TEXT("Ignore difficult-terrain movement penalties during one normal non-Charge Move per round.")},
    {TEXT("Frostmourne Ring"), TEXT("POW   /   +1 Power"),
     TEXT("Once per round, add 2 HP damage to one successful hit during a full Attack.")},
    {TEXT("Breastplate of the Badlands"), TEXT("ARM   /   +1 Armour"),
     TEXT("Once per round, reduce total damage from one incoming enemy melee Attack by 1 HP, minimum 1 if damage would otherwise be inflicted.")},
    {TEXT("Dune Walker's Boots"), TEXT("MOV   /   +2 in Movement"),
     TEXT("Once per round, reroll one failed Disengagement die.")},
    {TEXT("Amulet of Wynstorm's Bounty"), TEXT("ATK   /   +1 attack die per eligible full Attack"),
     TEXT("Once per battle, recover 1D6 HP at the start of the carrier's activation without spending an action.")},
};
inline FString TitleFor(int Mask) {
  for (int I=0; I<10; ++I)
    if (Mask & Bit(I)) return Catalogue[I].Title;
  return TEXT("Nothing found");
}
inline FString Recap(const FSkaldEndAction& A) {
  FString Note = FString::Printf(TEXT("D4  %d"), A.SearchDie);
  if (A.Discovery) {
    Note += FString::Printf(TEXT("   /   D10  %d   /   D%d  %d"),
        A.RarityDie, A.RarityDie <= 3 ? 6 : 10, A.TableDie);
    if (A.Rerolls) Note += FString::Printf(TEXT("   (%d reroll%s)"), A.Rerolls, A.Rerolls == 1 ? TEXT("") : TEXT("s"));
  }
  return Note + TEXT("    •    ") + TitleFor(A.Discovery);
}
}
