#pragma once

#include "Engine/Scene.h"

namespace SkaldGrade
{
    // Apply only to the per-view copy. Preserve authored camera overrides and
    // leave the overview, dice capture and scene lighting entirely alone.
    inline void Apply(FPostProcessSettings& Settings, bool Arena)
    {
        if (Settings.bOverride_ColorGammaShadows) return;
        Settings.bOverride_ColorGammaShadows = true;
        Settings.ColorGammaShadows = FVector4(1., 1., 1., Arena ? 1.55 : 1.32);
        // The Arena's fog places even the shaded figures above the shadow
        // blend range. Lift that band without changing exposure adaptation.
        if (Arena && !Settings.bOverride_ColorGainMidtones)
        {
            Settings.bOverride_ColorGainMidtones = true;
            Settings.ColorGainMidtones = FVector4(1., 1., 1., 1.45);
        }
    }
}