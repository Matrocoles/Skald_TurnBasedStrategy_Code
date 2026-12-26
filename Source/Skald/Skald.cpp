// Fill out your copyright notice in the Description page of Project Settings.

#include "Skald.h"
#include "ChampionRules.h"
#include "ArtOfWar.h"
#include "FourArmies.h"
#include "Misc/NetworkVersion.h"
#include "Modules/ModuleManager.h"

class FSkaldModule : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        if (SkaldArmies::Enabled())
        {
            FNetworkVersion::RegisterNetworkCustomVersion(
                FGuid(0xADEFA856, 0xC2BD4DDE, 0xB58DAE0F, 0x02280401), 1, 1, TEXT("SkaldFourArmies"));
            if (SkaldWar::Enabled())
            {
                if (SkaldChampions::Enabled())
                {
                    FNetworkVersion::RegisterNetworkCustomVersion(
                        FGuid(0xCB5E1A97,0x802B45EA,0x974B051B,0xB4C3F281),1,1,TEXT("SkaldChampions"));
                    UE_LOG(LogTemp, Display, TEXT("[Champions] Battle feats enabled"));
                }
                UE_LOG(LogTemp, Display, TEXT("[ArtOfWar] Measured combat enabled"));
                FNetworkVersion::RegisterNetworkCustomVersion(
                    FGuid(0x1DAC334B,0x5A1D402F,0xAB3A2174,0x2953B5C2), 2, 2, TEXT("SkaldArtOfWar"));
            }
            FNetworkVersion::InvalidateNetworkChecksum();
        }
    }

};

IMPLEMENT_PRIMARY_GAME_MODULE(FSkaldModule, Skald, "Skald");
