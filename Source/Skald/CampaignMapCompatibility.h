#pragma once
#include "WorldMap.h"
#include "Territory.h"

// Compatibility with the 43-row editor table. Never modify the DataTable asset.
namespace SkaldCampaign {
inline bool LegacyIsland(const ATerritory *Site) {
  return Site && Site->TerritoryID == 16 &&
         Site->TerritoryName.Equals(TEXT("Spring Isle"),ESearchCase::IgnoreCase);
}
inline void ExcludeIsland(AWorldMap *Board) {
  if (!Board || !Board->HasAuthority() || Board->Territories.Num()!=43) return;
  auto *Island = Board->GetTerritoryById(16);
  if (!LegacyIsland(Island)) return;
  Board->Territories.RemoveAll([Island](const TObjectPtr<ATerritory> &T){return T.Get()==Island;});
  for (ATerritory *Site : Board->Territories)
    if (Site) Site->AdjacentTerritories.Remove(Island);
  Island->Destroy();
}
}
