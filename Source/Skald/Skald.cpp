// Fill out your copyright notice in the Description page of Project Settings.

#include "Skald.h"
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
            FNetworkVersion::InvalidateNetworkChecksum();
        }
    }

};

IMPLEMENT_PRIMARY_GAME_MODULE(FSkaldModule, Skald, "Skald");
