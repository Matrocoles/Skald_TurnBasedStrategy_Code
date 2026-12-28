#pragma once
#include "ArtOfWar.h"
#include "BattlefieldRegions.h"
namespace SkaldField {
struct FSurvey {
    TMap<FName,int32> Profiles;
    std::vector<Regions> Groups;
    int32 Width=0, Common=INDEX_NONE;
    bool Preferred(FName Id,FIntPoint Cell) const {
        const int32* Group=Profiles.Find(Id);
        return Group && Groups[*Group].Preferred(Cell.Y*Width+Cell.X);
    }
};
FSurvey Analyze(const UGridOverlayComponent* Grid,const TArray<FFighterDefinition>& Army,bool WriteFiles);
}
