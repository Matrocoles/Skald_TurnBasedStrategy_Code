#pragma once
#include "CampaignIncome.h"
#include "WorldMap.h"
#include "Territory.h"
#include "Skald_PlayerState.h"

namespace SkaldCampaign {
inline int32 DeploymentLimit(AWorldMap *Map, ASkaldPlayerState *Side, ATerritory *Site) {
  if (!Map || !Side || !Site || !Site->bIsCapital || Site->OwningPlayer != Side) return 0;
  int32 Need = 0;
  for (ATerritory *T : Map->Territories)
    if (T && T->bIsCapital && T->OwningPlayer == Side) Need += Deficit(T->ArmyUnits);
  return Limit(Side->DeployableUnits,Deficit(Site->ArmyUnits),Need);
}
}
