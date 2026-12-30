// Fill out your copyright notice in the Description page of Project Settings.

#include "Skald.h"
#include "ChampionRules.h"
#include "ArtOfWar.h"
#include "FourArmies.h"
#include "Misc/NetworkVersion.h"
#include "Modules/ModuleManager.h"
#include "PlaytestPolicy.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

// Resolve once, before registering the network custom versions.
bool SkaldPlaytest::EditorDefault()
{
#if WITH_EDITOR
    static const bool Automatic=[] {
        const TCHAR* Cmd=FCommandLine::Get();
        const bool Explicit=FParse::Param(Cmd,TEXT("SkaldFourArmies")) ||
            FParse::Param(Cmd,TEXT("SkaldFourArmiesOptimized")) ||
            FParse::Param(Cmd,TEXT("SkaldArtOfWar")) || FParse::Param(Cmd,TEXT("SkaldChampions")) ||
            FParse::Param(Cmd,TEXT("SkaldLegacy")) || FParse::Param(Cmd,TEXT("server"));
        bool Preference=true;
        if (GConfig && !GEditorIni.IsEmpty())
            GConfig->GetBool(TEXT("Skald.Playtest"),TEXT("Tabletop"),Preference,GEditorIni);
        return AutoEnable(GIsEditor,IsRunningCommandlet(),FParse::Param(Cmd,TEXT("game")),
                          FApp::IsUnattended(),Explicit,Preference);
    }();
    return Automatic;
#else
    return false;
#endif
}

// Interactive PIE and Development game clients share the full preset.
// Keep explicit pilot profiles, editor automation and shipping policy separate.
bool SkaldPlaytest::FullTabletop()
{
#if WITH_EDITOR
    return EditorDefault();
#elif UE_BUILD_DEVELOPMENT && UE_GAME
    static const bool Automatic=[] {
        const TCHAR* Cmd=FCommandLine::Get();
        const bool Explicit=FParse::Param(Cmd,TEXT("SkaldLegacy")) ||
            FParse::Param(Cmd,TEXT("SkaldFourArmies")) ||
            FParse::Param(Cmd,TEXT("SkaldFourArmiesOptimized")) ||
            FParse::Param(Cmd,TEXT("SkaldArtOfWar")) || FParse::Param(Cmd,TEXT("SkaldChampions"));
        return DevelopmentDefault(true,IsRunningCommandlet(),IsRunningDedicatedServer() ||
            FParse::Param(Cmd,TEXT("server")),Explicit);
    }();
    return Automatic;
#else
    return false;
#endif
}

#if UE_BUILD_DEVELOPMENT
namespace SkaldProfile { void Start(); void Stop(); }
#endif

class FSkaldModule : public FDefaultGameModuleImpl
{
public:
    void ShutdownModule() override
    {
#if UE_BUILD_DEVELOPMENT
        SkaldProfile::Stop();
#endif
        FDefaultGameModuleImpl::ShutdownModule();
    }
    void StartupModule() override
    {
#if UE_BUILD_DEVELOPMENT
        SkaldProfile::Start();
#endif
        UE_LOG(LogTemp, Display, TEXT("[SkaldPlaytest] EditorDefault=%d FourArmies=%d ArtOfWar=%d Champions=%d"),
               int32(SkaldPlaytest::EditorDefault()), int32(SkaldArmies::Enabled()),
               int32(SkaldWar::Enabled()), int32(SkaldChampions::Enabled()));
        if (SkaldArmies::Enabled())
        {
            FNetworkVersion::RegisterNetworkCustomVersion(
                FGuid(0xADEFA856, 0xC2BD4DDE, 0xB58DAE0F, 0x02280401), 1, 1, TEXT("SkaldFourArmies"));
            if (SkaldWar::Enabled())
            {
                if (SkaldChampions::Enabled())
                {
                    FNetworkVersion::RegisterNetworkCustomVersion(
                        FGuid(0xCB5E1A97,0x802B45EA,0x974B051B,0xB4C3F282),7,7,TEXT("SkaldChampions"));
                    UE_LOG(LogTemp, Display, TEXT("[Champions] Battle feats enabled"));
                }
#if UE_BUILD_DEVELOPMENT
                if (FParse::Param(FCommandLine::Get(),TEXT("SkaldFreeBattlefield")))
                    FNetworkVersion::RegisterNetworkCustomVersion(
                        FGuid(0x1AD73932,0xBE8C8C73,0xB2337BC1,0x45033D91),1,1,TEXT("SkaldFreeBattlefield"));
#endif
                UE_LOG(LogTemp, Display, TEXT("[ArtOfWar] Measured combat enabled"));
                FNetworkVersion::RegisterNetworkCustomVersion(
                    FGuid(0x1DAC334B,0x5A1D402F,0xAB3A2174,0x2953B5C2), 5, 5, TEXT("SkaldArtOfWar"));
            }
            FNetworkVersion::InvalidateNetworkChecksum();
        }
    }

};

IMPLEMENT_PRIMARY_GAME_MODULE(FSkaldModule, Skald, "Skald");
